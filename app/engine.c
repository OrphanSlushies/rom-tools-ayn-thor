/* engine.c: the ROM sorter (same rules as RomTools.Engine.cs) running on the device itself. */
#include "engine.h"
#include "art.h"
#include "backup.h"
#include "unarc.h"
#include "chd.h"

Engine E = { PTHREAD_MUTEX_INITIALIZER };

/* ---- 1. system folders (ES-DE names), in the same order as the PC version */
const SystemDef g_systems[] = {
    { "nes", "nes", "NES" }, { "snes", "snes", "SNES" }, { "gb", "gb", "Game Boy" }, { "gbc", "gbc", "Game Boy Color" },
    { "gba", "gba", "Game Boy Advance" }, { "nds", "nds", "Nintendo DS" }, { "n3ds", "n3ds", "Nintendo 3DS" },
    { "n64", "n64", "Nintendo 64" }, { "gc", "gc", "GameCube" }, { "wii", "wii", "Wii" }, { "wiiu", "wiiu", "Wii U" },
    { "switch", "switch", "Switch" }, { "genesis", "genesis", "Genesis / Mega Drive" }, { "sega32x", "sega32x", "Sega 32X" },
    { "mastersystem", "mastersystem", "Master System" }, { "gamegear", "gamegear", "Game Gear" }, { "saturn", "saturn", "Saturn" },
    { "dreamcast", "dreamcast", "Dreamcast" }, { "psx", "psx", "PlayStation" }, { "ps2", "ps2", "PlayStation 2" },
    { "psp", "psp", "PSP" }, { "pcengine", "pcengine", "TurboGrafx-16" }, { "neogeo", "neogeo", "Neo Geo" },
    { "ngp", "ngp", "Neo Geo Pocket" }, { "wonderswan", "wonderswan", "WonderSwan" }, { "virtualboy", "virtualboy", "Virtual Boy" },
    { "atarilynx", "atarilynx", "Atari Lynx" }, { "atari2600", "atari2600", "Atari 2600" }, { "atari7800", "atari7800", "Atari 7800" },
    { "arcade", "arcade", "Arcade" }, { "android", "android", "Android" },
    /* added for the full Vimm's Lair Vault list (ES-DE folder names) */
    { "atari5200", "atari5200", "Atari 5200" }, { "atarijaguar", "atarijaguar", "Atari Jaguar" },
    { "atarijaguarcd", "atarijaguarcd", "Atari Jaguar CD" }, { "pcenginecd", "pcenginecd", "TurboGrafx-CD" },
    { "segacd", "segacd", "Sega CD" }, { "3do", "3do", "3DO" }, { "cdimono1", "cdimono1", "CD-i" },
    { "xbox", "xbox", "Xbox" }, { "xbox360", "xbox360", "Xbox 360" }, { "ps3", "ps3", "PlayStation 3" },
};
const int g_nsystems = (int)(sizeof(g_systems) / sizeof(g_systems[0]));
#define UNSORTED "_Unsorted"

/* ---- 2. file extension -> system */
static const char *k_ext[][2] = {
    { "nes", "nes" }, { "fds", "nes" }, { "unf", "nes" }, { "unif", "nes" },
    { "sfc", "snes" }, { "smc", "snes" }, { "swc", "snes" }, { "fig", "snes" },
    { "gb", "gb" }, { "gbc", "gbc" }, { "gba", "gba" }, { "nds", "nds" }, { "dsi", "nds" },
    { "3ds", "n3ds" }, { "cia", "n3ds" }, { "cci", "n3ds" }, { "cxi", "n3ds" },
    { "n64", "n64" }, { "z64", "n64" }, { "v64", "n64" },
    { "gcm", "gc" }, { "gcz", "gc" }, { "rvz", "gc" }, { "wbfs", "wii" }, { "wad", "wii" },
    { "nsp", "switch" }, { "xci", "switch" },
    { "md", "genesis" }, { "gen", "genesis" }, { "smd", "genesis" }, { "32x", "sega32x" },
    { "sms", "mastersystem" }, { "gg", "gamegear" }, { "cdi", "dreamcast" }, { "gdi", "dreamcast" },
    { "pce", "pcengine" }, { "ngp", "ngp" }, { "ngc", "ngp" },
    { "ws", "wonderswan" }, { "wsc", "wonderswan" }, { "vb", "virtualboy" }, { "lnx", "atarilynx" },
    { "a26", "atari2600" }, { "a78", "atari7800" }, { "pbp", "psp" }, { "cso", "psp" },
    { "apk", "android" }, { "obb", "android" },
    { "a52", "atari5200" }, { "j64", "atarijaguar" }, { "jag", "atarijaguar" },
    { "wua", "wiiu" }, { "wux", "wiiu" }, { "wud", "wiiu" }, { "rpx", "wiiu" },
    { "xex", "xbox360" }, { "zar", "xbox360" }, { "xbe", "xbox" },
};

/* ---- 3. keywords in names (more specific first). Supports literals, |, \s? and \b. */
static const char *k_kw[][2] = {
    { "sega\\s?cd|mega\\s?cd", "segacd" }, { "turbografx\\s?cd|turbografx-cd|pc\\s?engine\\s?cd", "pcenginecd" },
    { "jaguar\\s?cd", "atarijaguarcd" }, { "atari\\s?jaguar", "atarijaguar" }, { "atari\\s?5200", "atari5200" },
    { "\\b3do\\b", "3do" }, { "\\bcd-i\\b|\\bcdi\\b", "cdimono1" }, { "xbox\\s?360", "xbox360" }, { "\\bxbox\\b", "xbox" },
    { "playstation\\s?3|\\bps3\\b", "ps3" },
    { "game\\s?boy\\s?advance|\\bgba\\b", "gba" }, { "game\\s?boy\\s?color|\\bgbc\\b", "gbc" }, { "game\\s?boy|\\bgb\\b", "gb" },
    { "super\\s?nintendo|super\\s?famicom|\\bsnes\\b", "snes" }, { "nintendo\\s?64|\\bn64\\b", "n64" },
    { "nintendo\\s?3ds|\\b3ds\\b", "n3ds" }, { "nintendo\\s?ds|\\bnds\\b", "nds" }, { "game\\s?cube|\\bgcn\\b", "gc" },
    { "wii\\s?u", "wiiu" }, { "\\bwii\\b", "wii" }, { "nintendo\\s?switch", "switch" },
    { "\\bnes\\b|nintendo entertainment|famicom", "nes" }, { "mega\\s?drive|genesis", "genesis" },
    { "master\\s?system", "mastersystem" }, { "game\\s?gear", "gamegear" }, { "saturn", "saturn" },
    { "dreamcast", "dreamcast" }, { "playstation\\s?2|\\bps2\\b", "ps2" }, { "playstation\\s?portable|\\bpsp\\b", "psp" },
    { "playstation|\\bpsx\\b|\\bps1\\b", "psx" }, { "pc\\s?engine|turbografx", "pcengine" }, { "neo\\s?geo", "neogeo" },
    { "atari\\s?2600", "atari2600" }, { "arcade|\\bmame\\b|fbneo", "arcade" },
};
#define NKW ((int)(sizeof(k_kw) / sizeof(k_kw[0])))
#define NEXT ((int)(sizeof(k_ext) / sizeof(k_ext[0])))

/* extras inside archives that are never kept */
static const char *k_junk[] = { "txt", "nfo", "url", "htm", "html", "diz", "sfv", "md5", "jpg", "jpeg", "png", "gif", "lnk", "db", "ini", "website" };
static const char *k_temp[] = { "part", "tmp", "crdownload", "download", "aria2", "!ut", "abdm", "partial_sync" };
/* everyday downloads that are never ROMs: never listed, never moved */
static const char *k_never[] = {
    "pdf", "jpg", "jpeg", "png", "gif", "webp", "heic", "heif", "bmp", "tif", "tiff", "svg", "dng", "raw", "avif",
    "mp4", "mkv", "avi", "mov", "webm", "m4v", "3gp", "wmv", "flv", "mp3", "flac", "wav", "m4a", "ogg", "opus", "aac", "wma", "mid",
    "doc", "docx", "xls", "xlsx", "ppt", "pptx", "odt", "ods", "odp", "txt", "rtf", "csv", "md", "log", "epub", "mobi", "azw3", "cbz", "cbr",
    "html", "htm", "mhtml", "json", "xml", "torrent", "ics", "vcf", "eml", "exe", "msi", "dmg", "pkg", "deb", "rpm", "appimage",
    "ttf", "otf", "woff", "woff2", "ipa", "xapk", "apks", "apkm", "srt", "ass", "vtt", "key", "pem", "crt", "ovpn",
};

/* folders that belong on internal storage; everything else goes to the SD card */
static const char *k_internal[] = { "switch", "switch2", UNSORTED, "_Processed Archives" };
#define STABLE_SECONDS 3.0
#ifndef STORAGE_ROOT
#define STORAGE_ROOT "/storage"
#endif
#define SR_LEN ((int)sizeof(STORAGE_ROOT) - 1)

/* ------------------------------------------------------------------ small helpers */
static int lc(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static bool word(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c >= 0x80; }
static bool space(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

static void scpy(char *d, const char *s, size_t n) { size_t k = strlen(s); if (k >= n) { k = n - 1; } memcpy(d, s, k); d[k] = 0; }
static void pjoin(char *out, size_t n, const char *a, const char *b)
{
    size_t la = strlen(a);
    if (la && a[la - 1] == '/') { snprintf(out, n, "%s%s", a, b); } else { snprintf(out, n, "%s/%s", a, b); }
}

static void ext_of(const char *name, char *out, size_t n)
{
    const char *slash = strrchr(name, '/');
    const char *dot = strrchr(name, '.');
    out[0] = 0;
    if (!dot || (slash && dot < slash) || !dot[1]) { return; }
    size_t i = 0;
    for (const char *p = dot + 1; *p && i + 1 < n; p++) { out[i++] = (char)lc(*p); }
    out[i] = 0;
}

static bool ends_ci(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcasecmp(s + a - b, suffix) == 0;
}

static int sys_by_key(const char *key) { for (int i = 0; i < g_nsystems; i++) { if (!strcmp(g_systems[i].key, key)) { return i; } } return -1; }
int sys_by_folder(const char *f) { for (int i = 0; i < g_nsystems; i++) { if (!strcasecmp(g_systems[i].folder, f)) { return i; } } return -1; }
const char *sys_title(int s) { return s >= 0 && s < g_nsystems ? g_systems[s].title : "Unsorted"; }

static int ext_sys(const char *x)
{
    for (int i = 0; i < NEXT; i++) { if (!strcmp(k_ext[i][0], x)) { return sys_by_key(k_ext[i][1]); } }
    return -1;
}

/* tiny matcher for the keyword patterns: one alternative, case-insensitive, anywhere in s */
static bool alt_at(const char *s, size_t i, size_t len, const char *p, const char *pe)
{
    while (p < pe)
    {
        if (p[0] == '\\' && p + 1 < pe && p[1] == 'b')
        {
            bool before = i > 0 && word((unsigned char)s[i - 1]);
            bool after = i < len && word((unsigned char)s[i]);
            if (before == after) { return false; }
            p += 2;
        }
        else if (p[0] == '\\' && p + 1 < pe && p[1] == 's')
        {
            bool opt = p + 2 < pe && p[2] == '?';
            if (i < len && space((unsigned char)s[i])) { i++; } else if (!opt) { return false; }
            p += opt ? 3 : 2;
        }
        else
        {
            if (i >= len || lc((unsigned char)s[i]) != lc((unsigned char)*p)) { return false; }
            i++; p++;
        }
    }
    return true;
}

static bool kw_match(const char *pat, const char *s)
{
    size_t len = strlen(s);
    const char *a = pat;
    while (*a)
    {
        const char *e = strchr(a, '|');
        if (!e) { e = a + strlen(a); }
        for (size_t i = 0; i <= len; i++) { if (alt_at(s, i, len, a, e)) { return true; } }
        a = *e ? e + 1 : e;
    }
    return false;
}

static int kw_sys(const char *s)
{
    for (int i = 0; i < NKW; i++) { if (kw_match(k_kw[i][0], s)) { return sys_by_key(k_kw[i][1]); } }
    return -1;
}

static bool doc_name(const char *n)
{
    const char *p = n;
    for (;;)
    {
        if (!strncasecmp(p, "readme", 6) || !strncasecmp(p, "license", 7) || !strncasecmp(p, "licence", 7)) { return true; }
        const char *s = strchr(p, '/');
        if (!s) { return false; }
        p = s + 1;
    }
}

static bool in_list(const char *x, const char **list, int n) { for (int i = 0; i < n; i++) { if (!strcmp(x, list[i])) { return true; } } return false; }

static bool temp_name(const char *n)
{
    char x[32];
    ext_of(n, x, sizeof x);
    if (n[0] == '.') { return true; }   /* .pending-..., .trashed-..., hidden files */
    return in_list(x, k_temp, (int)(sizeof(k_temp) / sizeof(k_temp[0])));
}

/* "first" = open this to read the set, "other" = a later part, "none" = not a rar/7z/split set */
enum { AR_NONE, AR_FIRST, AR_OTHER };
static int archive_role(const char *n)
{
    size_t L = strlen(n);
    const char *pr = NULL;
    /* .partN.rar */
    if (ends_ci(n, ".rar"))
    {
        const char *q = n + L - 4;
        const char *d = q;
        while (d > n && d[-1] >= '0' && d[-1] <= '9') { d--; }
        if (d < q && d - n >= 5 && !strncasecmp(d - 5, ".part", 5))
        {
            pr = d;
            long v = strtol(pr, NULL, 10);
            return v == 1 ? AR_FIRST : AR_OTHER;
        }
        return AR_FIRST;
    }
    if (L >= 4 && n[L - 4] == '.' && lc(n[L - 3]) == 'r' && n[L - 2] >= '0' && n[L - 2] <= '9' && n[L - 1] >= '0' && n[L - 1] <= '9') { return AR_OTHER; }
    if (L >= 5 && n[L - 5] == '.' && lc(n[L - 4]) == 'r' && n[L - 3] >= '0' && n[L - 3] <= '9' && n[L - 2] >= '0' && n[L - 2] <= '9' && n[L - 1] >= '0' && n[L - 1] <= '9') { return AR_OTHER; }
    if (ends_ci(n, ".7z")) { return AR_FIRST; }
    if (ends_ci(n, ".001")) { return AR_FIRST; }
    if (L >= 4 && n[L - 4] == '.' && n[L - 3] >= '0' && n[L - 3] <= '9' && n[L - 2] >= '0' && n[L - 2] <= '9' && n[L - 1] >= '0' && n[L - 1] <= '9') { return AR_OTHER; }
    return AR_NONE;
}

void fmt_size(char *out, size_t n, double b)
{
    if (b >= 1024.0 * 1024 * 1024) { snprintf(out, n, "%.2f GB", b / (1024.0 * 1024 * 1024)); }
    else if (b >= 1024.0 * 1024) { snprintf(out, n, "%.1f MB", b / (1024.0 * 1024)); }
    else { snprintf(out, n, "%.0f KB", b / 1024.0); }
}

void fmt_span(char *out, size_t n, double s)
{
    long t = (long)(s < 0 ? 0 : s + 0.5);
    snprintf(out, n, "%02ld:%02ld:%02ld", t / 3600, (t / 60) % 60, t % 60);
}

bool is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
static bool exists(const char *p) { struct stat st; return stat(p, &st) == 0; }
static long long fsize(const char *p) { struct stat st; return stat(p, &st) == 0 ? st.st_size : -1; }

static int mkdirs(const char *path)
{
    char b[MAXP];
    scpy(b, path, sizeof b);
    for (char *p = b + 1; *p; p++)
    {
        if (*p == '/') { *p = 0; mkdir(b, 0775); *p = '/'; }
    }
    if (mkdir(b, 0775) != 0 && errno != EEXIST) { return -1; }
    return is_dir(b) ? 0 : -1;
}

static void unique_path(char *out, size_t n, const char *path)
{
    if (!exists(path)) { scpy(out, path, n); return; }
    const char *slash = strrchr(path, '/');
    const char *dot = strrchr(path, '.');
    if (!dot || (slash && dot < slash) || dot == slash + 1) { dot = path + strlen(path); }
    for (int i = 1; i < 100000; i++)
    {
        snprintf(out, n, "%.*s (%d)%s", (int)(dot - path), path, i, dot);
        if (!exists(out)) { return; }
    }
}

/* ------------------------------------------------------------------ log + progress */
static void bump(void) { E.version++; if (E.notify) { E.notify(); } }

static void log_locked(const char *msg)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    int i = (E.log_head + E.log_count) % LOGN;
    if (E.log_count == LOGN) { E.log_head = (E.log_head + 1) % LOGN; } else { E.log_count++; }
    snprintf(E.log[i], sizeof E.log[i], "%02d:%02d:%02d  %s", tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
}

const char *log_line(int i) { return E.log[(E.log_head + i) % LOGN]; }

/* worker-side log: takes the lock */
__attribute__((format(printf, 2, 3))) static void say(bool to_file, const char *fmt, ...)
{
    char msg[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&E.mu);
    log_locked(msg);
    char base[MAXP];
    scpy(base, E.cfg.int_roms, sizeof base);
    bump();
    pthread_mutex_unlock(&E.mu);
    if (to_file && is_dir(base))
    {
        char p[MAXP], line[700];
        pjoin(p, sizeof p, base, "sort-log.txt");
        time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm);
        int k = snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
        int fd = open(p, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0664);
        if (fd >= 0) { if (write(fd, line, (size_t)k) < 0) { } close(fd); }
    }
}

void engine_log(const char *fmt, ...)
{
    char msg[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    log_locked(msg);
    E.version++;
}

void engine_note(const char *fmt, ...)
{
    char msg[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    say(true, "%s", msg);
}

static double g_last_note;
static int g_job_area;   /* set by the worker for the job it is running */
static void prog_begin(const char *label, long long total, int files, bool indet)
{
    pthread_mutex_lock(&E.mu);
    Progress *p = &E.prog;
    p->area = g_job_area;
    p->busy = true; p->indeterminate = indet;
    scpy(p->label, label, sizeof p->label); p->detail[0] = 0;
    p->done = 0; p->total = total; p->files_done = 0; p->files_total = files; p->t0 = now_s();
    bump();
    pthread_mutex_unlock(&E.mu);
}

static void prog_detail(const char *d)
{
    pthread_mutex_lock(&E.mu);
    scpy(E.prog.detail, d, sizeof E.prog.detail);
    bump();
    pthread_mutex_unlock(&E.mu);
}

static bool g_quiet;
static void prog_add(long long bytes, int files)
{
    if (g_quiet) { return; }
    pthread_mutex_lock(&E.mu);
    E.prog.done += bytes; E.prog.files_done += files;
    double t = now_s();
    if (t - g_last_note > 0.06 || files) { g_last_note = t; bump(); } else { E.version++; }
    pthread_mutex_unlock(&E.mu);
}

static void prog_end(void)
{
    pthread_mutex_lock(&E.mu);
    E.prog.busy = false;
    bump();
    pthread_mutex_unlock(&E.mu);
}

/* ------------------------------------------------------------------ settings */
static void defaults(Settings *s)
{
    memset(s, 0, sizeof *s);
    scpy(s->downloads, "/storage/emulated/0/Download", MAXP);
    scpy(s->int_roms, "/storage/emulated/0/Roms", MAXP);
    s->use_sd = true; s->extract_zips = false; s->auto_sort = true; s->theme = 0; s->preview = true;
}

static void load_settings(void)
{
    defaults(&E.cfg);
    char p[MAXP];
    pjoin(p, sizeof p, E.data_dir, "rom-tools.ini");
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return; }
    char buf[8192];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) { return; }
    buf[n] = 0;
    for (char *line = buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        char *eq = strchr(line, '=');
        if (eq)
        {
            *eq = 0;
            const char *k = line, *v = eq + 1;
            if (!strcmp(k, "Downloads") && *v) { scpy(E.cfg.downloads, v, MAXP); }
            else if (!strcmp(k, "IntRoms") && *v) { scpy(E.cfg.int_roms, v, MAXP); }
            else if (!strcmp(k, "SdRoms")) { scpy(E.cfg.sd_roms, v, MAXP); }
            else if (!strcmp(k, "UseSd")) { E.cfg.use_sd = *v == '1'; }
            else if (!strcmp(k, "ExtractZips")) { E.cfg.extract_zips = *v == '1'; }
            else if (!strcmp(k, "AutoSort")) { E.cfg.auto_sort = *v == '1'; }
            else if (!strcmp(k, "Theme")) { E.cfg.theme = (int)strtol(v, NULL, 10); if (E.cfg.theme < 0 || E.cfg.theme > 2) { E.cfg.theme = 0; } }
            else if (!strcmp(k, "Dark") && *v == '0') { E.cfg.theme = 1; }   /* older versions: light stays light, dark follows Android */
            else if (!strcmp(k, "DeleteArchives")) { E.cfg.delete_archives = *v == '1'; }
            else if (!strcmp(k, "Hz120")) { E.cfg.hz120 = *v == '1'; }
            else if (!strcmp(k, "MoveUnknown")) { E.cfg.move_unknown = *v == '1'; }
            else if (!strcmp(k, "SortApks")) { E.cfg.sort_apks = *v == '1'; }
            else if (!strcmp(k, "Preview")) { E.cfg.preview = *v == '1'; }
            else if (!strcmp(k, "Style")) { E.cfg.style = *v == '1'; }
            else if (!strcmp(k, "Art")) { E.cfg.art = *v == '1'; }
            else if (!strcmp(k, "StartScreen")) { E.cfg.start_screen = (int)strtol(v, NULL, 10) & 3; }
        }
        line = nl ? nl + 1 : NULL;
    }
}

void engine_save(void)
{
    char p[MAXP], buf[5000];
    pjoin(p, sizeof p, E.data_dir, "rom-tools.ini");
    int k = snprintf(buf, sizeof buf, "Downloads=%s\nIntRoms=%s\nSdRoms=%s\nUseSd=%d\nExtractZips=%d\nAutoSort=%d\nTheme=%d\nDeleteArchives=%d\nStartScreen=%d\nHz120=%d\nMoveUnknown=%d\nSortApks=%d\nPreview=%d\nStyle=%d\nArt=%d\n",
                     E.cfg.downloads, E.cfg.int_roms, E.cfg.sd_roms, E.cfg.use_sd, E.cfg.extract_zips, E.cfg.auto_sort, E.cfg.theme, E.cfg.delete_archives, E.cfg.start_screen, E.cfg.hz120, E.cfg.move_unknown, E.cfg.sort_apks, E.cfg.preview, E.cfg.style, E.cfg.art);
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd >= 0) { if (write(fd, buf, (size_t)k) < 0) { } close(fd); }
}

