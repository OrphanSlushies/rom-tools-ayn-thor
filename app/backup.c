/* backup.c: see backup.h */
#include "backup.h"

extern const unsigned char k_backup_sh[];
extern const int k_backup_sh_len;
char *plat_java(const char *what, const char *arg);

BkInfo g_bk = { .root = -1, .card = -1 };
static char g_bdir[MAXP];
static char g_want[200];                 /* the next run, as the script's words; "" = none */
static bool g_config_dirty, g_look = true;
static double g_started;                 /* when a run was asked for, until its first sign of life */
static long g_started_wall;

static void cpy(char *d, const char *s, size_t n) { size_t k = strlen(s); if (k >= n) { k = n - 1; } memcpy(d, s, k); d[k] = 0; }
static void wake(void) { E.version++; if (E.notify) { E.notify(); } }
static void bpath(char *p, size_t n, const char *name) { snprintf(p, n, "%s/%s", g_bdir, name); }

static char *slurp(const char *name)
{
    char p[MAXP + 40];
    bpath(p, sizeof p, name);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd < 0) { return NULL; }
    if (fstat(fd, &st) != 0 || st.st_size < 0 || st.st_size > (4 << 20)) { close(fd); return NULL; }
    char *b = malloc((size_t)st.st_size + 1);
    size_t got = 0; ssize_t r;
    while (b && got < (size_t)st.st_size && (r = read(fd, b + got, (size_t)st.st_size - got)) > 0) { got += (size_t)r; }
    close(fd);
    if (b) { b[got] = 0; }
    return b;
}

/* written next to it and renamed, so the script never sees half a file */
static bool spill(const char *name, const void *data, size_t n)
{
    char p[MAXP + 40], t[MAXP + 48];
    bpath(p, sizeof p, name);
    snprintf(t, sizeof t, "%s.new", p);
    int fd = open(t, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) { return false; }
    bool ok = write(fd, data, n) == (ssize_t)n && fsync(fd) == 0;
    close(fd);
    if (ok) { ok = rename(t, p) == 0; }
    if (!ok) { unlink(t); }
    return ok;
}

/* the lines of a text one by one (it is cut up on the way) */
static char *next_line(char **at)
{
    char *s = *at;
    if (!s || !*s) { return NULL; }
    char *e = strchr(s, '\n');
    if (e) { *e = 0; *at = e + 1; } else { *at = s + strlen(s); }
    return s;
}
static char *cut(char **at, char sep) { char *s = *at, *e = strchr(s, sep); if (e) { *e = 0; *at = e + 1; } else { *at = s + strlen(s); } return s; }
static const char *after(const char *line, const char *key) { size_t k = strlen(key); return !strncmp(line, key, k) && line[k] == ' ' ? line + k + 1 : NULL; }

/* a package name as Android allows it: it ends up in a command line */
static bool good_pkg(const char *p)
{
    bool dot = false;
    if (!p || !*p || *p == '.' || strlen(p) > 120) { return false; }
    for (; *p; p++)
    {
        if (*p == '.') { dot = true; if (p[1] == '.') { return false; } }
        else if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) { return false; }
    }
    return dot;
}

static BkApp *find(BkApp *a, int n, const char *pkg) { for (int i = 0; i < n; i++) { if (!strcmp(a[i].pkg, pkg)) { return &a[i]; } } return NULL; }
const char *bk_name(const char *pkg) { BkApp *a = find(g_bk.app, g_bk.n, pkg); return a ? a->name : pkg; }

static int cmp_app(const void *x, const void *y)
{
    const BkApp *a = x, *b = y;
    int sa = !strcmp(a->pkg, BK_SYSTEM) ? 2 : !strcmp(a->pkg, BK_SAVES), sb = !strcmp(b->pkg, BK_SYSTEM) ? 2 : !strcmp(b->pkg, BK_SAVES);
    if (sa != sb) { return sb - sa; }                                  /* the settings and the saves come first */
    if (a->installed != b->installed) { return (int)b->installed - (int)a->installed; }
    int c = strcasecmp(a->name, b->name);
    return c ? c : strcmp(a->pkg, b->pkg);
}