int storage_for(const Settings *cfg, bool sd_ok, const char *folder)
{
    if (!cfg->use_sd || !sd_ok || !cfg->sd_roms[0]) { return ST_INT; }
    for (size_t i = 0; i < sizeof(k_internal) / sizeof(k_internal[0]); i++) { if (!strcasecmp(folder, k_internal[i])) { return ST_INT; } }
    return ST_SD;
}

const char *storage_base(const Settings *cfg, int st) { return st == ST_SD ? cfg->sd_roms : cfg->int_roms; }

static bool sd_id(const char *n)
{
    /* XXXX-XXXX */
    if (strlen(n) != 9 || n[4] != '-') { return false; }
    for (int i = 0; i < 9; i++)
    {
        if (i == 4) { continue; }
        int c = lc((unsigned char)n[i]);
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { return false; }
    }
    return true;
}

#ifdef HOST
static bool sd_id_prefix(const char *p) { char b[10]; scpy(b, p, sizeof b); return sd_id(b) && (p[9] == 0 || p[9] == '/'); }
#endif
static long long free_space(const char *path);

/* finds the SD card, fills in a default SD ROMs folder, reads free space. Worker thread. */
static void probe_storage(void)
{
    char sd_found[300] = "";
    DIR *d = opendir(STORAGE_ROOT);
    if (d)
    {
        struct dirent *e;
        while ((e = readdir(d))) { if (sd_id(e->d_name)) { snprintf(sd_found, sizeof sd_found, STORAGE_ROOT "/%s", e->d_name); break; } }
        closedir(d);
    }
    pthread_mutex_lock(&E.mu);
    if (!E.cfg.sd_roms[0] && sd_found[0]) { snprintf(E.cfg.sd_roms, MAXP, "%s/Roms", sd_found); engine_save(); }
    char sd[MAXP], in[MAXP];
    scpy(sd, E.cfg.sd_roms, sizeof sd);
    scpy(in, E.cfg.int_roms, sizeof in);
    pthread_mutex_unlock(&E.mu);

    /* the card counts as present when its root (/storage/XXXX-XXXX) exists */
    bool sd_ok = false;
    char root[MAXP] = "";
    if (sd[0])
    {
        scpy(root, sd, sizeof root);
        if (!strncmp(root, STORAGE_ROOT "/", SR_LEN + 1)) { char *s = strchr(root + SR_LEN + 1, '/'); if (s) { *s = 0; } }
        sd_ok = is_dir(root);
    }
    struct statvfs v;
    long long fi = -1, ti = -1, fs = -1, ts = -1;
    char probe[MAXP];
    scpy(probe, in, sizeof probe);
    while (probe[0] && !is_dir(probe)) { char *s = strrchr(probe, '/'); if (!s || s == probe) { break; } *s = 0; }
    if (statvfs(probe, &v) == 0) { fi = free_space(in); ti = (long long)v.f_blocks * (long long)v.f_frsize; }
    if (sd_ok && statvfs(root, &v) == 0) { fs = free_space(sd); ts = (long long)v.f_blocks * (long long)v.f_frsize; }
#ifdef HOST
    /* screenshots: storage the size of the Thor's */
    if (getenv("ROMTOOLS_FAKE_TOTAL_INT")) { ti = strtoll(getenv("ROMTOOLS_FAKE_TOTAL_INT"), NULL, 10); }
    if (getenv("ROMTOOLS_FAKE_TOTAL_SD") && sd_ok) { ts = strtoll(getenv("ROMTOOLS_FAKE_TOTAL_SD"), NULL, 10); }
#endif
    pthread_mutex_lock(&E.mu);
    E.sd_ok = sd_ok; E.int_ok = fi >= 0;
    scpy(E.sd_root, sd_ok ? root : "", sizeof E.sd_root);
    E.free_b[0] = fi; E.total_b[0] = ti; E.free_b[1] = fs; E.total_b[1] = ts;
    bump();
    pthread_mutex_unlock(&E.mu);
}

/* ------------------------------------------------------------------ zip (stored + deflate, zip64) */
typedef struct { char *name; uint64_t csize, usize, off; uint32_t crc; int method, flags; } ZEntry;
typedef struct { int fd; ZEntry *e; int n; char *names; } Zip;

static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t rd64(const unsigned char *p) { return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

static void zip_close(Zip *z) { if (z->fd >= 0) { close(z->fd); } free(z->e); free(z->names); memset(z, 0, sizeof *z); z->fd = -1; }

static bool zip_open(Zip *z, const char *path)
{
    memset(z, 0, sizeof *z);
    z->fd = open(path, O_RDONLY | O_CLOEXEC);
    if (z->fd < 0) { return false; }
    struct stat st;
    if (fstat(z->fd, &st) != 0 || st.st_size < 22) { zip_close(z); return false; }
    long long size = st.st_size;
    long long tail = size < 65557 + 22 ? size : 65557 + 22;
    unsigned char *buf = malloc((size_t)tail);
    if (!buf || pread(z->fd, buf, (size_t)tail, (off_t)(size - tail)) != tail) { free(buf); zip_close(z); return false; }
    long long at = -1;
    for (long long i = tail - 22; i >= 0; i--) { if (rd32(buf + i) == 0x06054b50) { at = i; break; } }
    if (at < 0) { free(buf); zip_close(z); return false; }
    uint64_t count = rd16(buf + at + 10), cdsize = rd32(buf + at + 12), cdoff = rd32(buf + at + 16);
    long long eocd = size - tail + at;
    if (count == 0xffff || cdsize == 0xffffffffu || cdoff == 0xffffffffu)
    {
        unsigned char loc[20], z64[56];
        if (eocd >= 20 && pread(z->fd, loc, 20, (off_t)(eocd - 20)) == 20 && rd32(loc) == 0x07064b50)
        {
            uint64_t o = rd64(loc + 8);
            if (pread(z->fd, z64, 56, (off_t)o) == 56 && rd32(z64) == 0x06064b50)
            {
                count = rd64(z64 + 32); cdsize = rd64(z64 + 40); cdoff = rd64(z64 + 48);
            }
        }
    }
    free(buf);
    if (cdsize > 256u * 1024 * 1024 || cdoff + cdsize > (uint64_t)size || count > 2000000) { zip_close(z); return false; }
    unsigned char *cd = malloc((size_t)cdsize + 1);
    if (!cd || pread(z->fd, cd, (size_t)cdsize, (off_t)cdoff) != (ssize_t)cdsize) { free(cd); zip_close(z); return false; }
    z->e = calloc((size_t)count + 1, sizeof(ZEntry));
    z->names = malloc((size_t)cdsize + (size_t)count + 1);
    size_t np = 0;
    uint64_t p = 0;
    for (uint64_t i = 0; i < count && z->e && z->names; i++)
    {
        if (p + 46 > cdsize || rd32(cd + p) != 0x02014b50) { break; }
        const unsigned char *h = cd + p;
        ZEntry *e = &z->e[z->n];
        e->flags = rd16(h + 8); e->method = rd16(h + 10); e->crc = rd32(h + 16);
        e->csize = rd32(h + 20); e->usize = rd32(h + 24);
        int nl = rd16(h + 28), xl = rd16(h + 30), cl = rd16(h + 32);
        e->off = rd32(h + 42);
        if (p + 46 + nl + xl + cl > cdsize) { break; }
        const unsigned char *x = h + 46 + nl, *xe = x + xl;
        while (x + 4 <= xe)
        {
            int id = rd16(x), len = rd16(x + 2);
            const unsigned char *d = x + 4;
            if (id == 1)
            {
                if (e->usize == 0xffffffffu && d + 8 <= x + 4 + len) { e->usize = rd64(d); d += 8; }
                if (e->csize == 0xffffffffu && d + 8 <= x + 4 + len) { e->csize = rd64(d); d += 8; }
                if (e->off == 0xffffffffu && d + 8 <= x + 4 + len) { e->off = rd64(d); d += 8; }
            }
            x += 4 + len;
        }
        e->name = z->names + np;
        for (int k = 0; k < nl; k++) { char c = (char)h[46 + k]; z->names[np++] = c == '\\' ? '/' : c; }
        z->names[np++] = 0;
        z->n++;
        p += 46 + nl + xl + cl;
    }
    free(cd);
    if (!z->e || !z->names) { zip_close(z); return false; }
    return true;
}

static bool safe_rel(const char *n)
{
    if (!n[0] || n[0] == '/') { return false; }
    for (const char *p = n; *p;)
    {
        const char *s = strchr(p, '/');
        size_t len = s ? (size_t)(s - p) : strlen(p);
        if (len == 2 && p[0] == '.' && p[1] == '.') { return false; }
        if (!s) { break; }
        p = s + 1;
    }
    return true;
}

/* extracts every entry into outdir. Returns 0, -1 on error, -2 when stopped. */
static int zip_extract(Zip *z, const char *outdir)
{
    unsigned char *in = malloc(1 << 20), *out = malloc(1 << 20);
    int rc = 0;
    for (int i = 0; i < z->n && rc == 0; i++)
    {
        ZEntry *e = &z->e[i];
        if (!safe_rel(e->name)) { rc = -1; break; }
        char path[MAXP];
        pjoin(path, sizeof path, outdir, e->name);
        size_t L = strlen(e->name);
        if (L && e->name[L - 1] == '/') { mkdirs(path); continue; }
        char jx[32];
        ext_of(e->name, jx, sizeof jx);
        if (in_list(jx, k_junk, (int)(sizeof(k_junk) / sizeof(k_junk[0]))) || doc_name(e->name)) { prog_add((long long)e->usize, 0); continue; }
        if ((e->flags & 1) || (e->method != 0 && e->method != 8)) { rc = -1; break; }
        char dir[MAXP];
        scpy(dir, path, sizeof dir);
        char *sl = strrchr(dir, '/');
        if (sl) { *sl = 0; mkdirs(dir); }
        unsigned char lh[30];
        if (pread(z->fd, lh, 30, (off_t)e->off) != 30 || rd32(lh) != 0x04034b50) { rc = -1; break; }
        uint64_t pos = e->off + 30 + rd16(lh + 26) + rd16(lh + 28);
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
        if (fd < 0) { rc = -1; break; }
        unsigned long crc = crc32(0, NULL, 0);
        uint64_t left = e->csize, wrote = 0;
        z_stream zs;
        memset(&zs, 0, sizeof zs);
        bool inflating = e->method == 8;
        if (inflating && inflateInit2(&zs, -15) != Z_OK) { close(fd); rc = -1; break; }
        bool done = false;
        while (!done && rc == 0)
        {
            if (E.stop) { rc = -2; break; }
            size_t want = left > (1 << 20) ? (1 << 20) : (size_t)left;
            ssize_t got = want ? pread(z->fd, in, want, (off_t)pos) : 0;
            if (got < 0 || (want && got == 0)) { rc = -1; break; }
            pos += (uint64_t)got; left -= (uint64_t)got;
            if (!inflating)
            {
                if (got && write(fd, in, (size_t)got) != got) { rc = -1; break; }
                crc = crc32(crc, in, (unsigned)got);
                wrote += (uint64_t)got;
                prog_add(got, 0);
                if (left == 0) { done = true; }
                continue;
            }
            zs.next_in = in; zs.avail_in = (unsigned)got;
            do
            {
                zs.next_out = out; zs.avail_out = 1 << 20;
                int r = inflate(&zs, Z_NO_FLUSH);
                if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) { rc = -1; break; }
                size_t have = (1 << 20) - zs.avail_out;
                if (have && write(fd, out, have) != (ssize_t)have) { rc = -1; break; }
                crc = crc32(crc, out, (unsigned)have);
                wrote += have;
                prog_add((long long)have, 0);
                if (r == Z_STREAM_END) { done = true; break; }
                if (r == Z_BUF_ERROR && zs.avail_in == 0 && left == 0) { rc = -1; break; }
            } while (zs.avail_out == 0 || zs.avail_in > 0);
        }
        if (inflating) { inflateEnd(&zs); }
        close(fd);
        if (rc == 0 && (wrote != e->usize || (uint32_t)crc != e->crc)) { rc = -1; }
        if (rc != 0) { unlink(path); }
    }
    free(in); free(out);
    return rc;
}

/* cap bytes of one entry starting skip bytes in, unpacked in memory (for reading a disc image's header) */
static size_t zip_peek(Zip *z, const ZEntry *e, uint64_t skip, uint8_t *buf, size_t cap)
{
    if ((e->flags & 1) || (e->method != 0 && e->method != 8)) { return 0; }
    unsigned char lh[30];
    if (pread(z->fd, lh, 30, (off_t)e->off) != 30 || rd32(lh) != 0x04034b50) { return 0; }
    uint64_t pos = e->off + 30 + rd16(lh + 26) + rd16(lh + 28);
    if (e->method == 0)
    {
        if (skip >= e->csize) { return 0; }
        size_t want = e->csize - skip < cap ? (size_t)(e->csize - skip) : cap;
        ssize_t got = pread(z->fd, buf, want, (off_t)(pos + skip));
        return got > 0 ? (size_t)got : 0;
    }
    unsigned char *in = malloc(1 << 16), *junk = malloc(1 << 16);
    if (!in || !junk) { free(in); free(junk); return 0; }
    z_stream zs;
    memset(&zs, 0, sizeof zs);
    if (inflateInit2(&zs, -15) != Z_OK) { free(in); free(junk); return 0; }
    uint64_t left = e->csize, out_pos = 0;
    size_t have = 0;
    bool end = false;
    while (!end && have < cap && left > 0)
    {
        size_t want = left > (1 << 16) ? (1 << 16) : (size_t)left;
        ssize_t got = pread(z->fd, in, want, (off_t)pos);
        if (got <= 0) { break; }
        pos += (uint64_t)got; left -= (uint64_t)got;
        zs.next_in = in; zs.avail_in = (unsigned)got;
        while (zs.avail_in > 0 && have < cap)
        {
            /* before the wanted range: inflate into scratch; then straight into buf */
            bool skipping = out_pos < skip;
            uint64_t room = skipping ? (skip - out_pos < (1 << 16) ? skip - out_pos : (1 << 16)) : cap - have;
            zs.next_out = skipping ? junk : buf + have; zs.avail_out = (unsigned)room;
            int r = inflate(&zs, Z_NO_FLUSH);
            size_t made = (size_t)room - zs.avail_out;
            out_pos += made;
            if (!skipping) { have += made; }
            if (r == Z_STREAM_END) { end = true; break; }
            if (r != Z_OK && r != Z_BUF_ERROR) { end = true; break; }
            if (made == 0 && zs.avail_in == 0) { break; }
        }
    }
    inflateEnd(&zs);
    free(in); free(junk);
    return have;
}

/* where a disc image's bytes come from: a loose file, a zip entry, or an entry in a .7z/.rar set */
typedef struct { const char *path; Zip *z; const ZEntry *ze; const char *const *vols; int nv; const char *name; Chd *chd; } DiscSrc;
static int disc_sys_deep(const uint8_t *b, size_t n, long long size, DiscSrc *src);

static int disc_row(const char *e);
static bool disc_ext(const char *e);
static int disc_sys(const uint8_t *b, size_t n, long long size);
static long long disc_rank(const char *n, long long size);
static int sys_by_key(const char *key);
#define ZIP_PEEK 0x10800

/* which system a .zip is for: its files' types, then the header of a disc image inside, then names.
   dext (may be NULL) gets the disc image type inside, if any (those zips are always unpacked). */
static int zip_sys(const char *path, const char *fname, char *dext, long long *usum)
{
    if (dext) { dext[0] = 0; }
    if (usum) { *usum = 0; }
    Zip z;
    if (!zip_open(&z, path)) { return kw_sys(fname); }
    int s = -1, disc = -1;
    long long best_rk = -1;
    char x[32];
    for (int i = 0; i < z.n; i++)
    {
        size_t L = strlen(z.e[i].name);
        if (!L || z.e[i].name[L - 1] == '/' || doc_name(z.e[i].name)) { continue; }
        ext_of(z.e[i].name, x, sizeof x);
        if (usum && !in_list(x, k_junk, (int)(sizeof(k_junk) / sizeof(k_junk[0])))) { *usum += (long long)z.e[i].usize; }
        if (s < 0) { s = ext_sys(x); }
        if (s < 0 && strstr(z.e[i].name, "PS3_GAME/")) { s = sys_by_key("ps3"); }
        long long rk = disc_row(x) >= 0 ? disc_rank(z.e[i].name, (long long)z.e[i].usize) : (!x[0] && z.e[i].usize > (1u << 20)) ? (long long)(z.e[i].usize >> 8) : -1;
        if (rk >= 0 && (disc < 0 || rk > best_rk)) { disc = i; best_rk = rk; }
    }
    if (disc >= 0 && dext) { ext_of(z.e[disc].name, dext, 8); }   /* empty for a package without an extension */
    if (s < 0 && disc >= 0)
    {
        ext_of(z.e[disc].name, x, sizeof x);
        if (disc_ext(x) || !x[0])
        {
            uint8_t *b = malloc(ZIP_PEEK);
            if (b)
            {
                size_t n = zip_peek(&z, &z.e[disc], 0, b, ZIP_PEEK);
                DiscSrc src = { NULL, &z, &z.e[disc], NULL, 0, NULL };
                if (n) { s = disc_sys_deep(b, n, (long long)z.e[disc].usize, &src); }
                free(b);
            }
        }
    }
    if (s < 0) { s = kw_sys(fname); }
    if (s < 0)
    {
        for (int i = 0; i < z.n && s < 0; i++) { s = kw_sys(z.e[i].name); }
    }
    zip_close(&z);
    return s;
}

/* ------------------------------------------------------------------ moving files */
static void tree_size(const char *p, long long *bytes, int *files)
{
    struct stat st;
    if (lstat(p, &st) != 0) { return; }
    if (!S_ISDIR(st.st_mode)) { *bytes += st.st_size; (*files)++; return; }
    DIR *d = opendir(p);
    if (!d) { return; }
    struct dirent *e;
    char c[MAXP];
    while ((e = readdir(d)))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
        pjoin(c, sizeof c, p, e->d_name);
        tree_size(c, bytes, files);
    }
    closedir(d);
}

static int remove_tree(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0) { return 0; }
    if (!S_ISDIR(st.st_mode)) { return unlink(p); }
    DIR *d = opendir(p);
    if (d)
    {
        struct dirent *e;
        char c[MAXP];
        while ((e = readdir(d)))
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
            pjoin(c, sizeof c, p, e->d_name);
            remove_tree(c);
        }
        closedir(d);
    }
    return rmdir(p);
}

/* deletes a tree for the user: counts first, then reports each file and honours Stop.
   Returns 0 done, -1 something could not be deleted, -2 stopped. */
static double g_del_tick;
static int remove_tree_counted(const char *p, int *done)
{
    if (E.stop) { return -2; }
    struct stat st;
    if (lstat(p, &st) != 0) { return 0; }
    if (!S_ISDIR(st.st_mode))
    {
        int r = unlink(p);
        (*done)++;
        double t = now_s();
        if (t - g_del_tick > 0.1)
        {
            g_del_tick = t;
            pthread_mutex_lock(&E.mu); E.prog.files_done = *done; bump(); pthread_mutex_unlock(&E.mu);
        }
        return r == 0 ? 0 : -1;
    }
    int rc = 0;
    DIR *d = opendir(p);
    if (d)
    {
        struct dirent *e;
        char c[MAXP];
        while ((e = readdir(d)))
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
            pjoin(c, sizeof c, p, e->d_name);
            int r = remove_tree_counted(c, done);
            if (r == -2) { rc = -2; break; }
            if (r) { rc = -1; }
        }
        closedir(d);
    }
    if (rc == -2) { return -2; }
    return rmdir(p) == 0 ? rc : -1;
}

/* copies one file under a temporary name, checks the size, then renames it into place */
static int copy_file(const char *src, const char *dst)
{
    char tmp[MAXP];
    snprintf(tmp, sizeof tmp, "%s.partial_sync", dst);
    int in = open(src, O_RDONLY | O_CLOEXEC);
    if (in < 0) { return -1; }
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
    if (out < 0) { close(in); return -1; }
    size_t cap = 4 << 20;
    char *buf = malloc(cap);
    int rc = buf ? 0 : -1;
    while (rc == 0)
    {
        if (E.stop) { rc = -2; break; }
        ssize_t n = read(in, buf, cap);
        if (n < 0) { if (errno == EINTR) { continue; } rc = -1; break; }
        if (n == 0) { break; }
        for (ssize_t w = 0; w < n;)
        {
            ssize_t k = write(out, buf + w, (size_t)(n - w));
            if (k < 0) { if (errno == EINTR) { continue; } rc = -1; break; }
            w += k;
        }
        prog_add(n, 0);
    }
    free(buf);
    if (rc == 0 && fsync(out) != 0) { rc = -1; }
    close(out); close(in);
    if (rc == 0 && (fsize(tmp) != fsize(src) || rename(tmp, dst) != 0)) { rc = -1; }
    if (rc != 0) { unlink(tmp); }
    return rc;
}

/* true when two files have the same contents. Small files are compared in full; big ones (ISOs, NSPs)
   by their first and last 4 MB and 16 samples in between, which is enough to tell revisions apart. */
static bool same_contents(const char *a, const char *b, long long size)
{
    int fa = open(a, O_RDONLY | O_CLOEXEC), fb = open(b, O_RDONLY | O_CLOEXEC);
    bool same = fa >= 0 && fb >= 0;
    size_t cap = 1 << 20;
    char *x = malloc(cap), *y = malloc(cap);
    if (!x || !y) { same = false; }
    long long full = 64ll << 20;
    long long pos[40][2];
    int np = 0;
    if (size <= full) { for (long long o = 0; o < size && np < 40; o += full) { pos[np][0] = 0; pos[np][1] = size; np++; } }
    else
    {
        pos[np][0] = 0; pos[np][1] = 4ll << 20; np++;
        pos[np][0] = size - (4ll << 20); pos[np][1] = 4ll << 20; np++;
        for (int i = 1; i <= 16; i++) { pos[np][0] = size / 17 * i; pos[np][1] = 1 << 16; np++; }
    }
    for (int i = 0; i < np && same; i++)
    {
        long long off = pos[i][0], left = pos[i][1];
        while (left > 0 && same)
        {
            size_t k = left > (long long)cap ? cap : (size_t)left;
            ssize_t ra = pread(fa, x, k, (off_t)off), rbn = pread(fb, y, k, (off_t)off);
            if (ra != (ssize_t)k || rbn != (ssize_t)k || memcmp(x, y, k)) { same = false; }
            off += (long long)k; left -= (long long)k;
        }
    }
    if (fa >= 0) { close(fa); }
    if (fb >= 0) { close(fb); }
    free(x); free(y);
    return same;
}

/* ------------------------------------------------------------------ move journal
   Every file a sort touches is written down in data_dir/move-journal.txt, one tab-separated line each:
     B id time label      a sort starts            I name             the download being sorted
     P src dst            about to move            M size src dst     moved (size -1: folder, by bytes below)
     S size src dst       the same file was already at dst, so src was removed
     U size dst           unpacked/unzipped here   A size src kept    archive part moved to _Processed Archives
     X src                deleted (an unpacked archive), can't be brought back
     E id moved           the sort finished        R id               the sort was undone
   "Undo last sort" reads it backwards; on start, a P with no result means the app was stopped mid-copy. */
enum { JM_OFF, JM_MOVE, JM_UNPACK, JM_KEEP };
static int g_jmode;
static int g_jfd = -1;
static long g_jbatch, g_jlast;
static bool g_jbegun, g_jitem_out;
static char g_jlabel[64], g_jitem[256];
static void jpath(char *p, size_t n) { pjoin(p, n, E.data_dir, "move-journal.txt"); }
static bool jok(const char *s) { return !strchr(s, '\t') && !strchr(s, '\n') && !strchr(s, '\r'); }
static void jraw(const char *s) { size_t n = strlen(s); if (g_jfd >= 0 && write(g_jfd, s, n) != (ssize_t)n) { } }
__attribute__((format(printf, 1, 2))) static void jline(const char *fmt, ...)
{
    if (g_jfd < 0) { return; }
    char buf[MAXP * 2 + 160];
    if (!g_jbegun)
    {
        snprintf(buf, sizeof buf, "B\t%ld\t%ld\t%s\n", g_jbatch, (long)time(NULL), g_jlabel);
        jraw(buf); g_jbegun = true;
    }
    if (!g_jitem_out && g_jitem[0])
    {
        snprintf(buf, sizeof buf, "I\t%s\n", jok(g_jitem) ? g_jitem : "?");
        jraw(buf); g_jitem_out = true;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    jraw(buf);
}
static void journal_begin(const char *label)
{
    char p[MAXP];
    jpath(p, sizeof p);
    g_jfd = open(p, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    long id = (long)time(NULL);
    g_jbatch = id > g_jlast ? id : g_jlast + 1;
    g_jlast = g_jbatch;
    g_jbegun = false; g_jitem[0] = 0; g_jitem_out = false;
    scpy(g_jlabel, label, sizeof g_jlabel);
}
static void journal_item(const char *name) { scpy(g_jitem, name, sizeof g_jitem); g_jitem_out = false; if (g_jfd >= 0) { fsync(g_jfd); } }
static void journal_end(int moved)
{
    if (g_jfd < 0) { return; }
    if (g_jbegun) { char b[64]; snprintf(b, sizeof b, "E\t%ld\t%d\n", g_jbatch, moved); jraw(b); fsync(g_jfd); }
    close(g_jfd); g_jfd = -1;
}
/* what move_merge records, depending on why it's moving something */
static void jrec_pending(const char *src, const char *dst) { if (g_jmode != JM_OFF && jok(src) && jok(dst)) { jline("P\t%s\t%s\n", src, dst); } }
static void jrec_done(const char *src, const char *dst, long long size)
{
    if (g_jmode == JM_OFF) { return; }
    if (!jok(src) || !jok(dst)) { jline("X\t(a name with a tab or line break)\n"); return; }
    if (g_jmode == JM_MOVE) { jline("M\t%lld\t%s\t%s\n", size, src, dst); }
    else if (g_jmode == JM_UNPACK) { jline("U\t%lld\t%s\n", size, dst); }
    else { jline("A\t%lld\t%s\t%s\n", size, src, dst); }
}
static void jrec_same(const char *src, const char *dst, long long size)
{
    if (g_jmode == JM_OFF || g_jmode == JM_UNPACK) { return; }   /* an unpacked file that was already there: not ours to remove */
    if (!jok(src) || !jok(dst)) { jline("X\t(a name with a tab or line break)\n"); return; }
    jline("S\t%lld\t%s\t%s\n", size, src, dst);
}
static void jrec_deleted(const char *src) { if (g_jfd >= 0) { jline("X\t%s\n", jok(src) ? src : "?"); } }

/* Moves a file or folder. Into an existing folder it merges: a file that is already there with the
   same contents is treated as done (the source copy is removed); a different file of the same name is kept
   under a new name. Nothing at the destination is ever overwritten. */
static bool same_file(const char *a, const char *b)
{
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}
static int move_merge(const char *src, const char *dst)
{
    struct stat st;
    if (stat(src, &st) != 0) { return -1; }
    /* already there (the same path, or the same file by another name, e.g. "GBA" vs "gba" on storage that
       ignores case): nothing to move. Without this the "same contents" check below would delete it. */
    if (same_file(src, dst)) { return 0; }
    if (S_ISDIR(st.st_mode))
    {
        if (!exists(dst))
        {
            char parent[MAXP];
            scpy(parent, dst, sizeof parent);
            char *s = strrchr(parent, '/');
            if (s) { *s = 0; mkdirs(parent); }
            if (rename(src, dst) == 0)
            {
                long long b = 0; int f = 0;
                tree_size(dst, &b, &f);
                prog_add(b, f);
                jrec_done(src, dst, b);
                return 0;
            }
        }
        if (mkdirs(dst) != 0) { return -1; }
        DIR *d = opendir(src);
        if (!d) { return -1; }
        struct dirent *e;
        int rc = 0;
        char a[MAXP], b[MAXP];
        while (rc != -2 && (e = readdir(d)))
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
            pjoin(a, sizeof a, src, e->d_name);
            pjoin(b, sizeof b, dst, e->d_name);
            int r = move_merge(a, b);
            if (r != 0) { rc = r; }
        }
        closedir(d);
        if (rc == 0) { rmdir(src); }
        return rc;
    }
    char target[MAXP];
    if (exists(dst))
    {
        if (fsize(dst) == st.st_size && same_contents(src, dst, st.st_size))
        {
            prog_add(st.st_size, 1);
            int r = unlink(src);
            if (r == 0) { jrec_same(src, dst, st.st_size); }
            return r;
        }
        unique_path(target, sizeof target, dst);
    }
    else { scpy(target, dst, sizeof target); }
    char parent[MAXP];
    scpy(parent, target, sizeof parent);
    char *s = strrchr(parent, '/');
    if (s) { *s = 0; mkdirs(parent); }
    const char *nm = strrchr(src, '/');
    prog_detail(nm ? nm + 1 : src);
    jrec_pending(src, target);
    if (rename(src, target) == 0) { prog_add(st.st_size, 1); jrec_done(src, target, st.st_size); return 0; }
    if (errno != EXDEV) { return -1; }
    int rc = copy_file(src, target);
    if (rc == 0) { prog_add(0, 1); unlink(src); jrec_done(src, target, st.st_size); }
    return rc;
}

/* ------------------------------------------------------------------ space */
static void nearest_dir(char *probe, size_t n, const char *path)
{
    scpy(probe, path, n);
    while (probe[0] && !is_dir(probe)) { char *s = strrchr(probe, '/'); if (!s || s == probe) { break; } *s = 0; }
}
#ifdef HOST
/* desktop tests: pretend the SD card is a separate, nearly full drive */
static bool on_fake_sd(const char *p) { return !strncmp(p, STORAGE_ROOT "/", SR_LEN + 1) && sd_id_prefix(p + SR_LEN + 1); }
#endif
static long long free_space(const char *path)
{
#ifdef HOST
    const char *f = getenv(on_fake_sd(path) ? "ROMTOOLS_FAKE_FREE_SD" : "ROMTOOLS_FAKE_FREE_INT");
    if (f) { return strtoll(f, NULL, 10); }
#endif
    char probe[MAXP];
    nearest_dir(probe, sizeof probe, path);
    struct statvfs v;
    if (statvfs(probe, &v) != 0) { return -1; }
    return (long long)v.f_bavail * (long long)v.f_frsize;
}
/* true when a and b are on the same file system, so a move between them is a rename and takes no space */
static bool same_storage(const char *a, const char *b)
{
#ifdef HOST
    if (getenv("ROMTOOLS_SPLIT_SD") && on_fake_sd(a) != on_fake_sd(b)) { return false; }
#endif
    char pa[MAXP], pb[MAXP];
    nearest_dir(pa, sizeof pa, a); nearest_dir(pb, sizeof pb, b);
    struct stat x, y;
    return stat(pa, &x) == 0 && stat(pb, &y) == 0 && x.st_dev == y.st_dev;
}
#define SPACE_MARGIN (64ll << 20)   /* always left free */

/* the bytes an item takes up on the storage it goes to, and which storage that is */
static long long item_need(const Settings *cfg, bool sd_ok, const DlItem *it, int force_sys, int *st_out)
{
    int sys = force_sys == -2 ? it->sys : force_sys;
    int st = storage_for(cfg, sd_ok, sys >= 0 ? g_systems[sys].folder : UNSORTED);
    *st_out = st;
    if (it->kind == DK_UNPACK || (it->kind == DK_SKIP && it->arc_ok)) { return it->unpacked; }   /* unpacked on that storage */
    if (it->kind == DK_EXTRACT && force_sys == -2) { return it->unpacked; }
    return same_storage(cfg->downloads, storage_base(cfg, st)) ? 0 : it->size;
}

/* ------------------------------------------------------------------ the sorter */
typedef struct { char name[256]; long long size; double since; } Seen;
static Seen *g_seen; static int g_nseen;

static bool stable(const char *name, long long size, double now)
{
    for (int i = 0; i < g_nseen; i++)
    {
        if (strcmp(g_seen[i].name, name)) { continue; }
        if (g_seen[i].size != size) { g_seen[i].size = size; g_seen[i].since = now; return false; }
        return now - g_seen[i].since >= STABLE_SECONDS;
    }
    g_seen = realloc(g_seen, sizeof(Seen) * (size_t)(g_nseen + 1));
    scpy(g_seen[g_nseen].name, name, 256);
    g_seen[g_nseen].size = size; g_seen[g_nseen].since = now;
    g_nseen++;
    return false;
}

static bool recently_written(const struct stat *st)
{
    time_t t = time(NULL);
    return (double)(t - st->st_mtim.tv_sec) < STABLE_SECONDS;
}


/* ------------------------------------------------------------------ .rar / .7z sets */
typedef struct { long num; char name[256]; } Part;
typedef struct { Part *p; int n; bool complete; char base[256]; } ArcSet;

static int cmp_part(const void *a, const void *b) { long x = ((const Part *)a)->num, y = ((const Part *)b)->num; return x < y ? -1 : x > y; }

static bool all_digits(const char *s, size_t n) { if (!n) { return false; } for (size_t i = 0; i < n; i++) { if (s[i] < '0' || s[i] > '9') { return false; } } return true; }

/* finds every part of the set that `first` opens (.partN.rar, .rar + .r00..., .7z, .001...) */
static void arc_set(const char *dir, const char *first, ArcSet *as)
{
    memset(as, 0, sizeof *as);
    size_t L = strlen(first);
    int mode = 0;
    char prefix[256] = "";
    if (ends_ci(first, ".rar"))
    {
        const char *q = first + L - 4, *d = q;
        while (d > first && d[-1] >= '0' && d[-1] <= '9') { d--; }
        if (d < q && d - first >= 5 && !strncasecmp(d - 5, ".part", 5)) { mode = 1; snprintf(prefix, sizeof prefix, "%.*s", (int)(d - 5 - first), first); }
        else { mode = 2; snprintf(prefix, sizeof prefix, "%.*s", (int)(L - 4), first); }
    }
    else if (ends_ci(first, ".001")) { mode = 3; snprintf(prefix, sizeof prefix, "%.*s", (int)(L - 3), first); }
    /* display name without the archive extensions */
    snprintf(as->base, sizeof as->base, "%s", mode == 1 || mode == 2 ? prefix : first);
    if (mode == 3) { as->base[strlen(as->base) - 1] = 0; }
    if (ends_ci(as->base, ".7z")) { as->base[strlen(as->base) - 3] = 0; }
    if (mode == 0)
    {
        as->p = calloc(1, sizeof(Part)); as->n = 1; as->complete = true;
        scpy(as->p[0].name, first, 256);
        return;
    }
    size_t pl = strlen(prefix);
    int cap = 0;
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d)))
    {
        const char *n = e->d_name;
        size_t nl = strlen(n);
        if (nl <= pl || strncasecmp(n, prefix, pl)) { continue; }
        const char *t = n + pl;
        size_t tl = nl - pl;
        long num;
        if (mode == 1 && tl > 9 && !strncasecmp(t, ".part", 5) && ends_ci(t, ".rar") && all_digits(t + 5, tl - 9)) { num = strtol(t + 5, NULL, 10); }
        else if (mode == 2 && !strcasecmp(t, ".rar")) { num = -1; }
        else if (mode == 2 && (tl == 4 || tl == 5) && t[0] == '.' && (t[1] == 'r' || t[1] == 'R') && all_digits(t + 2, tl - 2)) { num = strtol(t + 2, NULL, 10); }
        else if (mode == 3 && tl == 3 && all_digits(t, 3)) { num = strtol(t, NULL, 10); }
        else { continue; }
        if (as->n == cap) { cap = cap ? cap * 2 : 16; as->p = realloc(as->p, sizeof(Part) * (size_t)cap); }
        as->p[as->n].num = num;
        scpy(as->p[as->n].name, n, 256);
        as->n++;
    }
    if (d) { closedir(d); }
    if (as->n > 1) { qsort(as->p, (size_t)as->n, sizeof(Part), cmp_part); }
    long expect = mode == 1 ? 1 : (mode == 2 ? -1 : 1);
    as->complete = as->n > 0;
    for (int i = 0; i < as->n; i++, expect++) { if (as->p[i].num != expect) { as->complete = false; break; } }
}