/* everything the page lists: the installed apps, what is on the card, what went wrong and what is left out */
static void load_list(char *apps)
{
    int cap = 64, n = 0;
    BkApp *v = calloc((size_t)cap, sizeof *v);
    if (!v) { return; }
#define ADD(p) ({ BkApp *q = find(v, n, (p)); if (!q && n < 2000) { if (n == cap) { BkApp *w = realloc(v, sizeof *v * (size_t)cap * 2); if (w) { v = w; memset(v + cap, 0, sizeof *v * (size_t)cap); cap *= 2; } } \
                if (n < cap) { q = &v[n++]; cpy(q->pkg, (p), sizeof q->pkg); cpy(q->name, (p), sizeof q->name); } } q; })
    BkApp *a = ADD(BK_SAVES);
    if (a) { cpy(a->name, "Game saves outside apps", sizeof a->name); a->installed = true; }
    if ((a = ADD(BK_SYSTEM))) { cpy(a->name, "Wi-Fi and Thor settings", sizeof a->name); a->installed = true; }
    char *at = apps, *l;
    while ((l = next_line(&at)))
    {
        char *pkg = cut(&l, '\t');
        if (!good_pkg(pkg) || !strcmp(pkg, "com.romtools.thor")) { continue; }
        if ((a = ADD(pkg))) { a->installed = true; if (*l) { cpy(a->name, l, sizeof a->name); } }
    }
    int card = -1; long long cfree = 0, used = 0;
    char *t = slurp("list");
    at = t;
    while ((l = next_line(&at)))
    {
        const char *r;
        if ((r = after(l, "card")))
        {
            if (!strcmp(r, "none")) { card = 0; continue; }
            char *e; card = 1;
            cfree = strtoll(r, &e, 10) * 1024; used = strtoll(e, NULL, 10) * 1024;
        }
        else if ((r = after(l, "app")))
        {
            char *q = (char *)r, *pkg = cut(&q, '|');
            if (!good_pkg(pkg) || !(a = ADD(pkg))) { continue; }
            a->when = strtol(cut(&q, '|'), NULL, 10);
            a->bytes = strtoll(cut(&q, '|'), NULL, 10);
            cpy(a->ver, cut(&q, '|'), sizeof a->ver);
            while (*q && a->nolder < 4) { long o = strtol(cut(&q, ','), NULL, 10); if (o > 0) { a->older[a->nolder++] = o; } }
        }
    }
    free(t);
    t = slurp("problems"); at = t;
    while ((l = next_line(&at)))
    {
        char *pkg = cut(&l, ' ');
        cut(&l, ' ');
        a = find(v, n, pkg);
        if (a && *l) { cpy(a->problem, l, sizeof a->problem); }
    }
    free(t);
    pthread_mutex_lock(&E.mu);
    for (int i = 0; i < g_bk.n; i++) { if (g_bk.app[i].off && (a = find(v, n, g_bk.app[i].pkg))) { a->off = true; } }
    qsort(v, (size_t)n, sizeof *v, cmp_app);
    free(g_bk.app);
    g_bk.app = v; g_bk.n = n;
    if (card >= 0) { g_bk.card = card; g_bk.card_free = cfree; g_bk.used = used; }
    wake();
    pthread_mutex_unlock(&E.mu);
#undef ADD
}

static void load_last(bool log)
{
    char *t = slurp("last"), *at = t, *l;
    if (!t) { return; }
    BkInfo x;
    memset(&x, 0, sizeof x);
    while ((l = next_line(&at)))
    {
        const char *r;
        if ((r = after(l, "time"))) { x.last_when = strtol(r, NULL, 10); }
        else if ((r = after(l, "mode"))) { cpy(x.last_mode, r, sizeof x.last_mode); }
        else if ((r = after(l, "saved"))) { x.last_saved = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "same"))) { x.last_same = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "failed"))) { x.last_failed = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "later"))) { x.last_later = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "why"))) { cpy(x.last_why, r, sizeof x.last_why); }
        else if ((r = after(l, "text"))) { cpy(x.last_text, r, sizeof x.last_text); }
    }
    free(t);
    pthread_mutex_lock(&E.mu);
    bool fresh = x.last_when != g_bk.last_when || strcmp(x.last_text, g_bk.last_text) != 0;
    g_bk.last_when = x.last_when; memcpy(g_bk.last_mode, x.last_mode, sizeof x.last_mode); memcpy(g_bk.last_why, x.last_why, sizeof x.last_why); memcpy(g_bk.last_text, x.last_text, sizeof x.last_text);
    g_bk.last_saved = x.last_saved; g_bk.last_same = x.last_same; g_bk.last_failed = x.last_failed; g_bk.last_later = x.last_later;
    if (log && fresh)
    {
        char pkg[128]; const char *sp = strchr(x.last_text, ' ');
        size_t k = sp ? (size_t)(sp - x.last_text) : strlen(x.last_text);
        if (k >= sizeof pkg) { k = sizeof pkg - 1; }
        memcpy(pkg, x.last_text, k); pkg[k] = 0;
        const char *msg = sp ? sp + 1 : "";
        if (!strcmp(x.last_text, "nocard")) { engine_log("Backup: no microSD card found"); }
        else if (!strcmp(x.last_mode, "restoreall")) { engine_log("Restore: %d put back%s", x.last_saved, x.last_failed ? ", some with a problem (see Backups)" : ""); }
        else if (!strcmp(x.last_mode, "restore")) { engine_log(x.last_saved ? "Restored %s" : "%s was not restored: %s", bk_name(pkg), msg); }
        else if (!strcmp(x.last_mode, "forget")) { engine_log("Deleted the backups of %s", bk_name(pkg)); }
        else { engine_log("Backup: %d saved, %d unchanged%s", x.last_saved, x.last_same, x.last_failed ? ", some with a problem (see Backups)" : ""); }
    }
    pthread_mutex_unlock(&E.mu);
}