static const char **arc_paths(const char *dir, ArcSet *as, char (**store)[MAXP])
{
    *store = malloc(sizeof(char[MAXP]) * (size_t)(as->n ? as->n : 1));
    const char **v = malloc(sizeof(char *) * (size_t)(as->n ? as->n : 1));
    for (int i = 0; i < as->n; i++) { pjoin((*store)[i], MAXP, dir, as->p[i].name); v[i] = (*store)[i]; }
    return v;
}


/* ---- 4. disc images: .iso/.bin/.img are used by several systems, so the disc's own header decides */
static int sys_by_key(const char *key);
/* which disc file inside an archive to check: the data track of a multi-track CD ("(Track 1)"), else the biggest */
static long long disc_rank(const char *n, long long size)
{
    bool t1 = strstr(n, "(Track 1)") || strstr(n, "(Track 01)") || strstr(n, "(track 1)") || strstr(n, "(track 01)");
    return t1 ? (1LL << 62) : size;
}
static const char *k_disc[][14] = {
    /* type, then the systems that use it */
    { "iso", "gc", "wii", "ps2", "psp", "psx", "ps3", "xbox", "xbox360", "saturn", "dreamcast", "segacd", "3do", "cdimono1" },
    { "ciso", "gc", "wii", "psp" }, { "cso", "psp" }, { "zso", "psp" }, { "wbfs", "wii" }, { "gcm", "gc" },
    { "chd", "psx", "ps2", "saturn", "dreamcast", "segacd", "pcenginecd", "3do", "cdimono1", "atarijaguarcd" },
    { "bin", "psx", "ps2", "saturn", "segacd", "pcenginecd", "3do", "cdimono1", "atarijaguarcd" },
    { "cue", "psx", "ps2", "saturn", "segacd", "pcenginecd", "3do", "cdimono1", "atarijaguarcd" },
    { "img", "psx", "saturn", "segacd", "pcenginecd" },
};
static int disc_row(const char *e) { for (int i = 0; i < (int)(sizeof k_disc / sizeof k_disc[0]); i++) { if (!strcmp(e, k_disc[i][0])) { return i; } } return -1; }
/* disc types whose header can be read here (chd and cue can't, but still narrow the picker) */
static bool disc_ext(const char *e) { return !strcmp(e, "iso") || !strcmp(e, "bin") || !strcmp(e, "img") || !strcmp(e, "gcm") || !strcmp(e, "ciso") || !strcmp(e, "cso") || !strcmp(e, "zso"); }
int disc_systems(const char *ext, int *out, int max)
{
    int r = disc_row(ext), n = 0;
    if (r < 0) { return 0; }
    for (int i = 1; i < 14 && k_disc[r][i] && n < max; i++) { int s = sys_by_key(k_disc[r][i]); if (s >= 0) { out[n++] = s; } }
    return n;
}
static uint32_t le32p(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t be32p(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
#define DISC_PEEK 0x10800   /* 66 KB: the Xbox header sits at 64 KB */
static int disc_sys(const uint8_t *b, size_t n, long long size)
{
    const char *k = NULL;
    static const uint8_t sync[12] = { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0 };
    if (n >= 16 && !memcmp(b, "CISO", 4))
    {
        /* GameCube/Wii CISO: block size, a 0x7ff8-byte block map, data from 0x8000 (the disc header first,
           when block 0 is present). PSP CSO uses the same magic with 2048-byte compressed blocks. */
        uint32_t bs = le32p(b + 4);
        if (n >= 0x8000 + 0x20 && bs >= 0x8000 && (bs & (bs - 1)) == 0 && b[8] == 1)
        {
            if (be32p(b + 0x8000 + 0x1c) == 0xC2339F3Du) { k = "gc"; }
            else if (be32p(b + 0x8000 + 0x18) == 0x5D1C9EA3u) { k = "wii"; }
        }
        if (!k && n >= 24 && le32p(b + 16) == 0x800) { k = "psp"; }
    }
    else if (n >= 4 && !memcmp(b, "ZISO", 4)) { k = "psp"; }
    else if (n >= 4 && !memcmp(b, "WBFS", 4)) { k = "wii"; }
    else if (n >= 0x20 && be32p(b + 0x1c) == 0xC2339F3Du) { k = "gc"; }
    else if (n >= 0x20 && be32p(b + 0x18) == 0x5D1C9EA3u) { k = "wii"; }
    else if (n >= 15 && !memcmp(b, "SEGA SEGASATURN", 15)) { k = "saturn"; }
    else if (n >= 31 && !memcmp(b + 16, "SEGA SEGASATURN", 15)) { k = "saturn"; }
    else if (n >= 15 && !memcmp(b, "SEGA SEGAKATANA", 15)) { k = "dreamcast"; }
    else if ((n >= 14 && !memcmp(b, "SEGADISCSYSTEM", 14)) || (n >= 30 && !memcmp(b + 16, "SEGADISCSYSTEM", 14))) { k = "segacd"; }
    else if ((n >= 7 && b[0] == 1 && !memcmp(b + 1, "ZZZZZ", 5) && b[6] == 1) || (n >= 23 && b[16] == 1 && !memcmp(b + 17, "ZZZZZ", 5) && b[22] == 1)) { k = "3do"; }
    else if (n >= 0x10000 + 20 && !memcmp(b + 0x10000, "MICROSOFT*XBOX*MEDIA", 20)) { k = "xbox"; }
    else if (n >= 0x8006 && !memcmp(b + 0x8001, "CD-I ", 5)) { k = "cdimono1"; }
    else if (n >= 0x8008 + 11 && !memcmp(b + 0x8001, "CD001", 5))
    {
        /* ISO 9660 with 2048-byte sectors: the volume's system name says whose disc it is */
        if (!memcmp(b + 0x8008, "PSP GAME", 8)) { k = "psp"; }
        else if (!memcmp(b + 0x8028, "PS3VOLUME", 9)) { k = "ps3"; }
        else if (!memcmp(b + 0x8008, "PLAYSTATION", 11)) { k = size > (800LL << 20) ? "ps2" : "psx"; }
    }
    else if (n >= 16 * 2352 + 24 + 19 && !memcmp(b, sync, 12))
    {
        /* raw 2352-byte sectors (.bin): sector 16 holds the same volume header */
        for (int m = 0; m < 2 && !k; m++)
        {
            const uint8_t *v = b + 16 * 2352 + (m ? 16 : 24);
            if (!memcmp(v + 1, "CD001", 5) && !memcmp(v + 8, "PLAYSTATION", 11)) { k = size > (800LL << 20) ? "ps2" : "psx"; }
            else if (!memcmp(v + 1, "CD-I ", 5)) { k = "cdimono1"; }
        }
    }
    return k ? sys_by_key(k) : -1;
}

/* n bytes at off from a disc image, wherever it lives */
static size_t disc_read(DiscSrc *d, uint64_t off, uint8_t *buf, size_t n)
{
    if (d->path)
    {
        int fd = open(d->path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) { return 0; }
        ssize_t got = pread(fd, buf, n, (off_t)off);
        close(fd);
        return got > 0 ? (size_t)got : 0;
    }
    if (d->z) { return zip_peek(d->z, d->ze, off, buf, n); }
    if (d->chd) { return chd_read(d->chd, off, buf, n); }
    if (d->vols)
    {
        UaJob pk;
        memset(&pk, 0, sizeof pk);
        pk.peek_name = d->name; pk.peek_buf = buf; pk.peek_cap = n; pk.peek_skip = (long long)off;
        ua_extract(d->vols, d->nv, "/peek", &pk);
        return pk.peek_len;
    }
    return 0;
}

/* an Xbox-format disc (the XDVDFS header at base + 64 KB): Xbox 360 if its root folder has default.xex,
   original Xbox if it has default.xbe. -1 if there is no header there. */
static int xbox_kind(DiscSrc *d, uint64_t base, int fallback)
{
    uint8_t h[32];
    if (disc_read(d, base + 0x10000, h, sizeof h) < 28 || memcmp(h, "MICROSOFT*XBOX*MEDIA", 20)) { return -1; }
    uint32_t sec = (uint32_t)h[20] | ((uint32_t)h[21] << 8) | ((uint32_t)h[22] << 16) | ((uint32_t)h[23] << 24);
    uint32_t len = (uint32_t)h[24] | ((uint32_t)h[25] << 8) | ((uint32_t)h[26] << 16) | ((uint32_t)h[27] << 24);
    if (len > 65536) { len = 65536; }
    if (len < 16) { return fallback; }
    uint8_t *root = malloc(len);
    if (!root) { return fallback; }
    size_t got = disc_read(d, base + (uint64_t)sec * 2048, root, len);
    int r = fallback;
    for (size_t i = 0; i + 11 <= got; i++)
    {
        if (strncasecmp((const char *)root + i, "default.xex", 11) == 0) { r = sys_by_key("xbox360"); break; }
        if (strncasecmp((const char *)root + i, "default.xbe", 11) == 0) { r = sys_by_key("xbox"); break; }
    }
    free(root);
    return r;
}

/* disc_sys, plus the checks that need to look further into the image: Xbox vs Xbox 360 */
static int disc_sys_deep(const uint8_t *b, size_t n, long long size, DiscSrc *src)
{
    int xbox = sys_by_key("xbox"), x360 = sys_by_key("xbox360");
    /* Xbox Live packages (Xbox 360 digital games) */
    if (n >= 4 && (!memcmp(b, "CON ", 4) || !memcmp(b, "LIVE", 4) || !memcmp(b, "PIRS", 4))) { return x360; }
    int s = disc_sys(b, n, size);
    if (s == xbox) { int k = xbox_kind(src, 0, xbox); return k >= 0 ? k : xbox; }   /* trimmed image: read its root folder */
    if (s >= 0 || size < (1LL << 31)) { return s; }
    /* full Redump images: the game partition sits at a fixed spot for each disc generation */
    int k = xbox_kind(src, 0x2080000, x360);                 /* XGD3 (Xbox 360) */
    if (k < 0) { k = xbox_kind(src, 0xFDA0000, x360); }      /* XGD2 (Xbox 360) */
    if (k < 0) { k = xbox_kind(src, 0x18300000, xbox); }     /* XGD1 (original Xbox) */
    return k;
}

static int disc_file_sys(const char *path, long long size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return -1; }
    uint8_t *b = malloc(DISC_PEEK);
    ssize_t n = b ? pread(fd, b, DISC_PEEK, 0) : -1;
    close(fd);
    DiscSrc src = { path, NULL, NULL, NULL, 0, NULL };
    int s = n > 0 ? disc_sys_deep(b, (size_t)n, size, &src) : -1;
    free(b);
    return s;
}

/* a .chd: its metadata says CD, GD-ROM or DVD; for a CD or DVD the first sectors are decompressed and
   their header read like any other disc image. diag gets the reason when no system could be told. */
static int chd_file_sys(const char *path, char *diag, size_t dn)
{
    char why[160] = "";
    diag[0] = 0;
    Chd *c = chd_open(path, why, sizeof why);
    if (!c) { snprintf(diag, dn, "CHD: %s", why); return -1; }
    int s = -1, k = chd_kind(c);
    if (k == CHD_GD) { s = sys_by_key("dreamcast"); }
    else if (k == CHD_CD || k == CHD_DVD)
    {
        uint8_t *b = malloc(DISC_PEEK);
        size_t n = b ? chd_read(c, 0, b, DISC_PEEK) : 0;
        DiscSrc src = { NULL, NULL, NULL, NULL, 0, NULL, c };
        if (n) { s = disc_sys_deep(b, n, chd_data_size(c), &src); }
        if (k == CHD_DVD && s == sys_by_key("psx")) { s = sys_by_key("ps2"); }   /* PlayStation discs on DVD are PS2 */
        if (s < 0)
        {
            const char *t = chd_track1_type(c);
            if (k == CHD_CD && !strcmp(t, "AUDIO")) { snprintf(diag, dn, "CHD: track 1 is audio, so there's no header to read"); }
            else if (!n) { snprintf(diag, dn, "CHD: track 1 (%s) uses a compression ROM Tools can't read", k == CHD_DVD ? "DVD" : t); }
            else { snprintf(diag, dn, "CHD: no known disc header on %s", k == CHD_DVD ? "the DVD" : "track 1"); }
        }
        free(b);
    }
    else { snprintf(diag, dn, "CHD: a hard disk image, not a disc"); }
    chd_close(c);
    return s;
}

typedef struct { int sys; char joined[3000]; size_t jl; long long total; int files; char disc[512]; long long disc_size, disc_rank; char dext[8]; } NameCtx;
static void on_arc_name(void *c, const char *n, long long size, bool dir)
{
    NameCtx *x = c;
    if (dir) { return; }
    x->total += size; x->files++;
    if (doc_name(n)) { return; }
    char e[32];
    ext_of(n, e, sizeof e);
    if (in_list(e, k_junk, (int)(sizeof(k_junk) / sizeof(k_junk[0])))) { return; }
    if (x->sys < 0) { x->sys = ext_sys(e); }
    if (x->sys < 0 && strstr(n, "PS3_GAME/")) { x->sys = sys_by_key("ps3"); }   /* a PlayStation 3 game folder */
    /* disc images, and big files without an extension (Xbox Live packages), lower priority */
    bool cand = disc_row(e) >= 0 || (!e[0] && size > (1LL << 20));
    long long rk = disc_row(e) >= 0 ? disc_rank(n, size) : size >> 8;
    if (cand && rk > x->disc_rank && strlen(n) < sizeof x->disc) { scpy(x->disc, n, sizeof x->disc); x->disc_size = size; x->disc_rank = rk; scpy(x->dext, e, sizeof x->dext); }
    size_t k = strlen(n);
    if (x->jl + k + 2 < sizeof x->joined) { memcpy(x->joined + x->jl, n, k); x->jl += k; x->joined[x->jl++] = ' '; x->joined[x->jl] = 0; }
}

/* listing results are cached: the downloads folder is checked every few seconds */
typedef struct { char kind; char name[256]; long long size; long mtime; int rc, sys, files; long long unpacked; char note[160]; char diag[220]; char dext[8]; } LCache;
#define LC_MAX 256
static LCache g_lc[LC_MAX]; static int g_lcn;
static bool g_lc_dirty;
int g_cache_hits;

/* The checks are saved in data_dir/archive-checks.txt, so a big .7z or .chd isn't read again every time
   the app starts. An entry is only used while the file's name, size and time are unchanged, and the
   whole file is dropped when the app version changes (detection may have improved). */
#define LC_HEAD "ROMTOOLS-CHECKS\t1\t" APP_VERSION "\n"
static void lc_path(char *p, size_t n) { pjoin(p, n, E.data_dir, "archive-checks.txt"); }

static LCache *lc_find(char kind, const char *name, long long size, long mt)
{
    for (int i = 0; i < g_lcn; i++)
    {
        LCache *c = &g_lc[i];
        if (c->kind == kind && c->size == size && c->mtime == mt && !strcmp(c->name, name)) { g_cache_hits++; return c; }
    }
    return NULL;
}

static LCache *lc_new(void)
{
    if (g_lcn == LC_MAX) { memmove(g_lc, g_lc + 1, sizeof(LCache) * (LC_MAX - 1)); g_lcn--; }
    LCache *c = &g_lc[g_lcn++];
    memset(c, 0, sizeof *c);
    g_lc_dirty = true;
    return c;
}

/* splits a line on tabs in place; returns the field count */
static int tabs(char *line, char **f, int max)
{
    int n = 0;
    f[n++] = line;
    for (char *p = line; *p && n < max; p++) { if (*p == '\t') { *p = 0; f[n++] = p + 1; } }
    return n;
}

static void lc_load(void)
{
    char p[MAXP];
    lc_path(p, sizeof p);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0 || st.st_size > (4 << 20)) { close(fd); return; }
    char *buf = malloc((size_t)st.st_size + 1);
    ssize_t n = buf ? read(fd, buf, (size_t)st.st_size) : -1;
    close(fd);
    if (n <= 0) { free(buf); return; }
    buf[n] = 0;
    if (strncmp(buf, LC_HEAD, strlen(LC_HEAD))) { free(buf); return; }
    for (char *line = buf + strlen(LC_HEAD); line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        char *f[12];
        if (tabs(line, f, 12) == 11 && (f[0][0] == 'a' || f[0][0] == 'c') && g_lcn < LC_MAX)
        {
            LCache *c = &g_lc[g_lcn++];
            memset(c, 0, sizeof *c);
            c->kind = f[0][0];
            scpy(c->name, f[1], sizeof c->name);
            c->size = strtoll(f[2], NULL, 10); c->mtime = strtol(f[3], NULL, 10); c->rc = (int)strtol(f[4], NULL, 10);
            c->sys = strcmp(f[5], "-") ? sys_by_key(f[5]) : -1;
            c->files = (int)strtol(f[6], NULL, 10); c->unpacked = strtoll(f[7], NULL, 10);
            scpy(c->dext, f[8], sizeof c->dext); scpy(c->note, f[9], sizeof c->note); scpy(c->diag, f[10], sizeof c->diag);
        }
        line = nl ? nl + 1 : NULL;
    }
    free(buf);
}

static void lc_save(void)
{
    if (!g_lc_dirty) { return; }
    g_lc_dirty = false;
    char p[MAXP], tmp[MAXP + 8];
    lc_path(p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) { return; }
    bool ok = write(fd, LC_HEAD, strlen(LC_HEAD)) == (ssize_t)strlen(LC_HEAD);
    char line[1200];
    for (int i = 0; i < g_lcn && ok; i++)
    {
        LCache *c = &g_lc[i];
        if (!jok(c->name) || !jok(c->note) || !jok(c->diag)) { continue; }
        int k = snprintf(line, sizeof line, "%c\t%s\t%lld\t%ld\t%d\t%s\t%d\t%lld\t%s\t%s\t%s\n", c->kind, c->name, c->size, c->mtime, c->rc,
                         c->sys >= 0 ? g_systems[c->sys].key : "-", c->files, c->unpacked, c->dext, c->note, c->diag);
        if (k > 0 && k < (int)sizeof line) { ok = write(fd, line, (size_t)k) == k; }
    }
    if (ok && fsync(fd) != 0) { ok = false; }
    close(fd);
    if (!ok || rename(tmp, p) != 0) { unlink(tmp); }
}