/* true while a run is going (its status file is touched every second; a long look at a big app can take minutes) */
static bool load_status(void)
{
    char *t = slurp("status"), *at = t, *l;
    BkInfo x;
    long when = 0; bool run = false;
    memset(&x, 0, sizeof x);
    while ((l = next_line(&at)))
    {
        const char *r;
        if ((r = after(l, "state"))) { run = !strcmp(r, "running"); }
        else if ((r = after(l, "time"))) { when = strtol(r, NULL, 10); }
        else if ((r = after(l, "mode"))) { cpy(x.mode, r, sizeof x.mode); }
        else if ((r = after(l, "pkg"))) { cpy(x.pkg, r, sizeof x.pkg); }
        else if ((r = after(l, "phase"))) { cpy(x.phase, r, sizeof x.phase); }
        else if ((r = after(l, "index"))) { x.index = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "count"))) { x.count = (int)strtol(r, NULL, 10); }
        else if ((r = after(l, "done"))) { x.done = strtoll(r, NULL, 10); }
        else if ((r = after(l, "total"))) { x.total = strtoll(r, NULL, 10); }
    }
    free(t);
    long now = (long)time(NULL);
    if (run && (now - when > 900 || !strcmp(x.mode, "list"))) { run = false; }
    pthread_mutex_lock(&E.mu);
    if (g_started > 0)
    {
        /* asked for, no sign of it yet */
        if (when >= g_started_wall || now_s() - g_started > 10) { g_started = 0; }
        else { run = true; cpy(x.phase, "start", sizeof x.phase); cpy(x.mode, g_bk.mode, sizeof x.mode); x.index = x.count = 0; x.done = x.total = 0; }
    }
    if (run != g_bk.running || (run && (x.index != g_bk.index || x.done != g_bk.done || strcmp(x.phase, g_bk.phase) != 0))) { wake(); }
    g_bk.running = run;
    if (!run) { g_bk.stopping = false; }
    memcpy(g_bk.mode, x.mode, sizeof x.mode); memcpy(g_bk.pkg, x.pkg, sizeof x.pkg); memcpy(g_bk.phase, x.phase, sizeof x.phase);
    g_bk.index = x.index; g_bk.count = x.count; g_bk.done = x.done; g_bk.total = x.total;
    pthread_mutex_unlock(&E.mu);
    return run;
}

static void save_config(void)
{
    pthread_mutex_lock(&E.mu);
    size_t cap = 64 + (size_t)g_bk.n * 140, k = 0;
    char *b = malloc(cap);
    if (b)
    {
        k = (size_t)snprintf(b, cap, "auto %d\n", g_bk.automatic ? 1 : 0);
        for (int i = 0; i < g_bk.n; i++) { if (g_bk.app[i].off) { k += (size_t)snprintf(b + k, cap - k, "skip %s\n", g_bk.app[i].pkg); } }
    }
    pthread_mutex_unlock(&E.mu);
    if (b) { spill("config", b, k); }
    free(b);
}

static void run_script(const char *words)
{
    char c[MAXP + 300];
    snprintf(c, sizeof c, "setsid sh %s/thor-backup.sh %s > /dev/null 2>&1 < /dev/null &", g_bdir, words);
    free(plat_java("root", c));
}