static void lc_forget(const char *name)
{
    for (int i = 0; i < g_lcn;)
    {
        if (!strcmp(g_lc[i].name, name)) { memmove(g_lc + i, g_lc + i + 1, sizeof(LCache) * (size_t)(g_lcn - i - 1)); g_lcn--; g_lc_dirty = true; }
        else { i++; }
    }
}

/* a loose .chd, through the cache */
static int chd_sys_cached(const char *dir, const char *name, const struct stat *st, char *diag, size_t dn)
{
    LCache *c = lc_find('c', name, st->st_size, (long)st->st_mtim.tv_sec);
    if (!c)
    {
        char p[MAXP], d[220];
        pjoin(p, sizeof p, dir, name);
        int s = chd_file_sys(p, d, sizeof d);
        c = lc_new();
        c->kind = 'c'; scpy(c->name, name, sizeof c->name); c->size = st->st_size; c->mtime = (long)st->st_mtim.tv_sec;
        c->sys = s; scpy(c->diag, d, sizeof c->diag); scpy(c->dext, "chd", sizeof c->dext);
    }
    scpy(diag, c->diag, dn);
    return c->sys;
}
typedef struct { char name[256]; long long size; char msg[160]; } Fail;
static Fail g_fail[64]; static int g_nfail;

static const char *failed_msg(const char *name, long long size)
{
    for (int i = 0; i < g_nfail; i++) { if (!strcmp(g_fail[i].name, name) && g_fail[i].size == size) { return g_fail[i].msg; } }
    return NULL;
}

static void add_failure(const char *name, long long size, const char *msg)
{
    pthread_mutex_lock(&E.mu);
    int i = 0;
    while (i < g_nfail && strcmp(g_fail[i].name, name)) { i++; }
    if (i == g_nfail) { if (g_nfail == 64) { memmove(g_fail, g_fail + 1, sizeof(Fail) * 63); g_nfail--; i = 63; } g_nfail++; }
    scpy(g_fail[i].name, name, 256); g_fail[i].size = size; scpy(g_fail[i].msg, msg, 160);
    pthread_mutex_unlock(&E.mu);
}

void engine_retry(const char *name)
{
    lc_forget(name);
    for (int i = 0; i < g_nfail; i++) { if (!strcmp(g_fail[i].name, name)) { memmove(g_fail + i, g_fail + i + 1, sizeof(Fail) * (size_t)(g_nfail - i - 1)); g_nfail--; break; } }
    engine_refresh();
}

static void classify_archive(const Settings *cfg, bool sd_ok, const char *dir, const char *name, DlItem *it, bool watch, double now)
{
    ArcSet as;
    arc_set(dir, name, &as);
    long long tot = 0; long mt = 0; bool waiting = false;
    char p[MAXP];
    for (int i = 0; i < as.n; i++)
    {
        struct stat st;
        pjoin(p, sizeof p, dir, as.p[i].name);
        if (stat(p, &st) != 0) { waiting = true; continue; }
        tot += st.st_size;
        if (st.st_mtim.tv_sec > mt) { mt = st.st_mtim.tv_sec; }
        if (recently_written(&st) || (watch && !stable(as.p[i].name, st.st_size, now))) { waiting = true; }
    }
    it->size = tot; it->nparts = as.n;
    if (waiting) { it->kind = DK_WAIT; free(as.p); return; }
    if (!as.complete) { it->kind = DK_PARTS; snprintf(it->note, sizeof it->note, "Waiting for the other parts (%d so far)", as.n); free(as.p); return; }
    pthread_mutex_lock(&E.mu);
    const char *fm = failed_msg(name, tot);
    if (fm) { it->kind = DK_ARCHIVE; it->failed = true; snprintf(it->note, sizeof it->note, "Couldn't unpack: %s", fm); }
    pthread_mutex_unlock(&E.mu);
    if (it->failed) { it->sys = kw_sys(as.base); free(as.p); return; }
    LCache *c = lc_find('a', name, tot, mt);
    if (!c)
    {
        char (*store)[MAXP];
        const char **v = arc_paths(dir, &as, &store);
        NameCtx nc;
        memset(&nc, 0, sizeof nc);
        nc.sys = -1;
        UaJob job;
        memset(&job, 0, sizeof job);
        job.on_name = on_arc_name; job.ctx = &nc;
        int rc = ua_list(v, as.n, &job);
        int dsys = -1;
        char diag[220] = "";
        if (rc == UA_OK && nc.sys < 0 && nc.disc[0] && (disc_ext(nc.dext) || !nc.dext[0]))
        {
            /* a disc image inside: unpack just its first 64 KB in memory and read the header */
            UaJob pk;
            memset(&pk, 0, sizeof pk);
            pk.peek_name = nc.disc; pk.peek_cap = DISC_PEEK; pk.peek_buf = malloc(DISC_PEEK);
            if (pk.peek_buf)
            {
                int prc = ua_extract(v, as.n, "/peek", &pk);
                DiscSrc src = { NULL, NULL, NULL, v, as.n, nc.disc };
                if (pk.peek_len) { dsys = disc_sys_deep(pk.peek_buf, pk.peek_len, nc.disc_size, &src); }
                const uint8_t *b = pk.peek_buf;
                if (!pk.peek_len) { snprintf(diag, sizeof diag, "couldn't read %s (code %d%s%s)", nc.disc, prc, pk.msg[0] ? ": " : "", pk.msg); }
                else if (dsys < 0) { snprintf(diag, sizeof diag, "%s: unknown disc header %02x%02x%02x%02x %02x%02x%02x%02x @1c %02x%02x%02x%02x (%u bytes read)", nc.disc, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], pk.peek_len > 0x20 ? b[0x1c] : 0, pk.peek_len > 0x20 ? b[0x1d] : 0, pk.peek_len > 0x20 ? b[0x1e] : 0, pk.peek_len > 0x20 ? b[0x1f] : 0, (unsigned)pk.peek_len); }
                free(pk.peek_buf);
            }
        }
        else if (rc == UA_OK && nc.sys < 0) { snprintf(diag, sizeof diag, "files inside: %.190s", nc.joined[0] ? nc.joined : "(only text/images)"); }
        free(v); free(store);
        c = lc_new();
        c->kind = 'a';
        scpy(c->name, name, 256); c->size = tot; c->mtime = mt; c->rc = rc;
        int s = nc.sys;
        if (s < 0) { s = dsys; }
        if (s < 0) { s = kw_sys(as.base); }
        if (s < 0) { s = kw_sys(nc.joined); }
        c->sys = s; c->unpacked = nc.total; c->files = nc.files;
        scpy(c->diag, diag, sizeof c->diag);
        scpy(c->dext, nc.dext, sizeof c->dext);
        scpy(c->note, job.msg, sizeof c->note);
    }
    it->sys = c->sys; it->unpacked = c->unpacked;
    scpy(it->dext, c->dext, sizeof it->dext);
    if (c->rc == UA_OK && c->sys < 0 && !cfg->move_unknown)
    {
        it->kind = DK_SKIP; it->arc_ok = true;
        if (c->diag[0]) { snprintf(it->note, sizeof it->note, "No ROMs recognized inside, left in Downloads (%s)", c->diag); }
        else { snprintf(it->note, sizeof it->note, "No ROMs recognized inside, left in Downloads"); }
    }
    else if (c->rc == UA_OK)
    {
        it->kind = DK_UNPACK;
        it->storage = storage_for(cfg, sd_ok, c->sys >= 0 ? g_systems[c->sys].folder : UNSORTED);
        snprintf(it->note, sizeof it->note, "%d file%s inside", c->files, c->files == 1 ? "" : "s");
    }
    else if (c->rc == UA_MISSING) { it->kind = DK_PARTS; snprintf(it->note, sizeof it->note, "%s", c->note[0] ? c->note : "Waiting for the other parts"); }
    else { it->kind = DK_ARCHIVE; snprintf(it->note, sizeof it->note, "%s", c->note[0] ? c->note : "Can't unpack this archive"); }
    free(as.p);
}

/* systems whose emulators can't open a .zip (disc systems, Xbox 360, PS3, Wii U, Switch, 3DS) */
static bool needs_unzip(int sys)
{
    static const char *const k[] = { "gc", "wii", "wiiu", "ps2", "ps3", "psp", "psx", "saturn", "dreamcast", "segacd", "pcenginecd",
                                      "3do", "cdimono1", "xbox", "xbox360", "atarijaguarcd", "switch", "n3ds" };
    if (sys < 0) { return false; }
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) { if (!strcmp(g_systems[sys].key, k[i])) { return true; } }
    return false;
}

static void classify(const Settings *cfg, bool sd_ok, const char *dir, const char *name, const struct stat *st, DlItem *it, bool watch, double now)
{
    memset(it, 0, sizeof *it);
    scpy(it->name, name, sizeof it->name);
    it->size = st->st_size;
    it->sys = -1;
    {
        /* look past download suffixes (.crdownload, .part, ...) at the real file type */
        char real[256], rx[32];
        scpy(real, name, sizeof real);
        for (int k = 0; k < 2; k++)
        {
            ext_of(real, rx, sizeof rx);
            if (!in_list(rx, k_temp, (int)(sizeof(k_temp) / sizeof(k_temp[0])))) { break; }
            char *dot = strrchr(real, '.');
            if (dot) { *dot = 0; }
        }
        if (in_list(rx, k_never, (int)(sizeof(k_never) / sizeof(k_never[0]))) || (!strcmp(rx, "apk") && !cfg->sort_apks)) { it->kind = DK_IGNORE; return; }
    }
    if (temp_name(name) || recently_written(st) || (watch && !stable(name, st->st_size, now))) { it->kind = DK_WAIT; return; }
    int role = archive_role(name);
    if (role == AR_OTHER) { it->kind = DK_PART; return; }
    if (role == AR_FIRST) { classify_archive(cfg, sd_ok, dir, name, it, watch, now); return; }
    char x[32], p[MAXP], diag[220] = "";
    ext_of(name, x, sizeof x);
    it->sys = ext_sys(x);
    if (disc_row(x) >= 0) { scpy(it->dext, x, sizeof it->dext); }
    if (!strcmp(x, "zip")) { pjoin(p, sizeof p, dir, name); int zs = zip_sys(p, name, it->sys < 0 ? it->dext : NULL, &it->unpacked); if (it->sys < 0) { it->sys = zs; } }
    else if (it->sys < 0 && disc_ext(x)) { pjoin(p, sizeof p, dir, name); it->sys = disc_file_sys(p, st->st_size); if (it->sys < 0) { it->sys = kw_sys(name); } }
    else if (it->sys < 0 && !strcmp(x, "chd")) { it->sys = chd_sys_cached(dir, name, st, diag, sizeof diag); if (it->sys < 0) { it->sys = kw_sys(name); } }
    else if (it->sys < 0) { it->sys = kw_sys(name); }
    const char *folder = it->sys >= 0 ? g_systems[it->sys].folder : UNSORTED;
    it->storage = storage_for(cfg, sd_ok, folder);
    if (it->sys < 0)
    {
        it->kind = cfg->move_unknown ? DK_UNSORTED : DK_SKIP;
        if (!cfg->move_unknown && diag[0]) { snprintf(it->note, sizeof it->note, "Not recognized as a ROM, left in Downloads (%s)", diag); }
        else if (!cfg->move_unknown) { snprintf(it->note, sizeof it->note, "Not recognized as a ROM, left in Downloads"); }
    }
    /* zipped disc images, and systems whose emulators never read zips, are always unzipped */
    else if (!strcmp(x, "zip") && (it->dext[0] || needs_unzip(it->sys))) { it->kind = DK_EXTRACT; }
    else if (!strcmp(x, "zip") && cfg->extract_zips && strcmp(g_systems[it->sys].key, "arcade") && strcmp(g_systems[it->sys].key, "neogeo")) { it->kind = DK_EXTRACT; }
    else { it->kind = DK_ROM; }
}

static int cmp_dl(const void *a, const void *b) { return strcasecmp(((const DlItem *)a)->name, ((const DlItem *)b)->name); }

static void snapshot(Settings *cfg, bool *sd_ok)
{
    pthread_mutex_lock(&E.mu);
    *cfg = E.cfg; *sd_ok = E.sd_ok;
    pthread_mutex_unlock(&E.mu);
}

static bool is_held(const char *name, long long size);
static void held_prune(const DlItem *items, int n);

/* lists the downloads folder; publishes the list. Returns the items (caller frees). */
static DlItem *scan_downloads(int *count, bool watch, bool publish)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    DlItem *items = NULL;
    int n = 0, cap = 0;
    DIR *d = opendir(cfg.downloads);
    double now = now_s();
    long long fr[2] = { -2, -2 };
    if (d)
    {
        struct dirent *e;
        char p[MAXP];
        while ((e = readdir(d)))
        {
            if (e->d_name[0] == '.' && strncmp(e->d_name, ".pending-", 9)) { continue; }
            pjoin(p, sizeof p, cfg.downloads, e->d_name);
            struct stat st;
            if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) { continue; }
            if (n == cap) { cap = cap ? cap * 2 : 64; items = realloc(items, sizeof(DlItem) * (size_t)cap); }
            classify(&cfg, sd_ok, cfg.downloads, e->d_name, &st, &items[n], watch, now);
            DlItem *it = &items[n];
            it->held = is_held(it->name, st.st_size);   /* the file itself (the first part of a set) */
            if (it->kind == DK_ROM || it->kind == DK_EXTRACT || it->kind == DK_UNSORTED || it->kind == DK_UNPACK || it->kind == DK_ARCHIVE || (it->kind == DK_SKIP && it->arc_ok))
            {
                int nst;
                it->need = item_need(&cfg, sd_ok, it, -2, &nst);
                if (fr[nst] == -2) { fr[nst] = free_space(storage_base(&cfg, nst)); }
                it->nofit = it->need > 0 && fr[nst] >= 0 && it->need + SPACE_MARGIN > fr[nst];
            }
            if (!strncmp(e->d_name, ".pending-", 9)) { memmove(items[n].name, items[n].name + 9, strlen(items[n].name + 9) + 1); char *dash = strchr(items[n].name, '-'); if (dash) { memmove(items[n].name, dash + 1, strlen(dash + 1) + 1); } }
            if (items[n].kind != DK_PART && items[n].kind != DK_IGNORE) { n++; }
        }
        closedir(d);
    }
    if (n > 1) { qsort(items, (size_t)n, sizeof(DlItem), cmp_dl); }
    lc_save();
    if (d) { held_prune(items, n); }
    if (publish)
    {
        DlItem *copy = n ? malloc(sizeof(DlItem) * (size_t)n) : NULL;
        if (n) { memcpy(copy, items, sizeof(DlItem) * (size_t)n); }
        pthread_mutex_lock(&E.mu);
        free(E.dl);
        E.dl = copy; E.ndl = n; E.dl_valid = d != NULL;
        bump();
        pthread_mutex_unlock(&E.mu);
    }
    *count = n;
    return items;
}

/* places unpacked files like the PC version: ROM files go flat into their own system folder, zips
   by their contents, and everything else (disc images, folders) keeps its layout under the archive's
   system, or under _Unsorted/<archive name> when no system is known. */
typedef struct { const Settings *cfg; bool sd_ok; int key; const char *base_name; int placed, failed; char first_folder[64]; int first_st; } Place;

static void place_tree(Place *pl, const char *root, const char *rel)
{
    char dir[MAXP];
    if (rel[0]) { pjoin(dir, sizeof dir, root, rel); } else { scpy(dir, root, sizeof dir); }
    DIR *d = opendir(dir);
    if (!d) { return; }
    struct dirent *e;
    while ((e = readdir(d)))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
        char path[MAXP], r2[MAXP];
        pjoin(path, sizeof path, dir, e->d_name);
        if (rel[0]) { pjoin(r2, sizeof r2, rel, e->d_name); } else { scpy(r2, e->d_name, sizeof r2); }
        if (is_dir(path)) { place_tree(pl, root, r2); continue; }
        char x[32];
        ext_of(e->d_name, x, sizeof x);
        if (in_list(x, k_junk, (int)(sizeof(k_junk) / sizeof(k_junk[0]))) || doc_name(r2)) { continue; }
        int s = ext_sys(x);
        if (s < 0 && !strcmp(x, "zip")) { s = zip_sys(path, e->d_name, NULL, NULL); }
        char dst[MAXP], folder[MAXP];
        const char *f;
        int st;
        if (s >= 0)
        {
            f = g_systems[s].folder; st = storage_for(pl->cfg, pl->sd_ok, f);
            pjoin(folder, sizeof folder, storage_base(pl->cfg, st), f);
            pjoin(dst, sizeof dst, folder, e->d_name);
        }
        else if (pl->key >= 0)
        {
            f = g_systems[pl->key].folder; st = storage_for(pl->cfg, pl->sd_ok, f);
            pjoin(folder, sizeof folder, storage_base(pl->cfg, st), f);
            pjoin(dst, sizeof dst, folder, r2);
        }
        else
        {
            f = UNSORTED; st = storage_for(pl->cfg, pl->sd_ok, f);
            char sub[MAXP];
            pjoin(folder, sizeof folder, storage_base(pl->cfg, st), UNSORTED);
            pjoin(sub, sizeof sub, folder, pl->base_name);
            pjoin(dst, sizeof dst, sub, r2);
        }
        if (!pl->placed && !pl->failed) { scpy(pl->first_folder, f, sizeof pl->first_folder); pl->first_st = st; }
        if (move_merge(path, dst) == 0) { pl->placed++; } else { pl->failed++; }
    }
    closedir(d);
}


static void on_unpack_bytes(void *c, long long n) { (void)c; prog_add(n, 0); }

/* unpacks a .rar/.7z set (force_sys: -2 = as detected, -1 = _Unsorted, else that system) */
static int unpack_item(const Settings *cfg, bool sd_ok, DlItem *it, int force_sys)
{
    ArcSet as;
    arc_set(cfg->downloads, it->name, &as);
    int key = force_sys == -2 ? it->sys : force_sys;
    const char *folder = key >= 0 ? g_systems[key].folder : UNSORTED;
    int st = storage_for(cfg, sd_ok, folder);
    const char *base = storage_base(cfg, st);
    char (*store)[MAXP];
    const char **v = arc_paths(cfg->downloads, &as, &store);
    long long need = it->unpacked + SPACE_MARGIN, have = free_space(base);
    if (have >= 0 && have < need)
    {
        char a[32], b[32];
        fmt_size(a, sizeof a, (double)it->unpacked); fmt_size(b, sizeof b, (double)have);
        char msg[160];
        snprintf(msg, sizeof msg, "not enough space on %s (needs %s, %s free)", st == ST_SD ? "the SD card" : "internal storage", a, b);
        say(true, "Could not unpack %s: %s", it->name, msg);
        add_failure(it->name, it->size, msg);
        free(v); free(store); free(as.p);
        return -1;
    }
    char sroot[MAXP], staging[MAXP], sub[64];
    pjoin(sroot, sizeof sroot, base, "_staging");
    snprintf(sub, sizeof sub, "u%ld", (long)time(NULL));
    pjoin(staging, sizeof staging, sroot, sub);
    remove_tree(staging);
    if (mkdirs(staging) != 0) { say(true, "Could not create %s", staging); free(v); free(store); free(as.p); return -1; }
    prog_detail(it->name);
    UaJob job;
    memset(&job, 0, sizeof job);
    job.on_bytes = on_unpack_bytes; job.stop = &E.stop;
    int rc = ua_extract(v, as.n, staging, &job);
    free(v); free(store);
    if (rc != UA_OK)
    {
        remove_tree(staging); rmdir(sroot);
        free(as.p);
        if (rc == UA_STOP) { return -2; }
        say(true, "Could not unpack %s: %s", it->name, job.msg);
        add_failure(it->name, it->size, job.msg);
        return -1;
    }
    Place pl;
    memset(&pl, 0, sizeof pl);
    pl.cfg = cfg; pl.sd_ok = sd_ok; pl.key = key; pl.base_name = as.base; pl.first_st = st;
    scpy(pl.first_folder, folder, sizeof pl.first_folder);
    g_quiet = true;
    g_jmode = JM_UNPACK;
    place_tree(&pl, staging, "");
    g_jmode = JM_OFF;
    g_quiet = false;
    remove_tree(staging); rmdir(sroot);
    if (pl.placed == 0 && pl.failed == 0)
    {
        /* only readmes, pictures or text inside: nothing to file, so the archive stays where it is */
        say(true, "%s has no game files inside; it was left in Downloads", it->name);
        add_failure(it->name, it->size, "no game files inside (only text, pictures or similar)");
        free(as.p);
        return -1;
    }
    if (pl.failed)
    {
        say(true, "Unpacked %s, but %d file%s could not be placed; the archive was kept", it->name, pl.failed, pl.failed == 1 ? "" : "s");
        free(as.p);
        return -1;
    }
    /* the archive: deleted, or kept in _Processed Archives on internal storage */
    char keep[MAXP];
    pjoin(keep, sizeof keep, cfg->int_roms, "_Processed Archives");
    for (int i = 0; i < as.n; i++)
    {
        char src[MAXP], dst[MAXP], t[MAXP];
        pjoin(src, sizeof src, cfg->downloads, as.p[i].name);
        if (cfg->delete_archives) { if (unlink(src) == 0) { jrec_deleted(src); } continue; }
        mkdirs(keep);
        pjoin(dst, sizeof dst, keep, as.p[i].name);
        unique_path(t, sizeof t, dst);
        g_quiet = true;
        g_jmode = JM_KEEP;
        move_merge(src, t);
        g_jmode = JM_OFF;
        g_quiet = false;
    }
    say(true, "%s  (unpacked, %d file%s)  ->  %s / %s", it->name, pl.placed, pl.placed == 1 ? "" : "s", pl.first_st == ST_SD ? "SD card" : "Internal", pl.first_folder);
    prog_add(0, 1);
    free(as.p);
    return 0;
}

/* moves every part of an archive set as it is (when it can't be unpacked and a system was chosen) */
static int move_archive_set(const Settings *cfg, bool sd_ok, DlItem *it, int sys)
{
    ArcSet as;
    arc_set(cfg->downloads, it->name, &as);
    const char *folder = sys >= 0 ? g_systems[sys].folder : UNSORTED;
    int st = storage_for(cfg, sd_ok, folder);
    char dir[MAXP];
    pjoin(dir, sizeof dir, storage_base(cfg, st), folder);
    int rc = 0;
    for (int i = 0; i < as.n && rc == 0; i++)
    {
        char src[MAXP], dst[MAXP], t[MAXP];
        pjoin(src, sizeof src, cfg->downloads, as.p[i].name);
        pjoin(dst, sizeof dst, dir, as.p[i].name);
        unique_path(t, sizeof t, dst);
        g_jmode = JM_MOVE;
        rc = move_merge(src, t);
        g_jmode = JM_OFF;
    }
    if (rc == 0) { say(true, "%s  (kept packed)  ->  %s / %s", it->name, st == ST_SD ? "SD card" : "Internal", folder); }
    free(as.p);
    return rc;
}

/* sorts one classified item. force_sys: -2 = as classified, -1 = _Unsorted, else that system. */
static int sort_item(const Settings *cfg, bool sd_ok, DlItem *it, int force_sys)
{
    char src[MAXP], dir[MAXP], dst[MAXP];
    {
        /* free-space check: nothing is started that can't finish */
        int nst;
        long long need = item_need(cfg, sd_ok, it, force_sys, &nst);
        long long have = need > 0 ? free_space(storage_base(cfg, nst)) : -1;
        if (need > 0 && have >= 0 && need + SPACE_MARGIN > have)
        {
            char a[32], b[32];
            fmt_size(a, sizeof a, (double)need); fmt_size(b, sizeof b, (double)(have > SPACE_MARGIN ? have - SPACE_MARGIN : 0));
            say(true, "Skipped %s: not enough space on %s (needs %s, %s free)", it->name, nst == ST_SD ? "the SD card" : "internal storage", a, b);
            return -1;
        }
    }
    if (it->kind == DK_UNPACK || it->kind == DK_ARCHIVE || (it->kind == DK_SKIP && it->arc_ok))
    {
        if (it->kind == DK_UNPACK || it->kind == DK_SKIP) { return unpack_item(cfg, sd_ok, it, force_sys); }
        return move_archive_set(cfg, sd_ok, it, force_sys == -2 ? it->sys : force_sys);
    }
    pjoin(src, sizeof src, cfg->downloads, it->name);
    int sys = force_sys == -2 ? it->sys : force_sys;
    const char *folder = sys >= 0 ? g_systems[sys].folder : UNSORTED;
    int st = storage_for(cfg, sd_ok, folder);
    pjoin(dir, sizeof dir, storage_base(cfg, st), folder);
    if (mkdirs(dir) != 0) { say(true, "Could not create %s", dir); return -1; }
    char x[32];
    ext_of(it->name, x, sizeof x);
    bool extract = force_sys == -2 ? it->kind == DK_EXTRACT
                   : (sys >= 0 && !strcmp(x, "zip") && cfg->extract_zips && strcmp(g_systems[sys].key, "arcade") && strcmp(g_systems[sys].key, "neogeo"));
    const char *where = st == ST_SD ? "SD card" : "Internal";
    if (extract)
    {
        Zip z;
        if (zip_open(&z, src))
        {
            char staging[MAXP], sroot[MAXP], sub[64];
            pjoin(sroot, sizeof sroot, storage_base(cfg, st), "_staging");
            snprintf(sub, sizeof sub, "x%ld", (long)time(NULL));
            pjoin(staging, sizeof staging, sroot, sub);
            remove_tree(staging);
            mkdirs(staging);
            prog_detail(it->name);
            int rc = zip_extract(&z, staging);
            zip_close(&z);
            if (rc == 0)
            {
                DIR *d = opendir(staging);
                struct dirent *e;
                char a[MAXP], b[MAXP];
                int placed = 0;
                while (d && (e = readdir(d)))
                {
                    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
                    pjoin(a, sizeof a, staging, e->d_name);
                    pjoin(b, sizeof b, dir, e->d_name);
                    char t[MAXP];
                    if (exists(b)) { unique_path(t, sizeof t, b); } else { scpy(t, b, sizeof t); }
                    if (rename(a, t) != 0) { rc = -1; }
                    else
                    {
                        long long tb = 0; int tf = 0;
                        tree_size(t, &tb, &tf);
                        g_jmode = JM_UNPACK; jrec_done(a, t, is_dir(t) ? tb : fsize(t)); g_jmode = JM_OFF;
                        placed++;
                    }
                }
                if (d) { closedir(d); }
                /* only readmes, pictures or text inside: nothing was unpacked, so the zip must not be deleted */
                if (rc == 0 && placed == 0) { rc = -3; }
            }
            remove_tree(staging);
            char parent[MAXP];
            pjoin(parent, sizeof parent, storage_base(cfg, st), "_staging");
            rmdir(parent);
            if (rc == 0)
            {
                if (unlink(src) == 0) { jrec_deleted(src); }
                say(true, "%s  (extracted)  ->  %s / %s", it->name, where, folder);
                prog_add(0, 1);
                return 0;
            }
            if (rc == -2) { return -2; }
            if (rc == -3) { say(true, "%s has no game files inside; moving the zip as it is", it->name); }
            else { say(true, "Could not extract %s; moving the zip instead", it->name); }
        }
        else { say(true, "Could not read %s as a zip; moving it as it is", it->name); }
    }
    pjoin(dst, sizeof dst, dir, it->name);
    char target[MAXP];
    unique_path(target, sizeof target, dst);
    g_jmode = JM_MOVE;
    int rc = move_merge(src, target);
    g_jmode = JM_OFF;
    if (rc == 0) { say(true, "%s  ->  %s / %s", it->name, where, folder); }
    else if (rc == -1) { say(true, "Failed on %s: %s", it->name, strerror(errno)); }
    return rc;
}

static int sort_pass(bool watch, const char *only, int force_sys)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    int n = 0;
    DlItem *items = scan_downloads(&n, watch, !watch);
    long long total = 0;
    int todo = 0;
    (void)total;
    for (int i = 0; i < n; i++)
    {
        if (only && strcmp(items[i].name, only)) { continue; }
        DlItem *q = &items[i];
        bool go = q->kind == DK_ROM || q->kind == DK_EXTRACT || q->kind == DK_UNSORTED || q->kind == DK_UNPACK ||
                  (only && force_sys != -2 && q->kind != DK_WAIT && q->kind != DK_PARTS);
        if (go && watch && (q->nofit || q->held)) { go = false; }
        if (go) { total += (q->kind == DK_UNPACK || (q->kind == DK_SKIP && q->arc_ok)) ? q->unpacked : q->size; todo++; }
    }
    if (!todo)
    {
        free(items);
        if (!watch) { say(false, only ? "%s is not ready to sort yet." : "Nothing to sort.", only); }
        return 0;
    }
    prog_begin(only ? "Sorting" : (watch ? "Auto-sorting new downloads" : "Sorting downloads"), total, todo, false);
    {
        char lb[64];
        if (only) { snprintf(lb, sizeof lb, "Sorted %.50s", only); } else { snprintf(lb, sizeof lb, "%s", watch ? "Auto-sort" : "Sort now"); }
        journal_begin(lb);
    }
    g_quiet = false;
    int moved = 0;
    for (int i = 0; i < n && !E.stop; i++)
    {
        DlItem *it = &items[i];
        if (only && strcmp(it->name, only)) { continue; }
        bool go = it->kind == DK_ROM || it->kind == DK_EXTRACT || it->kind == DK_UNSORTED || it->kind == DK_UNPACK ||
                  (only && force_sys != -2 && it->kind != DK_WAIT && it->kind != DK_PARTS);
        if (!go) { continue; }
        if (watch && (it->nofit || it->held)) { continue; }   /* shown in the list; auto-sort leaves them */
        journal_item(it->name);
        if (sort_item(&cfg, sd_ok, it, only ? force_sys : -2) == 0) { moved++; }
    }
    journal_end(moved);
    free(items);
    pthread_mutex_lock(&E.mu);
    E.sorted_count += moved;
    E.lib_valid = false;
    pthread_mutex_unlock(&E.mu);
    if (E.stop) { say(false, "Stopped. Anything already moved stays where it is."); }
    else if (!watch || moved) { say(false, "Sorted %d file%s.", moved, moved == 1 ? "" : "s"); }
    prog_end();
    return moved;
}

/* ------------------------------------------------------------------ library */
static int find_lib(LibSys *l, int n, const char *folder) { for (int i = 0; i < n; i++) { if (!strcasecmp(l[i].folder, folder)) { return i; } } return -1; }

static int cmp_lib(const void *a, const void *b)
{
    const LibSys *x = a, *y = b;
    bool ux = x->folder[0] == '_', uy = y->folder[0] == '_';
    if (ux != uy) { return ux ? 1 : -1; }
    if (x->sys >= 0 && y->sys >= 0) { return x->sys - y->sys; }
    if ((x->sys >= 0) != (y->sys >= 0)) { return x->sys >= 0 ? -1 : 1; }
    return strcasecmp(x->folder, y->folder);
}

static void scan_library(void)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    prog_begin("Reading your ROM library", 0, 0, true);
    LibSys *l = NULL;
    int n = 0;
    for (int st = 0; st < 2 && !E.stop; st++)
    {
        const char *base = storage_base(&cfg, st);
        if (!base[0] || (st == ST_SD && !sd_ok)) { continue; }
        DIR *d = opendir(base);
        if (!d) { continue; }
        struct dirent *e;
        char p[MAXP];
        while ((e = readdir(d)) && !E.stop)
        {
            if (e->d_name[0] == '.' || !strcmp(e->d_name, "_staging")) { continue; }
            pjoin(p, sizeof p, base, e->d_name);
            if (!is_dir(p)) { continue; }
            int k = find_lib(l, n, e->d_name);
            if (k < 0)
            {
                l = realloc(l, sizeof(LibSys) * (size_t)(n + 1));
                memset(&l[n], 0, sizeof(LibSys));
                scpy(l[n].folder, e->d_name, sizeof l[n].folder);
                l[n].sys = sys_by_folder(e->d_name);
                k = n++;
            }
            prog_detail(e->d_name);
            l[k].present[st] = true;
            tree_size(p, &l[k].bytes[st], &l[k].files[st]);
            DIR *gd = opendir(p);
            if (gd)
            {
                struct dirent *ge;
                char gp[MAXP];
                while ((ge = readdir(gd)))
                {
                    if (ge->d_name[0] == '.') { continue; }
                    pjoin(gp, sizeof gp, p, ge->d_name);
                    struct stat gs;
                    if (lstat(gp, &gs) != 0) { continue; }   /* lstat: a link is neither a file nor a folder here */
                    if (S_ISREG(gs.st_mode) || (S_ISDIR(gs.st_mode) && folder_kind(ge->d_name) == FK_GAME)) { l[k].games[st]++; }
                }
                closedir(gd);
            }
        }
        closedir(d);
    }
    if (n > 1) { qsort(l, (size_t)n, sizeof(LibSys), cmp_lib); }
    pthread_mutex_lock(&E.mu);
    free(E.lib);
    E.lib = l; E.nlib = n; E.lib_valid = true;
    bump();
    pthread_mutex_unlock(&E.mu);
    prog_end();
}

static int cmp_dir(const void *a, const void *b)
{
    const DirEntry *x = a, *y = b;
    if (x->dir != y->dir) { return x->dir ? -1 : 1; }
    int c = strcasecmp(x->name, y->name);
    return c ? c : x->storage - y->storage;
}

static void list_folder(const char *folder)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    prog_begin("Reading folder", 0, 0, true);
    DirEntry *l = NULL;
    int n = 0;
    for (int st = 0; st < 2; st++)
    {
        const char *base = storage_base(&cfg, st);
        if (!base[0] || (st == ST_SD && !sd_ok)) { continue; }
        char dir[MAXP], p[MAXP];
        pjoin(dir, sizeof dir, base, folder);
        DIR *d = opendir(dir);
        if (!d) { continue; }
        struct dirent *e;
        while ((e = readdir(d)))
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
            pjoin(p, sizeof p, dir, e->d_name);
            struct stat s;
            if (stat(p, &s) != 0) { continue; }
            l = realloc(l, sizeof(DirEntry) * (size_t)(n + 1));
            DirEntry *de = &l[n++];
            memset(de, 0, sizeof *de);
            scpy(de->name, e->d_name, sizeof de->name);
            de->storage = st;
            de->dir = S_ISDIR(s.st_mode);
            if (de->dir) { tree_size(p, &de->bytes, &de->files); } else { de->bytes = s.st_size; de->files = 1; }
        }
        closedir(d);
    }
    if (n > 1) { qsort(l, (size_t)n, sizeof(DirEntry), cmp_dir); }
    pthread_mutex_lock(&E.mu);
    free(E.dir);
    E.dir = l; E.ndir = n; E.dir_valid = true;
    scpy(E.dir_folder, folder, sizeof E.dir_folder);
    bump();
    pthread_mutex_unlock(&E.mu);
    prog_end();
}

static void move_entry(const char *folder, int st, const char *name, const char *to_folder, int to_st)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    char src[MAXP], dst[MAXP], d[MAXP];
    pjoin(d, sizeof d, storage_base(&cfg, st), folder);
    pjoin(src, sizeof src, d, name);
    pjoin(d, sizeof d, storage_base(&cfg, to_st), to_folder);
    pjoin(dst, sizeof dst, d, name);
    if ((st == to_st && !strcasecmp(folder, to_folder)) || same_file(src, dst))
    {
        say(true, "%s is already in %s / %s", name, to_st == ST_SD ? "SD card" : "Internal", to_folder);
        return;
    }
    long long b = 0; int f = 0;
    tree_size(src, &b, &f);
    prog_begin("Moving", b, f, false);
    int rc = move_merge(src, dst);
    if (rc == 0) { say(true, "%s  ->  %s / %s", name, to_st == ST_SD ? "SD card" : "Internal", to_folder); }
    else if (rc == -2) { say(false, "Stopped. Anything already moved stays where it is."); }
    else { say(true, "Could not move %s", name); }
    pthread_mutex_lock(&E.mu); E.lib_valid = false; pthread_mutex_unlock(&E.mu);
    prog_end();
    list_folder(folder);
}

static void fix_folder(const char *folder)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    int want = storage_for(&cfg, sd_ok, folder);
    int from = 1 - want;
    char src[MAXP], dst[MAXP];
    pjoin(src, sizeof src, storage_base(&cfg, from), folder);
    pjoin(dst, sizeof dst, storage_base(&cfg, want), folder);
    if (!storage_base(&cfg, from)[0] || !is_dir(src)) { return; }
    long long b = 0; int f = 0;
    tree_size(src, &b, &f);
    char label[160];
    snprintf(label, sizeof label, "Moving %s to %s", folder, want == ST_SD ? "the SD card" : "internal storage");
    prog_begin(label, b, f, false);
    int rc = move_merge(src, dst);
    if (rc == 0) { say(true, "%s: moved %d file%s to %s", folder, f, f == 1 ? "" : "s", want == ST_SD ? "the SD card" : "internal storage"); }
    else if (rc == -2) { say(false, "Stopped. Anything already moved stays where it is."); }
    else { say(true, "%s: some files could not be moved", folder); }
    prog_end();
    probe_storage();
    scan_library();
}

static void szc_forget(const char *p);
static int g_qh, g_qn;   /* the job queue (worker section) */

/* ------------------------------------------------------------------ deleting (Library and Storage page)
   Every deletion is logged to Activity (and sort-log.txt) with its size and where it was, and kept in
   data_dir/deleted.txt so the Activity page can list what was deleted, across restarts. */
static void dels_path(char *p, size_t n) { pjoin(p, n, E.data_dir, "deleted.txt"); }

static void dels_push_locked(const DelRec *r)
{
    if (!E.dels) { E.dels = calloc(DEL_MAX, sizeof(DelRec)); if (!E.dels) { return; } }
    if (E.ndels == DEL_MAX) { memmove(E.dels, E.dels + 1, sizeof(DelRec) * (DEL_MAX - 1)); E.ndels--; }
    E.dels[E.ndels++] = *r;
}