static void *bk_thread(void *arg)
{
    (void)arg;
    char p[MAXP + 40];
    mkdir(g_bdir, 0700);
    /* the script of this version (only written when it changed: a run may be reading it, and rename keeps that one whole) */
    char *have = slurp("thor-backup.sh");
    if (!have || strlen(have) != (size_t)k_backup_sh_len || memcmp(have, k_backup_sh, (size_t)k_backup_sh_len) != 0) { spill("thor-backup.sh", k_backup_sh, (size_t)k_backup_sh_len); }
    free(have);
    char *cfg = slurp("config"), *at = cfg, *l;
    int nskip = 0; char (*skip)[128] = calloc(512, 128);
    bool automatic = false;
    while ((l = next_line(&at)))
    {
        const char *r;
        if (!strcmp(l, "auto 1")) { automatic = true; }
        else if ((r = after(l, "skip")) && good_pkg(r) && skip && nskip < 512) { cpy(skip[nskip++], r, 128); }
    }
    free(cfg);
    char *id = plat_java("root", "id -u");
    bool root = id && !strcmp(id, "0");
    free(id);
    /* the schedule follows the setting (Android forgets it when the app was force-stopped) */
    if (automatic) { free(plat_java("schedule", root ? "1" : "0")); }
    char *apps = plat_java("apps", "");
    load_last(false);
    load_list(apps); free(apps);
    pthread_mutex_lock(&E.mu);
    g_bk.root = root;
    g_bk.automatic = automatic;
    for (int i = 0; i < nskip; i++) { BkApp *a = find(g_bk.app, g_bk.n, skip[i]); if (a) { a->off = true; } }
    g_bk.ready = true;
    wake();
    pthread_mutex_unlock(&E.mu);
    free(skip);
    bool was = load_status();
    if (root && !was) { run_script("list"); }       /* also lets go of anything a cut-off run left paused */
    long list_seen = 0;
    double last_apps = now_s();
    for (;;)
    {
        usleep(250000);
        pthread_mutex_lock(&E.mu);
        bool vis = E.visible || g_look;
        bool conf = g_config_dirty; g_config_dirty = false;
        bool au = g_bk.automatic;
        char w[200]; memcpy(w, g_want, sizeof w); g_want[0] = 0;
        pthread_mutex_unlock(&E.mu);
        if (conf) { save_config(); free(plat_java("schedule", au ? "1" : "0")); }
        if (w[0])
        {
            bpath(p, sizeof p, "stop"); unlink(p);
            run_script(w);
        }
        if (!vis) { continue; }
        bool run = load_status();
        struct stat st;
        bpath(p, sizeof p, "list");
        long mt = stat(p, &st) == 0 ? st.st_mtim.tv_sec : 0;
        bool ended = was && !run;
        if (mt != list_seen || ended || now_s() - last_apps > 60)
        {
            list_seen = mt; last_apps = now_s();
            load_last(true);
            apps = plat_java("apps", "");
            load_list(apps); free(apps);
        }
        was = run;
    }
    return NULL;
}

static void ask(const char *mode, const char *pkg, long older)
{
    if (g_bk.running || g_want[0] || (pkg && !good_pkg(pkg))) { return; }
    if (older > 0) { snprintf(g_want, sizeof g_want, "%s %s %ld", mode, pkg, older); }
    else { snprintf(g_want, sizeof g_want, "%s %s", mode, pkg ? pkg : ""); }
    g_started = now_s(); g_started_wall = (long)time(NULL);
    g_bk.running = true; g_bk.stopping = false;
    cpy(g_bk.mode, mode, sizeof g_bk.mode); cpy(g_bk.pkg, pkg ? pkg : "", sizeof g_bk.pkg); cpy(g_bk.phase, "start", sizeof g_bk.phase);
    g_bk.index = g_bk.count = 0; g_bk.done = g_bk.total = 0;
}

void bk_now(const char *pkg) { ask("now", pkg, 0); }
void bk_restore(const char *pkg, long older) { ask("restore", pkg, older); }
void bk_restore_all(bool missing) { ask(missing ? "restoreall missing" : "restoreall", NULL, 0); cpy(g_bk.mode, "restoreall", sizeof g_bk.mode); }
void bk_forget(const char *pkg) { ask("forget", pkg, 0); }
void bk_set_auto(bool on) { g_bk.automatic = on; g_config_dirty = true; engine_log(on ? "Automatic backups on" : "Automatic backups off"); }
void bk_set_off(const char *pkg, bool off) { BkApp *a = find(g_bk.app, g_bk.n, pkg); if (a) { a->off = off; g_config_dirty = true; } }
void bk_stop(void)
{
    char p[MAXP + 40];
    bpath(p, sizeof p, "stop");
    int fd = open(p, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (fd >= 0) { close(fd); }
    g_bk.stopping = true;
}

void bk_start(void)
{
    static bool started;
    if (started) { return; }
    started = true;
    snprintf(g_bdir, sizeof g_bdir, "%s/backup", E.data_dir);
    pthread_t th;
    pthread_create(&th, NULL, bk_thread, NULL);
    pthread_detach(th);
}

/* desktop tools have no Android around them */
__attribute__((weak)) char *plat_java(const char *what, const char *arg) { (void)what; (void)arg; return NULL; }