static void dels_load(void)
{
    char p[MAXP];
    dels_path(p, sizeof p);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return; }
    long long size = fsize(p);
    if (size <= 0 || size > (8 << 20)) { close(fd); return; }
    char *buf = malloc((size_t)size + 1);
    ssize_t got = buf ? read(fd, buf, (size_t)size) : -1;
    close(fd);
    if (got < 0) { free(buf); return; }
    buf[got] = 0;
    int lines = 0;
    pthread_mutex_lock(&E.mu);
    for (char *line = buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        char *f[5];
        if (tabs(line, f, 5) == 5)
        {
            DelRec r;
            memset(&r, 0, sizeof r);
            r.when = strtol(f[0], NULL, 10); r.bytes = strtoll(f[1], NULL, 10); r.files = (int)strtol(f[2], NULL, 10);
            r.ok = f[3][0] == '1';
            scpy(r.path, f[4], sizeof r.path);
            dels_push_locked(&r);
            lines++;
        }
        line = nl ? nl + 1 : NULL;
    }
    pthread_mutex_unlock(&E.mu);
    free(buf);
    /* keep the file short: only what the list can show */
    if (lines > DEL_MAX * 2)
    {
        char tmp[MAXP + 8];
        snprintf(tmp, sizeof tmp, "%s.tmp", p);
        int o = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool ok = o >= 0;
        pthread_mutex_lock(&E.mu);
        for (int i = 0; ok && i < E.ndels; i++)
        {
            char l[MAXP + 100];
            int k = snprintf(l, sizeof l, "%ld\t%lld\t%d\t%d\t%s\n", E.dels[i].when, E.dels[i].bytes, E.dels[i].files, E.dels[i].ok ? 1 : 0, E.dels[i].path);
            ok = write(o, l, (size_t)k) == k;
        }
        pthread_mutex_unlock(&E.mu);
        if (o >= 0) { close(o); }
        if (ok) { rename(tmp, p); } else { unlink(tmp); }
    }
}

static void dels_add(const char *path, long long bytes, int files, bool ok)
{
    DelRec r;
    memset(&r, 0, sizeof r);
    r.when = (long)time(NULL); r.bytes = bytes; r.files = files; r.ok = ok;
    scpy(r.path, path, sizeof r.path);
    pthread_mutex_lock(&E.mu);
    dels_push_locked(&r);
    bump();
    pthread_mutex_unlock(&E.mu);
    if (!jok(path)) { return; }
    char p[MAXP], l[MAXP + 100];
    dels_path(p, sizeof p);
    int k = snprintf(l, sizeof l, "%ld\t%lld\t%d\t%d\t%s\n", r.when, bytes, files, ok ? 1 : 0, path);
    int fd = open(p, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd >= 0) { if (write(fd, l, (size_t)k) < 0) { } close(fd); }
}

const char *storage_root(int st)
{
    if (st == ST_INT) { return STORAGE_ROOT "/emulated/0"; }
    return E.sd_root;
}

/* the root (internal or SD card) that path is in or is; NULL when it's in neither */
static const char *root_of(const char *path, const char *sd_root)
{
    const char *in = STORAGE_ROOT "/emulated/0";
    size_t k = strlen(in);
    if (!strncmp(path, in, k) && (path[k] == 0 || path[k] == '/')) { return in; }
    k = strlen(sd_root);
    if (k && !strncmp(path, sd_root, k) && (path[k] == 0 || path[k] == '/')) { return sd_root; }
    return NULL;
}

/* no "." or ".." parts, no empty parts, no trailing slash */
static bool clean_path(const char *p)
{
    if (p[0] != '/' || strchr(p, '\n') || strchr(p, '\t')) { return false; }
    for (const char *s = p; *s;)
    {
        if (*s != '/') { return false; }
        const char *e = strchr(s + 1, '/');
        size_t n = e ? (size_t)(e - s - 1) : strlen(s + 1);
        if (n == 0 || (n == 1 && s[1] == '.') || (n == 2 && s[1] == '.' && s[2] == '.')) { return false; }
        s += n + 1;
    }
    return true;
}

/* path is the folder f, or a folder that holds it */
static bool holds(const char *path, const char *f)
{
    size_t k = strlen(path);
    return f[0] && !strncasecmp(path, f, k) && (f[k] == 0 || f[k] == '/');
}

/* every folder from the storage's top down to the one that holds path is a real folder, not a link
   (a link could lead anywhere, even outside the storage) */
static bool no_links_above(const char *path, const char *root)
{
    char b[MAXP];
    scpy(b, path, sizeof b);
    size_t k = strlen(root);
    for (char *p = b + k; (p = strchr(p + 1, '/'));)
    {
        *p = 0;
        struct stat st;
        bool ok = lstat(b, &st) == 0 && S_ISDIR(st.st_mode);
        *p = '/';
        if (!ok) { return false; }
    }
    return true;
}

bool deletable_path(const char *path, char *why, size_t n)
{
    const char *root = clean_path(path) ? root_of(path, E.sd_root) : NULL;
    if (root && !no_links_above(path, root)) { root = NULL; }
    if (!root) { scpy(why, "It isn't on internal storage or the SD card.", n); return false; }
    const char *rel = path + strlen(root);
    if (!rel[0]) { scpy(why, "The top folder of a storage can't be deleted.", n); return false; }
    rel++;
    if (!strncasecmp(rel, "Android", 7) && (rel[7] == 0 || rel[7] == '/')) { scpy(why, "Android keeps apps' data in this folder.", n); return false; }
    if (holds(path, E.cfg.downloads) || holds(path, E.cfg.int_roms) || holds(path, E.cfg.sd_roms))
    {
        scpy(why, "ROM Tools uses this folder (see Settings). You can delete what's inside it.", n);
        return false;
    }
    struct stat st;
    if (lstat(path, &st) != 0) { scpy(why, "It isn't there any more.", n); return false; }
    if (why && n) { why[0] = 0; }
    return true;
}

void pretty_path(char *out, size_t n, const char *path)
{
    const char *root = root_of(path, E.sd_root);
    if (!root) { scpy(out, path, n); return; }
    const char *rel = path + strlen(root);
    char b[MAXP];
    int k = snprintf(b, sizeof b, "%s", root == E.sd_root ? "SD card" : "Internal storage");
    for (; *rel && k < (int)sizeof b - 4; rel++) { if (*rel == '/') { k += snprintf(b + k, sizeof b - (size_t)k, " / "); } else { b[k++] = *rel; b[k] = 0; } }
    scpy(out, b, n);
}

/* what a folder inside a console's folder is: FK_GAME (a game kept in its own folder, which gets
   box art), FK_EXTRAS (Updates, DLC, mods, media and the like) or FK_TITLE_ID (a 16-digit Switch
   title ID: mods, cheats or save data, not a game you can open) */
int folder_kind(const char *name)
{
    static const char *const extras[] = {
        "update", "updates", "dlc", "dlcs", "updates and dlc", "updates & dlc", "update and dlc",
        "mods", "mod", "cheats", "saves", "save", "savedata", "save data", "patches", "patch",
        "media", "images", "manuals", "videos", "downloaded_media", "covers", "artwork", "screenshots",
        "music", "extras", "bios", "firmware", "keys", "backup", "backups", "temp", "tmp", "atmosphere", 0 };
    if (!name || !name[0] || name[0] == '.' || name[0] == '_') { return FK_EXTRAS; }
    for (int i = 0; extras[i]; i++) { if (!strcasecmp(name, extras[i])) { return FK_EXTRAS; } }
    int k = 0;
    for (; name[k]; k++)
    {
        char ch = name[k];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))) { break; }
    }
    if (k == 16 && !name[k] && name[0] == '0' && name[1] == '1') { return FK_TITLE_ID; }
    return FK_GAME;
}

void game_name(char *out, size_t n, const char *file)
{
    scpy(out, file, n);
    char *dot = strrchr(out, '.');
    if (dot && dot != out && strlen(dot) <= 6) { *dot = 0; }
}

/* deletes path (a file or a whole folder) with progress and Stop, logs it, and records it */
static int do_delete(const char *p)
{
    const char *name = strrchr(p, '/');
    name = name ? name + 1 : p;
    char where[MAXP], parent[MAXP];
    scpy(parent, p, sizeof parent);
    char *sl = strrchr(parent, '/');
    if (sl && sl != parent) { *sl = 0; }
    pretty_path(where, sizeof where, parent);
    struct stat st0;
    bool dir = lstat(p, &st0) == 0 && S_ISDIR(st0.st_mode);
    prog_begin("Deleting", 0, 0, true);
    prog_detail("Counting files…");
    long long bytes = 0; int files = 0;
    tree_size(p, &bytes, &files);
    int total = files < 1 ? 1 : files;
    pthread_mutex_lock(&E.mu);
    E.prog.indeterminate = false; E.prog.files_total = total; E.prog.files_done = 0; E.prog.t0 = now_s();
    scpy(E.prog.detail, name, sizeof E.prog.detail);
    bump();
    pthread_mutex_unlock(&E.mu);
    int done = 0;
    g_del_tick = 0;
    int r = remove_tree_counted(p, &done);
    long long left = 0; int left_f = 0;
    if (r) { tree_size(p, &left, &left_f); }
    long long freed = bytes - left;
    char sz[32];
    fmt_size(sz, sizeof sz, (double)freed);
    if (r == 0)
    {
        if (dir) { say(true, "Deleted folder %s (%s, %d file%s) from %s", name, sz, files, files == 1 ? "" : "s", where); }
        else { say(true, "Deleted %s (%s) from %s", name, sz, where); }
    }
    else if (r == -2) { say(true, "Stopped deleting %s in %s: %d of %d files deleted (%s)", name, where, files - left_f, files, sz); }
    else { say(true, "Could not delete everything in %s in %s: %d of %d files deleted (%s)", name, where, files - left_f, files, sz); }
    if (files - left_f > 0 || r == 0) { dels_add(p, freed, files - left_f, r == 0); }
    pthread_mutex_lock(&E.mu); E.lib_valid = false; pthread_mutex_unlock(&E.mu);
    prog_end();
    return r;
}

static void delete_entry(const char *folder, int st, const char *name)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    char p[MAXP], d[MAXP];
    pjoin(d, sizeof d, storage_base(&cfg, st), folder);
    pjoin(p, sizeof p, d, name);
    /* the same rules as everywhere else: never a ROM or Download folder, a link, or outside storage */
    char why[200];
    pthread_mutex_lock(&E.mu);
    bool ok = deletable_path(p, why, sizeof why);
    pthread_mutex_unlock(&E.mu);
    if (!ok) { say(true, "Didn't delete %s: %s", name, why); return; }
    do_delete(p);
    szc_forget(p);
    probe_storage();
    pthread_mutex_lock(&E.mu); E.lib_valid = false; pthread_mutex_unlock(&E.mu);
    list_folder(folder);
}

/* ------------------------------------------------------------------ Storage page */
/* folder sizes measured this session, so going back up a level is instant. Forgotten when a sort,
   move or undo changes files, for the folders around anything deleted, and on Refresh. */
typedef struct { char *path; long long bytes; int files; } SizeMemo;
#define SZC_N 4096
static SizeMemo g_szc[SZC_N];
static int g_szc_next;
static void szc_clear(void) { for (int i = 0; i < SZC_N; i++) { free(g_szc[i].path); g_szc[i].path = NULL; } }
static SizeMemo *szc_get(const char *p) { for (int i = 0; i < SZC_N; i++) { if (g_szc[i].path && !strcmp(g_szc[i].path, p)) { return &g_szc[i]; } } return NULL; }
static void szc_put(const char *p, long long b, int f)
{
    SizeMemo *m = szc_get(p);
    if (!m) { m = &g_szc[g_szc_next]; g_szc_next = (g_szc_next + 1) % SZC_N; free(m->path); m->path = strdup(p); }
    m->bytes = b; m->files = f;
}
/* forgets p, every folder that holds it and everything inside it */
static void szc_forget(const char *p)
{
    for (int i = 0; i < SZC_N; i++)
    {
        char *q = g_szc[i].path;
        if (!q) { continue; }
        size_t a = strlen(q), b = strlen(p);
        bool above = a <= b && !strncmp(p, q, a) && (p[a] == '/' || p[a] == 0);
        bool below = b < a && !strncmp(q, p, b) && q[b] == '/';
        if (above || below) { free(q); g_szc[i].path = NULL; }
    }
}

/* tree_size that gives up when the user moves on (another job queued, or Stop) */
static bool br_moved_on(void)
{
    pthread_mutex_lock(&E.mu);
    bool r = E.stop || g_qn > 0;
    pthread_mutex_unlock(&E.mu);
    return r;
}
static bool tree_size_q(const char *p, long long *bytes, int *files, int *tick)
{
    struct stat st;
    if (lstat(p, &st) != 0) { return true; }
    if (!S_ISDIR(st.st_mode)) { *bytes += st.st_size; (*files)++; return true; }
    if (++*tick % 256 == 0 && br_moved_on()) { return false; }
    DIR *d = opendir(p);
    if (!d) { return true; }
    struct dirent *e;
    char c[MAXP];
    bool ok = true;
    while (ok && (e = readdir(d)))
    {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
        pjoin(c, sizeof c, p, e->d_name);
        ok = tree_size_q(c, bytes, files, tick);
    }
    closedir(d);
    return ok;
}

static int cmp_br(const void *a, const void *b)
{
    const BrEntry *x = a, *y = b;
    if (x->dir != y->dir) { return x->dir ? -1 : 1; }
    return strcasecmp(x->name, y->name);
}

static void browse(const char *path)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    pthread_mutex_lock(&E.mu);
    char sdr[MAXP];
    scpy(sdr, E.sd_root, sizeof sdr);
    pthread_mutex_unlock(&E.mu);
    BrEntry *l = NULL;
    int n = 0, cap = 0;
    /* only folders on internal storage or the SD card are listed */
    const char *in_root = clean_path(path) ? root_of(path, sdr) : NULL;
    struct stat self;
    /* the folder itself and every folder above it must be real folders, not links */
    DIR *d = in_root && no_links_above(path, in_root) && lstat(path, &self) == 0 && S_ISDIR(self.st_mode) ? opendir(path) : NULL;
    /* a system folder of Roms: its files are games */
    char parent[MAXP];
    scpy(parent, path, sizeof parent);
    char *sl = strrchr(parent, '/');
    const char *base = sl ? sl + 1 : path;
    if (sl) { *sl = 0; }
    bool games = sys_by_folder(base) >= 0 && (!strcasecmp(parent, cfg.int_roms) || (cfg.sd_roms[0] && !strcasecmp(parent, cfg.sd_roms)));
    bool roms = !strcasecmp(path, cfg.int_roms) || (cfg.sd_roms[0] && !strcasecmp(path, cfg.sd_roms));
    if (d)
    {
        struct dirent *e;
        char p[MAXP];
        while ((e = readdir(d)))
        {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) { continue; }
            pjoin(p, sizeof p, path, e->d_name);
            struct stat s;
            if (lstat(p, &s) != 0 || !(S_ISDIR(s.st_mode) || S_ISREG(s.st_mode))) { continue; }   /* links are left out */
            if (n == cap) { cap = cap ? cap * 2 : 64; BrEntry *nl = realloc(l, sizeof(BrEntry) * (size_t)cap); if (!nl) { break; } l = nl; }
            BrEntry *be = &l[n++];
            memset(be, 0, sizeof *be);
            scpy(be->name, e->d_name, sizeof be->name);
            be->dir = S_ISDIR(s.st_mode);
            be->sys = roms && be->dir ? sys_by_folder(e->d_name) : -1;
            if (!be->dir) { be->bytes = s.st_size; be->files = 1; be->sized = true; }
            else { SizeMemo *m = szc_get(p); if (m) { be->bytes = m->bytes; be->files = m->files; be->sized = true; } }
        }
        closedir(d);
    }
    if (n > 1) { qsort(l, (size_t)n, sizeof(BrEntry), cmp_br); }
    bool pending = false;
    for (int i = 0; i < n; i++) { if (!l[i].sized) { pending = true; } }
    pthread_mutex_lock(&E.mu);
    free(E.br);
    E.br = l; E.nbr = n; E.br_valid = true; E.br_sizing = pending; E.br_games = games;
    scpy(E.br_path, path, sizeof E.br_path);
    bump();
    pthread_mutex_unlock(&E.mu);
    /* then each folder's size, one at a time, until the user moves on */
    for (int i = 0; i < n && pending; i++)
    {
        if (l[i].sized) { continue; }
        char p[MAXP];
        pjoin(p, sizeof p, path, l[i].name);
        long long b = 0; int f = 0, tick = 0;
        if (!tree_size_q(p, &b, &f, &tick)) { break; }
        szc_put(p, b, f);
        pthread_mutex_lock(&E.mu);
        if (E.br == l) { l[i].bytes = b; l[i].files = f; l[i].sized = true; bump(); }
        pthread_mutex_unlock(&E.mu);
    }
    pthread_mutex_lock(&E.mu);
    if (E.br == l) { E.br_sizing = false; bump(); }
    pthread_mutex_unlock(&E.mu);
}

static void delete_path(const char *path)
{
    char why[200], parent[MAXP];
    pthread_mutex_lock(&E.mu);
    bool ok = deletable_path(path, why, sizeof why);
    pthread_mutex_unlock(&E.mu);
    const char *name = strrchr(path, '/');
    if (!ok) { say(true, "Didn't delete %s: %s", name ? name + 1 : path, why); return; }
    do_delete(path);
    szc_forget(path);
    scpy(parent, path, sizeof parent);
    char *sl = strrchr(parent, '/');
    if (sl && sl != parent) { *sl = 0; }
    probe_storage();
    browse(parent);
}

/* ------------------------------------------------------------------ files put back by Undo
   Auto-sort leaves these alone (otherwise it would sort them straight back). Kept in data_dir/held.txt
   while the file is still in Downloads with the same size; Sort now (or sorting it by hand) still works. */
typedef struct { char name[256]; long long size; } Held;
static Held *g_held; static int g_nheld; static bool g_held_loaded;
static void held_path(char *p, size_t n) { pjoin(p, n, E.data_dir, "held.txt"); }
static void held_save(void)
{
    char p[MAXP];
    held_path(p, sizeof p);
    if (!g_nheld) { unlink(p); return; }
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) { return; }
    char line[300];
    for (int i = 0; i < g_nheld; i++) { int k = snprintf(line, sizeof line, "%lld\t%s\n", g_held[i].size, g_held[i].name); if (k > 0 && write(fd, line, (size_t)k) < 0) { } }
    close(fd);
}
static void held_load(void)
{
    g_held_loaded = true;
    char p[MAXP];
    held_path(p, sizeof p);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return; }
    char buf[65536];
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) { return; }
    buf[n] = 0;
    for (char *line = buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        char *tab = strchr(line, '\t');
        if (tab) { g_held = realloc(g_held, sizeof(Held) * (size_t)(g_nheld + 1)); g_held[g_nheld].size = strtoll(line, NULL, 10); scpy(g_held[g_nheld].name, tab + 1, 256); g_nheld++; }
        line = nl ? nl + 1 : NULL;
    }
}
static void held_add(const char *name, long long size)
{
    if (!g_held_loaded) { held_load(); }
    if (!jok(name)) { return; }
    g_held = realloc(g_held, sizeof(Held) * (size_t)(g_nheld + 1));
    scpy(g_held[g_nheld].name, name, 256); g_held[g_nheld].size = size; g_nheld++;
    held_save();
}
static bool is_held(const char *name, long long size)
{
    if (!g_held_loaded) { held_load(); }
    for (int i = 0; i < g_nheld; i++) { if (g_held[i].size == size && !strcmp(g_held[i].name, name)) { return true; } }
    return false;
}
/* forgets entries whose file is gone or changed (called with the current downloads list) */
static void held_prune(const DlItem *items, int n)
{
    if (!g_held_loaded) { held_load(); }
    int k = 0;
    for (int i = 0; i < g_nheld; i++)
    {
        bool still = false;
        for (int j = 0; j < n && !still; j++) { still = items[j].held && !strcmp(items[j].name, g_held[i].name); }
        if (still) { g_held[k++] = g_held[i]; }
    }
    if (k != g_nheld) { g_nheld = k; held_save(); }
}

/* ------------------------------------------------------------------ undo (from the move journal) */
typedef struct { char t; long long size; char *a, *b; } JRec;
typedef struct { char *name; int r0, nr; bool ok; char why[120]; int files; } JItem;
typedef struct { char *buf; JRec *r; int nr; JItem *it; int nit; long id, when; char label[64]; bool found; } JBatch;

static void jb_free(JBatch *b) { free(b->buf); free(b->r); free(b->it); memset(b, 0, sizeof *b); }

static char *read_journal(long long *len)
{
    char p[MAXP];
    jpath(p, sizeof p);
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return NULL; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0) { close(fd); return NULL; }
    long long n = st.st_size > (8 << 20) ? (8 << 20) : st.st_size;   /* only the end matters */
    char *buf = malloc((size_t)n + 1);
    ssize_t got = buf ? pread(fd, buf, (size_t)n, (off_t)(st.st_size - n)) : -1;
    close(fd);
    if (got <= 0) { free(buf); return NULL; }
    buf[got] = 0;
    *len = got;
    return buf;
}

/* the newest sort that hasn't been undone */
static bool load_last_batch(JBatch *b)
{
    memset(b, 0, sizeof *b);
    long long len = 0;
    b->buf = read_journal(&len);
    if (!b->buf) { return false; }
    /* pass 1: find the newest B line whose id has no R line */
    long undone[64]; int nu = 0;
    char *start = NULL;
    for (char *line = b->buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (line[0] == 'R' && line[1] == '\t' && nu < 64) { undone[nu++] = strtol(line + 2, NULL, 10); }
        line = nl ? nl + 1 : NULL;
    }
    for (char *line = b->buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (line[0] == 'B' && line[1] == '\t')
        {
            long id = strtol(line + 2, NULL, 10);
            bool u = false;
            for (int i = 0; i < nu; i++) { if (undone[i] == id) { u = true; } }
            if (!u) { start = line; b->id = id; }
        }
        line = nl ? nl + 1 : NULL;
    }
    if (!start) { return false; }
    /* pass 2: that batch's lines, up to its E (or the next B, when the app was closed mid-sort) */
    int cap = 0, icap = 0;
    for (char *line = start; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        char *f[5];
        int nf = tabs(line, f, 5);
        char t = f[0][0];
        if (t == 'B' && line != start) { break; }
        if (t == 'B' && nf >= 4) { b->when = strtol(f[2], NULL, 10); scpy(b->label, f[3], sizeof b->label); }
        else if (t == 'E') { break; }
        else if (t == 'I' && nf >= 2)
        {
            if (b->nit == icap) { icap = icap ? icap * 2 : 16; b->it = realloc(b->it, sizeof(JItem) * (size_t)icap); }
            JItem *it = &b->it[b->nit++];
            memset(it, 0, sizeof *it);
            it->name = f[1]; it->r0 = b->nr;
        }
        else if (b->nit && (t == 'M' || t == 'S' || t == 'U' || t == 'A' || t == 'X'))
        {
            if (b->nr == cap) { cap = cap ? cap * 2 : 64; b->r = realloc(b->r, sizeof(JRec) * (size_t)cap); }
            JRec *r = &b->r[b->nr++];
            memset(r, 0, sizeof *r);
            r->t = t;
            if (t == 'X') { r->a = nf >= 2 ? f[1] : ""; r->size = -1; }
            else if (t == 'U' && nf >= 3) { r->size = strtoll(f[1], NULL, 10); r->b = f[2]; }
            else if (nf >= 4) { r->size = strtoll(f[1], NULL, 10); r->a = f[2]; r->b = f[3]; }
            else { b->nr--; continue; }
            b->it[b->nit - 1].nr++;
        }
        line = nl ? nl + 1 : NULL;
    }
    b->found = b->nit > 0;
    return b->found;
}

static long long now_size(const char *p, bool *exists_out)
{
    struct stat st;
    if (lstat(p, &st) != 0) { *exists_out = false; return -1; }
    *exists_out = true;
    if (!S_ISDIR(st.st_mode)) { return st.st_size; }
    long long bytes = 0; int files = 0;
    tree_size(p, &bytes, &files);
    return bytes;
}

/* can this download be put back exactly as it was? (all or nothing per download) */
static void check_item(JBatch *b, JItem *it)
{
    it->ok = true; it->files = 0;
    for (int k = 0; k < it->nr; k++)
    {
        JRec *r = &b->r[it->r0 + k];
        bool ex;
        if (r->t == 'X') { it->ok = false; snprintf(it->why, sizeof it->why, "The original archive was deleted after unpacking"); return; }
        long long sz = now_size(r->b, &ex);
        if (!ex) { it->ok = false; snprintf(it->why, sizeof it->why, "Something it was moved to is gone now"); return; }
        if (r->size >= 0 && sz != r->size) { it->ok = false; snprintf(it->why, sizeof it->why, "It has changed since it was sorted"); return; }
        if (r->t != 'U')
        {
            if (exists(r->a)) { it->ok = false; snprintf(it->why, sizeof it->why, "A file with the same name is back in Downloads"); return; }
            for (int j = 0; j < k; j++) { JRec *q = &b->r[it->r0 + j]; if (q->t != 'U' && !strcmp(q->a, r->a)) { it->ok = false; snprintf(it->why, sizeof it->why, "It was sorted twice"); return; } }
        }
        if (r->t != 'A') { it->files++; }
    }
}

/* removes empty folders above an unpacked file, up to (not including) its system folder */
static void prune_up(const Settings *cfg, const char *path)
{
    const char *base = NULL;
    for (int st = 0; st < 2; st++)
    {
        const char *bs = storage_base(cfg, st);
        size_t L = strlen(bs);
        if (L && !strncmp(path, bs, L) && path[L] == '/') { base = bs; }
    }
    if (!base) { return; }
    size_t L = strlen(base);
    const char *sys_end = strchr(path + L + 1, '/');   /* <base>/<system>/... */
    if (!sys_end) { return; }
    size_t keep = (size_t)(sys_end - path);
    char d[MAXP];
    scpy(d, path, sizeof d);
    for (;;)
    {
        char *sl = strrchr(d, '/');
        if (!sl || (size_t)(sl - d) <= keep) { break; }
        *sl = 0;
        if (rmdir(d) != 0) { break; }
    }
}

/* publishes what "Undo last sort" would do (E.undo) */
static void undo_scan(void)
{
    JBatch b;
    UndoInfo u;
    memset(&u, 0, sizeof u);
    if (load_last_batch(&b))
    {
        u.avail = true; u.id = b.id; u.when = b.when;
        scpy(u.label, b.label, sizeof u.label);
        for (int i = 0; i < b.nit; i++)
        {
            check_item(&b, &b.it[i]);
            u.nitems++;
            if (b.it[i].ok) { u.nok++; u.nfiles += b.it[i].files; }
            if (i < UNDO_MAX)
            {
                UndoItem *x = &u.items[i];
                scpy(x->name, b.it[i].name, sizeof x->name);
                x->ok = b.it[i].ok; x->files = b.it[i].files;
                scpy(x->why, b.it[i].why, sizeof x->why);
            }
        }
    }
    jb_free(&b);
    pthread_mutex_lock(&E.mu);
    E.undo = u;
    bump();
    pthread_mutex_unlock(&E.mu);
}

static void undo_last(void)
{
    Settings cfg; bool sd_ok;
    snapshot(&cfg, &sd_ok);
    JBatch b;
    if (!load_last_batch(&b)) { say(false, "There's no sort to undo."); jb_free(&b); return; }
    int nok = 0;
    for (int i = 0; i < b.nit; i++) { check_item(&b, &b.it[i]); if (b.it[i].ok) { nok++; } }
    prog_begin("Undoing the last sort", 0, nok, false);
    int done = 0, failed = 0, skipped = 0;
    for (int i = b.nit - 1; i >= 0 && !E.stop; i--)
    {
        JItem *it = &b.it[i];
        if (!it->ok) { say(true, "Can't undo %s: %s", it->name, it->why); skipped++; continue; }
        prog_detail(it->name);
        g_quiet = true;
        bool bad = false;
        /* archives back first; unpacked files are only removed once their archive is back */
        for (int k = 0; k < it->nr && !bad; k++) { JRec *r = &b.r[it->r0 + k]; if (r->t == 'A' && move_merge(r->b, r->a) != 0) { bad = true; } }
        for (int k = it->nr - 1; k >= 0 && !bad; k--)
        {
            JRec *r = &b.r[it->r0 + k];
            if (r->t == 'M' && move_merge(r->b, r->a) != 0) { bad = true; }
            else if (r->t == 'S' && copy_file(r->b, r->a) != 0) { bad = true; }
        }
        for (int k = 0; k < it->nr && !bad; k++)
        {
            JRec *r = &b.r[it->r0 + k];
            if (r->t == 'U') { if (remove_tree(r->b) != 0) { bad = true; } else { prune_up(&cfg, r->b); } }
        }
        g_quiet = false;
        if (bad) { failed++; say(true, "Could not fully undo %s", it->name); }
        else
        {
            done++;
            say(true, "%s  ->  back in Downloads", it->name);
            /* the download itself (the first part, for a set) is what auto-sort would pick up again */
            for (int k = 0; k < it->nr; k++)
            {
                JRec *r = &b.r[it->r0 + k];
                if (r->t == 'U') { continue; }
                const char *nm = strrchr(r->a, '/');
                nm = nm ? nm + 1 : r->a;
                if (!strcmp(nm, it->name)) { held_add(nm, fsize(r->a)); }
            }
        }
        prog_add(0, 1);
    }
    /* marked as undone once tried, so "Undo" moves on to the sort before it */
    char p[MAXP], line[64];
    jpath(p, sizeof p);
    int fd = open(p, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd >= 0) { int k = snprintf(line, sizeof line, "R\t%ld\n", b.id); if (write(fd, line, (size_t)k) < 0) { } fsync(fd); close(fd); }
    jb_free(&b);
    if (E.stop) { say(false, "Stopped. Anything already put back stays in Downloads."); }
    else
    {
        say(false, "Undo: %d download%s put back%s%s.", done, done == 1 ? "" : "s",
            skipped ? ", some couldn't be (see above)" : "", failed ? ", some had problems" : "");
    }
    pthread_mutex_lock(&E.mu); E.lib_valid = false; pthread_mutex_unlock(&E.mu);
    prog_end();
}

/* on start: a move that was cut off (the app was closed or killed mid-copy) leaves a half-written
   "<name>.partial_sync" next to where it was going; the original is still in place, so it's removed */
static void journal_recover(void)
{
    long long len = 0;
    char *buf = read_journal(&len);
    if (!buf) { return; }
    /* the last batch only */
    char *last = NULL;
    for (char *line = buf; line && *line;) { char *nl = strchr(line, '\n'); if (line[0] == 'B') { last = line; } line = nl ? nl + 1 : NULL; }
    for (char *line = last; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        if (line[0] == 'P' && line[1] == '\t')
        {
            char *f[4];
            if (tabs(line, f, 4) == 3)
            {
                char part[MAXP + 16];
                snprintf(part, sizeof part, "%s.partial_sync", f[2]);
                if (exists(part) && exists(f[1]))
                {
                    unlink(part);
                    const char *nm = strrchr(f[1], '/');
                    say(true, "Cleaned up an interrupted move of %s (the original is still in Downloads)", nm ? nm + 1 : f[1]);
                }
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(buf);
    /* keep the journal small: past 1 MB, only its last half is kept (from a batch start) */
    char p[MAXP];
    jpath(p, sizeof p);
    long long size = fsize(p);
    if (size > (1 << 20))
    {
        buf = read_journal(&len);
        char *keep = buf ? strstr(buf + len / 2, "\nB\t") : NULL;
        if (keep)
        {
            char tmp[MAXP + 8];
            snprintf(tmp, sizeof tmp, "%s.tmp", p);
            int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
            size_t n = strlen(keep + 1);
            if (fd >= 0 && write(fd, keep + 1, n) == (ssize_t)n && fsync(fd) == 0) { close(fd); rename(tmp, p); }
            else { if (fd >= 0) { close(fd); } unlink(tmp); }
        }
        free(buf);
    }
}

/* ------------------------------------------------------------------ worker */
enum { J_REFRESH = 1, J_SORT_ALL, J_SORT_ONE, J_LIB, J_LIST, J_MOVE, J_DELETE, J_FIX, J_UNDO, J_BROWSE, J_DELPATH };
typedef struct { int type, a, b; char s1[MAXP], s2[256], s3[128]; } Job;
#define QN 32
static Job g_q[QN];
static void push(int type, const char *s1, const char *s2, const char *s3, int a, int b)
{
    for (int i = 0; i < g_qn; i++)
    {
        Job *j = &g_q[(g_qh + i) % QN];
        if (j->type == type && (type == J_REFRESH || type == J_LIB || type == J_SORT_ALL)) { return; }   /* already queued */
    }
    if (g_qn == QN) { return; }
    Job *j = &g_q[(g_qh + g_qn++) % QN];
    memset(j, 0, sizeof *j);
    j->type = type; j->a = a; j->b = b;
    if (s1) { scpy(j->s1, s1, sizeof j->s1); }
    if (s2) { scpy(j->s2, s2, sizeof j->s2); }
    if (s3) { scpy(j->s3, s3, sizeof j->s3); }
}

void engine_refresh(void) { push(J_REFRESH, 0, 0, 0, 0, 0); }
void engine_sort_all(void) { push(J_SORT_ALL, 0, 0, 0, 0, 0); }
void engine_sort_one(const char *name, int force) { push(J_SORT_ONE, name, 0, 0, force, 0); }
void engine_scan_library(void) { push(J_LIB, 0, 0, 0, 0, 0); }
void engine_list_folder(const char *f) { push(J_LIST, f, 0, 0, 0, 0); }
void engine_move_entry(const char *f, int st, const char *name, const char *tf, int tst) { push(J_MOVE, f, name, tf, st, tst); }
void engine_delete_entry(const char *f, int st, const char *name) { push(J_DELETE, f, name, 0, st, 0); }
void engine_fix_folder(const char *f) { push(J_FIX, f, 0, 0, 0, 0); }
void engine_undo_last(void) { push(J_UNDO, 0, 0, 0, 0, 0); }
void engine_browse(const char *path, bool fresh)
{
    /* a newer folder replaces one that is still waiting */
    for (int i = 0; i < g_qn; i++) { Job *j = &g_q[(g_qh + i) % QN]; if (j->type == J_BROWSE) { scpy(j->s1, path, sizeof j->s1); j->a |= fresh; scpy(E.br_path, path, sizeof E.br_path); E.br_valid = false; return; } }
    scpy(E.br_path, path, sizeof E.br_path);
    E.br_valid = false;
    push(J_BROWSE, path, 0, 0, fresh, 0);
}
void engine_delete_path(const char *path) { push(J_DELPATH, path, 0, 0, 0, 0); }
void engine_stop(void) { E.stop = 1; g_qn = 0; }

static void *worker(void *arg)
{
    (void)arg;
    double last_auto = 0, last_probe = 0;
    {
        /* an unpack that was interrupted (app closed or killed) leaves its work folder behind */
        Settings cfg; bool sd_ok;
        probe_storage();
        snapshot(&cfg, &sd_ok);
        for (int st = 0; st < 2; st++)
        {
            const char *base = storage_base(&cfg, st);
            if (!base[0] || (st == ST_SD && !sd_ok)) { continue; }
            char p[MAXP];
            pjoin(p, sizeof p, base, "_staging");
            if (is_dir(p)) { remove_tree(p); }
        }
        journal_recover();
        undo_scan();
    }
    for (;;)
    {
        Job j;
        bool have = false, autos = false;
        pthread_mutex_lock(&E.mu);
        if (g_qn) { j = g_q[g_qh]; g_qh = (g_qh + 1) % QN; g_qn--; have = true; E.stop = 0; }
        else { autos = E.cfg.auto_sort && E.visible; }
        pthread_mutex_unlock(&E.mu);
        double t = now_s();
        if (!have)
        {
            if (autos && t - last_auto > 2.0)
            {
                last_auto = t;
                if (t - last_probe > 20) { probe_storage(); last_probe = t; }
                E.stop = 0;
                if (sort_pass(true, NULL, -2) > 0) { undo_scan(); szc_clear(); }
                int n = 0;
                free(scan_downloads(&n, false, true));
            }
            usleep(120000);
            continue;
        }
        g_job_area = (j.type == J_REFRESH || j.type == J_SORT_ALL || j.type == J_SORT_ONE) ? PA_SORT : PA_LIB;
        switch (j.type)
        {
        case J_REFRESH: { probe_storage(); last_probe = t; int n = 0; free(scan_downloads(&n, false, true)); undo_scan(); break; }
        case J_SORT_ALL: probe_storage(); sort_pass(false, NULL, -2); { int n = 0; free(scan_downloads(&n, false, true)); } probe_storage(); undo_scan(); break;
        case J_SORT_ONE: sort_pass(false, j.s1, j.a); { int n = 0; free(scan_downloads(&n, false, true)); } probe_storage(); undo_scan(); break;
        case J_UNDO: g_job_area = PA_SORT; undo_last(); { int n = 0; free(scan_downloads(&n, false, true)); } probe_storage(); undo_scan(); break;
        case J_LIB: probe_storage(); scan_library(); break;
        case J_LIST: list_folder(j.s1); break;
        case J_MOVE: move_entry(j.s1, j.a, j.s2, j.s3, j.b); probe_storage(); break;
        case J_DELETE: delete_entry(j.s1, j.a, j.s2); break;
        case J_FIX: fix_folder(j.s1); break;
        case J_BROWSE: g_job_area = PA_STORE; if (j.a) { szc_clear(); } probe_storage(); browse(j.s1); break;
        case J_DELPATH: g_job_area = PA_STORE; delete_path(j.s1); break;
        }
        /* sorting, moving and undo change folder sizes the Storage page remembers */
        if (j.type == J_SORT_ALL || j.type == J_SORT_ONE || j.type == J_UNDO || j.type == J_MOVE || j.type == J_FIX) { szc_clear(); }
        g_job_area = PA_SORT;   /* background auto-sorting belongs to the Sort page */
    }
    return NULL;
}

void engine_start(const char *data_dir)
{
    static bool started;
    if (started) { return; }
    started = true;
    scpy(E.data_dir, data_dir, sizeof E.data_dir);
    load_settings();
    lc_load();
    dels_load();
    art_start();
    bk_start();
    pthread_mutex_lock(&E.mu);
    engine_log("ROM Tools %s started", APP_VERSION);
    push(J_REFRESH, 0, 0, 0, 0, 0);
    pthread_mutex_unlock(&E.mu);
    pthread_t th;
    pthread_create(&th, NULL, worker, NULL);
    pthread_detach(th);
}
