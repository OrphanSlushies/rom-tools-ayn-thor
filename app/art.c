/* art.c: box art from the LaunchBox Games Database (see art.h) */
#include "art.h"

ArtInfo g_art;

#define LIST_URL "https://gamesdb.launchbox-app.com/Metadata.zip"
#define IMG_URL "https://images.launchbox-app.com/"
#define THUMB_MAX 240            /* covers are kept no bigger than this (pixels, either side) */

/* LaunchBox's platform names for each ES-DE folder ROM Tools knows */
static const struct { const char *platform, *folder; } k_plat[] = {
    { "Nintendo Entertainment System", "nes" }, { "Nintendo Famicom Disk System", "nes" },
    { "Super Nintendo Entertainment System", "snes" }, { "Nintendo Game Boy", "gb" }, { "Nintendo Game Boy Color", "gbc" },
    { "Nintendo Game Boy Advance", "gba" }, { "Nintendo DS", "nds" }, { "Nintendo 3DS", "n3ds" }, { "Nintendo 64", "n64" },
    { "Nintendo GameCube", "gc" }, { "Nintendo Wii", "wii" }, { "Nintendo Wii U", "wiiu" }, { "Nintendo Switch", "switch" },
    { "Nintendo Switch 2", "switch2" }, { "Nintendo Virtual Boy", "virtualboy" },
    { "Sega Genesis", "genesis" }, { "Sega Mega Drive", "genesis" }, { "Sega 32X", "sega32x" }, { "Sega Master System", "mastersystem" },
    { "Sega Game Gear", "gamegear" }, { "Sega Saturn", "saturn" }, { "Sega Dreamcast", "dreamcast" }, { "Sega CD", "segacd" },
    { "Sony Playstation", "psx" }, { "Sony Playstation 2", "ps2" }, { "Sony Playstation 3", "ps3" }, { "Sony PSP", "psp" },
    { "Microsoft Xbox", "xbox" }, { "Microsoft Xbox 360", "xbox360" },
    { "NEC TurboGrafx-16", "pcengine" }, { "NEC TurboGrafx-CD", "pcenginecd" },
    { "SNK Neo Geo AES", "neogeo" }, { "SNK Neo Geo MVS", "neogeo" }, { "SNK Neo Geo Pocket", "ngp" }, { "SNK Neo Geo Pocket Color", "ngp" },
    { "WonderSwan", "wonderswan" }, { "WonderSwan Color", "wonderswan" }, { "Bandai WonderSwan", "wonderswan" }, { "Bandai WonderSwan Color", "wonderswan" },
    { "Atari Lynx", "atarilynx" }, { "Atari 2600", "atari2600" }, { "Atari 5200", "atari5200" }, { "Atari 7800", "atari7800" },
    { "Atari Jaguar", "atarijaguar" }, { "Atari Jaguar CD", "atarijaguarcd" }, { "3DO Interactive Multiplayer", "3do" },
    { "Philips CD-i", "cdimono1" }, { "Arcade", "arcade" }, { "Android", "android" },
};

static void wake(void) { E.version++; if (E.notify) { E.notify(); } }
static void cpy(char *d, const char *s, size_t n) { size_t k = strlen(s); if (k >= n) { k = n - 1; } memcpy(d, s, k); d[k] = 0; }
static void art_dir(char *out, size_t n, const char *sub) { if (sub) { snprintf(out, n, "%s/art/%s", E.data_dir, sub); } else { snprintf(out, n, "%s/art", E.data_dir); } }
static long long fsz(const char *p) { struct stat st; return stat(p, &st) == 0 ? (long long)st.st_size : -1; }

/* ------------------------------------------------------------------ matching titles */
static const char k_latin1[64] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   /* U+00C0..U+00FF */

void title_key(char *out, size_t n, const char *title)
{
    /* words in lower case without accents; (...) [...] {...} dropped; & is "and"; "the" doesn't count */
    char w[256];
    size_t k = 0, wl = 0;
    int depth = 0;
    out[0] = 0;
    for (const unsigned char *s = (const unsigned char *)title;; s++)
    {
        int c = *s;
        if (c == 0xC3 && s[1] >= 0x80 && s[1] <= 0xBF) { c = (unsigned char)k_latin1[s[1] - 0x80]; s++; }
        else if (c >= 0x80) { continue; }   /* other non-Latin letters are left out */
        bool letter = depth == 0 && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'));
        if (letter) { if (wl < sizeof w - 1) { w[wl++] = (char)((c >= 'A' && c <= 'Z') ? c + 32 : c); } continue; }
        /* the end of a word: keep it unless it's "the" */
        if (wl && !(wl == 3 && !memcmp(w, "the", 3))) { for (size_t i = 0; i < wl && k < n - 1; i++) { out[k++] = w[i]; } out[k] = 0; }
        wl = 0;
        if (c == '&' && depth == 0) { for (const char *a = "and"; *a && k < n - 1; a++) { out[k++] = *a; } out[k] = 0; }
        if (c == '(' || c == '[' || c == '{') { depth++; }
        if ((c == ')' || c == ']' || c == '}') && depth) { depth--; }
        if (!c) { break; }
    }
}

static uint64_t fnv(const char *s) { uint64_t h = 1469598103934665603ull; for (; *s; s++) { h = (h ^ (unsigned char)*s) * 1099511628211ull; } return h; }

/* ------------------------------------------------------------------ the index (data_dir/art/index.txt)
   one line per title: folder, title key, cover file name. Kept in memory sorted by (system, key hash). */
typedef struct { uint64_t h; int sys; int file; } IdxRow;
static IdxRow *g_idx; static int g_nidx; static char *g_idx_pool;

static int cmp_idx(const void *a, const void *b)
{
    const IdxRow *x = a, *y = b;
    if (x->sys != y->sys) { return x->sys < y->sys ? -1 : 1; }
    return x->h < y->h ? -1 : x->h > y->h;
}

static const char *idx_find(int sys, const char *key)
{
    IdxRow k = { fnv(key), sys, 0 };
    IdxRow *r = g_idx ? bsearch(&k, g_idx, (size_t)g_nidx, sizeof(IdxRow), cmp_idx) : NULL;
    return r ? g_idx_pool + r->file : NULL;
}

/* loads index.txt; returns the number of rows (-1 when there is none). Art thread, E.mu not held. */
static int idx_load(void)
{
    char p[MAXP];
    art_dir(p, sizeof p, "index.txt");
    long long size = fsz(p);
    if (size <= 0 || size > (256 << 20)) { return -1; }
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return -1; }
    char *buf = malloc((size_t)size + 1);
    long long got = 0;
    while (buf && got < size) { ssize_t r = read(fd, buf + got, (size_t)(size - got)); if (r <= 0) { break; } got += r; }
    close(fd);
    if (!buf || got != size) { free(buf); return -1; }
    buf[size] = 0;
    int cap = 0, n = 0;
    for (char *s = buf; *s; s++) { if (*s == '\n') { cap++; } }
    IdxRow *rows = malloc(sizeof(IdxRow) * (size_t)(cap + 1));
    if (!rows) { free(buf); return -1; }
    long when = 0;
    for (char *line = buf; line && *line;)
    {
        char *nl = strchr(line, '\n');
        if (nl) { *nl = 0; }
        if (line[0] == '#')
        {
            if (!strncmp(line, "#when\t", 6)) { when = strtol(line + 6, NULL, 10); }
            if (!strncmp(line, "#games\t", 7)) { g_art.games = (int)strtol(line + 7, NULL, 10); }
        }
        else
        {
            char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
            if (t2)
            {
                *t1 = 0; *t2 = 0;
                int sys = sys_by_folder(line);
                if (sys >= 0 && t2[1]) { rows[n].sys = sys; rows[n].h = fnv(t1 + 1); rows[n].file = (int)(t2 + 1 - buf); n++; }
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    qsort(rows, (size_t)n, sizeof(IdxRow), cmp_idx);
    pthread_mutex_lock(&E.mu);
    free(g_idx); free(g_idx_pool);
    g_idx = rows; g_nidx = n; g_idx_pool = buf;
    g_art.when = when;
    pthread_mutex_unlock(&E.mu);
    return n;
}

/* ------------------------------------------------------------------ reading Metadata.zip
   Metadata.xml (about half a gigabyte) is inflated a piece at a time, never written out. Only three
   kinds of record matter: <Game> (Name, DatabaseID, Platform), <GameAlternateName> (AlternateName,
   DatabaseID) and <GameImage> (DatabaseID, FileName, Type, Region). */
typedef struct { int id, sys, name; } GRow;      /* name: offset in the pool */
typedef struct { int id, name; } ARow;
typedef struct { int id, rank, file; } IRow;
typedef struct {
    GRow *g; int ng, cg; ARow *a; int na, ca; IRow *im; int ni, ci;
    char *pool; size_t np, cp;
} Meta;

static int pool_add(Meta *m, const char *s, size_t n)
{
    if (m->np + n + 1 > m->cp)
    {
        size_t c = m->cp ? m->cp * 2 : (1 << 20);
        while (c < m->np + n + 1) { c *= 2; }
        char *p = realloc(m->pool, c);
        if (!p) { return -1; }
        m->pool = p; m->cp = c;
    }
    memcpy(m->pool + m->np, s, n);
    m->pool[m->np + n] = 0;
    int off = (int)m->np;
    m->np += n + 1;
    return off;
}
#define GROW(arr, n, cap) do { if ((n) == (cap)) { int nc_ = (cap) ? (cap) * 2 : 4096; void *p_ = realloc((arr), sizeof(*(arr)) * (size_t)nc_); if (!p_) { break; } (arr) = p_; (cap) = nc_; } } while (0)

/* the text of <tag>...</tag> inside rec (entities decoded), or "" */
static void field(const char *rec, const char *end, const char *tag, char *out, size_t n)
{
    char open_[40];
    int k = snprintf(open_, sizeof open_, "<%s>", tag);
    out[0] = 0;
    const char *s = strstr(rec, open_);
    if (!s || s >= end) { return; }
    s += k;
    const char *e = strstr(s, "</");
    if (!e || e > end) { return; }
    size_t o = 0;
    while (s < e && o < n - 1)
    {
        if (*s == '&')
        {
            static const struct { const char *ent; char c; } ents[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' }, { "&#39;", '\'' } };
            bool done = false;
            for (size_t i = 0; i < sizeof ents / sizeof ents[0]; i++)
            {
                size_t l = strlen(ents[i].ent);
                if (!strncmp(s, ents[i].ent, l)) { out[o++] = ents[i].c; s += l; done = true; break; }
            }
            if (done) { continue; }
        }
        out[o++] = *s++;
    }
    out[o] = 0;
}

static int plat_folder(const char *platform)
{
    for (size_t i = 0; i < sizeof k_plat / sizeof k_plat[0]; i++) { if (!strcasecmp(platform, k_plat[i].platform)) { return sys_by_folder(k_plat[i].folder); } }
    return -1;
}

static int img_rank(const char *type, const char *region)
{
    int t = !strcmp(type, "Box - Front") ? 0 : !strcmp(type, "Box - Front - Reconstructed") ? 1 : !strcmp(type, "Fanart - Box - Front") ? 2 : -1;
    if (t < 0) { return -1; }
    int r = (!strcasecmp(region, "North America") || !strcasecmp(region, "United States")) ? 0 : !strcasecmp(region, "World") ? 1 : !region[0] ? 2
          : (!strcasecmp(region, "Europe") || !strcasecmp(region, "United Kingdom")) ? 3 : 4;
    return t * 10 + r;
}

static void on_record(Meta *m, int kind, const char *rec, const char *end)
{
    char id[24], a[512], b[256], c[160];
    field(rec, end, "DatabaseID", id, sizeof id);
    int gid = (int)strtol(id, NULL, 10);
    if (gid <= 0) { return; }
    if (kind == 0)
    {
        field(rec, end, "Platform", a, sizeof a);
        int sys = plat_folder(a);
        if (sys < 0) { return; }
        field(rec, end, "Name", a, sizeof a);
        if (!a[0]) { return; }
        GROW(m->g, m->ng, m->cg);
        if (m->ng == m->cg) { return; }
        int off = pool_add(m, a, strlen(a));
        if (off < 0) { return; }
        m->g[m->ng].id = gid; m->g[m->ng].sys = sys; m->g[m->ng].name = off; m->ng++;
    }
    else if (kind == 1)
    {
        field(rec, end, "AlternateName", a, sizeof a);
        if (!a[0]) { return; }
        GROW(m->a, m->na, m->ca);
        if (m->na == m->ca) { return; }
        int off = pool_add(m, a, strlen(a));
        if (off < 0) { return; }
        m->a[m->na].id = gid; m->a[m->na].name = off; m->na++;
    }
    else
    {
        field(rec, end, "Type", b, sizeof b);
        field(rec, end, "Region", c, sizeof c);
        int rank = img_rank(b, c);
        if (rank < 0) { return; }
        field(rec, end, "FileName", a, sizeof a);
        if (!a[0] || strchr(a, '/') || strchr(a, '\\') || strstr(a, "..")) { return; }
        GROW(m->im, m->ni, m->ci);
        if (m->ni == m->ci) { return; }
        int off = pool_add(m, a, strlen(a));
        if (off < 0) { return; }
        m->im[m->ni].id = gid; m->im[m->ni].rank = rank; m->im[m->ni].file = off; m->ni++;
    }
}

static uint32_t rd32(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/* finds Metadata.xml in the zip: where its data starts, its sizes and method */
static bool zip_find(int fd, long long fsize_, long long *data, long long *csize, long long *usize, int *method)
{
    unsigned char tail[65557];
    long long tn = fsize_ < (long long)sizeof tail ? fsize_ : (long long)sizeof tail;
    if (pread(fd, tail, (size_t)tn, fsize_ - tn) != tn) { return false; }
    long long eocd = -1;
    for (long long i = tn - 22; i >= 0; i--) { if (rd32(tail + i) == 0x06054b50) { eocd = i; break; } }
    if (eocd < 0) { return false; }
    long long cd = rd32(tail + eocd + 16), cdn = rd16(tail + eocd + 10);
    if (cd == 0xffffffffll && eocd >= 20 && rd32(tail + eocd - 20) == 0x07064b50)
    {
        /* zip64 */
        unsigned char l[56];
        long long z64 = (long long)rd32(tail + eocd - 20 + 8) | ((long long)rd32(tail + eocd - 20 + 12) << 32);
        if (pread(fd, l, 56, z64) != 56 || rd32(l) != 0x06064b50) { return false; }
        cdn = (long long)rd32(l + 32); cd = (long long)rd32(l + 48) | ((long long)rd32(l + 52) << 32);
    }
    long long off = cd;
    for (long long i = 0; i < cdn; i++)
    {
        unsigned char h[46], name[300];
        if (pread(fd, h, 46, off) != 46 || rd32(h) != 0x02014b50) { return false; }
        int nl = rd16(h + 28), xl = rd16(h + 30), cl = rd16(h + 32);
        int rn = nl < (int)sizeof name - 1 ? nl : (int)sizeof name - 1;
        if (pread(fd, name, (size_t)rn, off + 46) != rn) { return false; }
        name[rn] = 0;
        if (!strcasecmp((char *)name, "Metadata.xml"))
        {
            long long cs = rd32(h + 20), us = rd32(h + 24), lo = rd32(h + 42);
            if (cs == 0xffffffffll || us == 0xffffffffll || lo == 0xffffffffll)
            {
                unsigned char x[256];
                int xr = xl < 256 ? xl : 256;
                if (pread(fd, x, (size_t)xr, off + 46 + nl) != xr) { return false; }
                for (int p = 0; p + 4 <= xr;)
                {
                    int id = rd16(x + p), sz = rd16(x + p + 2), q = p + 4;
                    if (id == 1)
                    {
                        if (us == 0xffffffffll && q + 8 <= xr) { us = (long long)rd32(x + q) | ((long long)rd32(x + q + 4) << 32); q += 8; }
                        if (cs == 0xffffffffll && q + 8 <= xr) { cs = (long long)rd32(x + q) | ((long long)rd32(x + q + 4) << 32); q += 8; }
                        if (lo == 0xffffffffll && q + 8 <= xr) { lo = (long long)rd32(x + q) | ((long long)rd32(x + q + 4) << 32); }
                        break;
                    }
                    p += 4 + sz;
                }
            }
            unsigned char lh[30];
            if (pread(fd, lh, 30, lo) != 30 || rd32(lh) != 0x04034b50) { return false; }
            *data = lo + 30 + rd16(lh + 26) + rd16(lh + 28);
            *csize = cs; *usize = us; *method = rd16(h + 10);
            return true;
        }
        off += 46 + nl + xl + cl;
    }
    return false;
}

/* finds whole records in buf[0..n): returns how many bytes were used */
static size_t scan_records(Meta *m, char *buf, size_t n)
{
    static const char *const opens[3] = { "<Game>", "<GameAlternateName>", "<GameImage>" };
    static const char *const closes[3] = { "</Game>", "</GameAlternateName>", "</GameImage>" };
    size_t pos = 0;
    char save = buf[n];
    buf[n] = 0;
    for (;;)
    {
        char *lt = strstr(buf + pos, "<Game");
        if (!lt) { pos = n > 32 ? n - 32 : pos; break; }   /* keep a little in case a tag is cut in half */
        int kind = -1;
        for (int k = 0; k < 3; k++) { if (!strncmp(lt, opens[k], strlen(opens[k]))) { kind = k; break; } }
        if (kind < 0)
        {
            if ((size_t)(lt - buf) + 24 > n) { pos = (size_t)(lt - buf); break; }   /* the tag may be cut off */
            pos = (size_t)(lt - buf) + 5;
            continue;
        }
        char *e = strstr(lt, closes[kind]);
        if (!e) { pos = (size_t)(lt - buf); break; }
        on_record(m, kind, lt, e);
        pos = (size_t)(e - buf) + strlen(closes[kind]);
    }
    buf[n] = save;
    return pos;
}

static void on_list_progress(long long done, long long total)
{
    pthread_mutex_lock(&E.mu);
    g_art.done = done; g_art.total = total;
    wake();
    pthread_mutex_unlock(&E.mu);
}

static void set_state(int st, const char *msg)
{
    pthread_mutex_lock(&E.mu);
    g_art.state = st;
    cpy(g_art.msg, msg, sizeof g_art.msg);
    wake();
    pthread_mutex_unlock(&E.mu);
}

static int cmp_i(const void *a, const void *b) { const IRow *x = a, *y = b; return x->id != y->id ? (x->id < y->id ? -1 : 1) : x->rank - y->rank; }
static int cmp_a(const void *a, const void *b) { const ARow *x = a, *y = b; return x->id < y->id ? -1 : x->id > y->id; }

/* reads Metadata.zip and writes index.txt; returns the number of games with a cover, or -1 */
static int build_index(const char *zip)
{
    int fd = open(zip, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return -1; }
    long long data, cs, us; int method;
    if (!zip_find(fd, fsz(zip), &data, &cs, &us, &method) || (method != 8 && method != 0)) { close(fd); return -1; }
    Meta m;
    memset(&m, 0, sizeof m);
    size_t cap = 4 << 20, have = 0;
    char *buf = malloc(cap + 1);
    unsigned char *in = malloc(1 << 18);
    z_stream z;
    memset(&z, 0, sizeof z);
    bool ok = buf && in && (method == 0 || inflateInit2(&z, -15) == Z_OK);
    long long left = cs, off = data;
    int zr = Z_OK;
    while (ok)
    {
        /* fill buf with more of the XML */
        size_t room = cap - have;
        if (method == 0)
        {
            size_t want = left < (long long)room ? (size_t)left : room;
            ssize_t r = want ? pread(fd, buf + have, want, off) : 0;
            if (r < 0) { ok = false; break; }
            off += r; left -= r; have += (size_t)r;
            if (r == 0 && !left) { zr = Z_STREAM_END; }
        }
        else
        {
            z.next_out = (unsigned char *)buf + have; z.avail_out = (unsigned)room;
            while (z.avail_out && zr == Z_OK)
            {
                if (!z.avail_in && left > 0)
                {
                    size_t want = left < (1 << 18) ? (size_t)left : (1 << 18);
                    ssize_t r = pread(fd, in, want, off);
                    if (r <= 0) { ok = false; break; }
                    off += r; left -= r;
                    z.next_in = in; z.avail_in = (unsigned)r;
                }
                zr = inflate(&z, Z_NO_FLUSH);
                if (zr == Z_BUF_ERROR && !z.avail_in && left <= 0) { zr = Z_STREAM_END; }
            }
            if (zr != Z_OK && zr != Z_STREAM_END) { ok = false; break; }
            size_t got = room - z.avail_out;
            have += got;
        }
        size_t used = scan_records(&m, buf, have);
        memmove(buf, buf + used, have - used);
        have -= used;
        if (zr == Z_STREAM_END) { break; }
        if (have == cap) { ok = false; break; }   /* one record bigger than 4 MB: not the file we expect */
    }
    if (method == 8) { inflateEnd(&z); }
    close(fd);
    free(in); free(buf);
    int games = -1;
    if (ok)
    {
        /* each game's best front cover, then a line for its name and every other name it goes by */
        qsort(m.im, (size_t)m.ni, sizeof(IRow), cmp_i);
        qsort(m.a, (size_t)m.na, sizeof(ARow), cmp_a);
        char p[MAXP], tmp[MAXP + 8];
        art_dir(p, sizeof p, "index.txt");
        snprintf(tmp, sizeof tmp, "%s.tmp", p);
        int o = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool wok = o >= 0;
        char line[1200], key[300];
        if (wok) { int k = snprintf(line, sizeof line, "#when\t%ld\n", (long)time(NULL)); wok = write(o, line, (size_t)k) == k; }
        long games_at = wok ? (long)lseek(o, 0, SEEK_CUR) : 0;
        if (wok) { wok = write(o, "#games\t0000000000\n", 18) == 18; }
        games = 0;
        for (int i = 0; wok && i < m.ng; i++)
        {
            /* the first image row with this id is the best one (sorted by rank) */
            int lo = 0, hi = m.ni;
            while (lo < hi) { int mid = (lo + hi) / 2; if (m.im[mid].id < m.g[i].id) { lo = mid + 1; } else { hi = mid; } }
            if (lo >= m.ni || m.im[lo].id != m.g[i].id) { continue; }
            const char *file = m.pool + m.im[lo].file, *folder = g_systems[m.g[i].sys].folder;
            games++;
            title_key(key, sizeof key, m.pool + m.g[i].name);
            if (key[0]) { int k = snprintf(line, sizeof line, "%s\t%s\t%s\n", folder, key, file); wok = write(o, line, (size_t)k) == k; }
            int al = 0, ah = m.na;
            while (al < ah) { int mid = (al + ah) / 2; if (m.a[mid].id < m.g[i].id) { al = mid + 1; } else { ah = mid; } }
            for (int j = al; wok && j < m.na && m.a[j].id == m.g[i].id; j++)
            {
                title_key(key, sizeof key, m.pool + m.a[j].name);
                if (key[0]) { int k = snprintf(line, sizeof line, "%s\t%s\t%s\n", folder, key, file); wok = write(o, line, (size_t)k) == k; }
            }
        }
        if (wok) { int k = snprintf(line, sizeof line, "#games\t%010d\n", games); wok = pwrite(o, line, (size_t)k, games_at) == k; }
        if (o >= 0) { close(o); }
        if (wok) { rename(tmp, p); } else { unlink(tmp); games = -1; }
    }
    free(m.g); free(m.a); free(m.im); free(m.pool);
    return games;
}

/* ------------------------------------------------------------------ covers */
typedef struct { uint64_t key; int state; ArtImg img; unsigned used; } Cover;   /* state: 0 asked, 1 have, 2 none */
#define NCOV 160
static Cover g_cov[NCOV];
static unsigned g_tick;
static bool g_list_wanted, g_forget_wanted;

/* a file's title key: without its file type (".gba") */
static void name_key(char *k, size_t n, const char *name) { char g[300]; game_name(g, sizeof g, name); title_key(k, n, g); }
static uint64_t cover_key(int sys, const char *name) { char k[300]; name_key(k, sizeof k, name); return fnv(k) ^ ((uint64_t)(sys + 1) * 0x9E3779B97F4A7C15ull); }

static Cover *cover_slot(uint64_t key, bool make)
{
    for (int i = 0; i < NCOV; i++) { if (g_cov[i].key == key && (g_cov[i].state || g_cov[i].used)) { return &g_cov[i]; } }
    if (!make) { return NULL; }
    /* the least recently shown cover makes room */
    Cover *best = &g_cov[0];
    for (int i = 0; i < NCOV; i++) { if (g_cov[i].used < best->used) { best = &g_cov[i]; } }
    free(best->img.px);
    memset(best, 0, sizeof *best);
    best->key = key;
    return best;
}

/* names asked for since the art thread last looked: (sys, name) */
typedef struct { int sys; char name[256]; uint64_t key; } Ask;
#define NASK 48
static Ask g_ask[NASK]; static int g_nask;

const ArtImg *art_cover(int sys, const char *name)
{
    if (!E.cfg.art || !g_idx || sys < 0) { return NULL; }   /* a failed new download keeps using the index it had */
    uint64_t key = cover_key(sys, name);
    Cover *c = cover_slot(key, false);
    g_tick++;
    if (c) { c->used = g_tick; return c->state == 1 ? &c->img : NULL; }
    c = cover_slot(key, true);
    c->used = g_tick; c->state = 0;
    if (g_nask < NASK) { Ask *a = &g_ask[g_nask++]; a->sys = sys; cpy(a->name, name, sizeof a->name); a->key = key; }
    else { c->used = 0; c->key = 0; }   /* asked too much at once: ask again next frame */
    return NULL;
}

bool art_missing(int sys, const char *name)
{
    Cover *c = cover_slot(cover_key(sys, name), false);
    return c && c->state == 2;
}

static void mkdir_p(const char *p) { char b[MAXP]; cpy(b, p, sizeof b); for (char *s = b + 1; *s; s++) { if (*s == '/') { *s = 0; mkdir(b, 0700); *s = '/'; } } mkdir(b, 0700); }

/* finds, fetches and decodes one cover; returns 1 have (img filled), 2 none */
static int fetch_cover(const Ask *a, ArtImg *img)
{
    char key[300], file[256];
    name_key(key, sizeof key, a->name);
    pthread_mutex_lock(&E.mu);
    const char *f = key[0] ? idx_find(a->sys, key) : NULL;
    if (f) { cpy(file, f, sizeof file); }
    pthread_mutex_unlock(&E.mu);
    if (!f) { return 2; }
    char dir[MAXP], thumb[MAXP + 300], raw[MAXP + 300], url[400];
    art_dir(dir, sizeof dir, g_systems[a->sys].folder);
    snprintf(thumb, sizeof thumb, "%s/%s.thumb.jpg", dir, file);
    int w = 0, h = 0;
    uint32_t *px = plat_decode_image(thumb, THUMB_MAX, THUMB_MAX, &w, &h);
    if (!px)
    {
        /* not saved yet: download the cover, keep a small copy, drop the original */
        mkdir_p(dir);
        snprintf(raw, sizeof raw, "%s/%s.part", dir, file);
        snprintf(url, sizeof url, IMG_URL "%s", file);
        bool ok = plat_fetch(url, raw, NULL) == 0 && plat_make_thumb(raw, thumb, THUMB_MAX, THUMB_MAX) == 0;
        unlink(raw);
        if (!ok) { unlink(thumb); return 2; }
        px = plat_decode_image(thumb, THUMB_MAX, THUMB_MAX, &w, &h);
        if (!px) { return 2; }
        long long b = fsz(thumb);
        pthread_mutex_lock(&E.mu);
        g_art.cache_bytes += b > 0 ? b : 0;
        pthread_mutex_unlock(&E.mu);
    }
    img->px = px; img->w = w; img->h = h;
    return 1;
}

static long long dir_bytes(const char *p)
{
    long long t = 0;
    DIR *d = opendir(p);
    if (!d) { return 0; }
    struct dirent *e;
    char c[MAXP + 300];
    while ((e = readdir(d)))
    {
        if (e->d_name[0] == '.') { continue; }
        snprintf(c, sizeof c, "%s/%s", p, e->d_name);
        struct stat st;
        if (lstat(c, &st) != 0) { continue; }
        t += S_ISDIR(st.st_mode) ? dir_bytes(c) : (long long)st.st_size;
    }
    closedir(d);
    return t;
}

static void rm_tree(const char *p)
{
    struct stat st;
    if (lstat(p, &st) != 0) { return; }
    if (!S_ISDIR(st.st_mode)) { unlink(p); return; }
    DIR *d = opendir(p);
    if (d)
    {
        struct dirent *e;
        char c[MAXP + 300];
        while ((e = readdir(d))) { if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) { snprintf(c, sizeof c, "%s/%s", p, e->d_name); rm_tree(c); } }
        closedir(d);
    }
    rmdir(p);
}

static void get_list(void)
{
    char dir[MAXP], zip[MAXP], part[MAXP + 8];
    art_dir(dir, sizeof dir, NULL);
    mkdir_p(dir);
    art_dir(zip, sizeof zip, "Metadata.zip");
    snprintf(part, sizeof part, "%s.part", zip);
    pthread_mutex_lock(&E.mu); g_art.done = 0; g_art.total = 0; pthread_mutex_unlock(&E.mu);
    set_state(ART_GETTING, "Downloading the LaunchBox game list…");
    if (plat_fetch(LIST_URL, part, on_list_progress) != 0)
    {
        unlink(part);
        set_state(ART_FAILED, "Couldn't download the game list. Check the Wi-Fi and try again.");
        return;
    }
    rename(part, zip);
    set_state(ART_GETTING, "Reading the game list…");
    int games = build_index(zip);
    unlink(zip);   /* only the small index is kept */
    if (games < 0 || idx_load() < 0)
    {
        set_state(ART_FAILED, "The game list couldn't be read. Try again later.");
        return;
    }
    pthread_mutex_lock(&E.mu);
    for (int i = 0; i < NCOV; i++) { free(g_cov[i].img.px); memset(&g_cov[i], 0, sizeof g_cov[i]); }
    g_art.games = games;
    pthread_mutex_unlock(&E.mu);
    char msg[120];
    snprintf(msg, sizeof msg, "Box art for %d games", games);
    set_state(ART_READY, msg);
    engine_note("Game art: downloaded the LaunchBox game list (box art for %d games)", games);
}

static void *art_thread(void *arg)
{
    (void)arg;
    char dir[MAXP];
    art_dir(dir, sizeof dir, NULL);
    long long cb = dir_bytes(dir);
    int n = idx_load();
    pthread_mutex_lock(&E.mu);
    g_art.cache_bytes = cb;
    if (n >= 0)
    {
        g_art.state = ART_READY;
        snprintf(g_art.msg, sizeof g_art.msg, "Box art ready");
    }
    g_art.started = true;
    wake();
    pthread_mutex_unlock(&E.mu);
    for (;;)
    {
        Ask a; bool have = false, list = false, forget = false;
        pthread_mutex_lock(&E.mu);
        if (g_forget_wanted) { forget = true; g_forget_wanted = false; }
        else if (g_list_wanted) { list = true; g_list_wanted = false; }
        else if (g_nask) { a = g_ask[0]; memmove(g_ask, g_ask + 1, sizeof(Ask) * (size_t)(--g_nask)); have = true; }
        pthread_mutex_unlock(&E.mu);
        if (forget)
        {
            rm_tree(dir);
            pthread_mutex_lock(&E.mu);
            free(g_idx); free(g_idx_pool); g_idx = NULL; g_idx_pool = NULL; g_nidx = 0;
            for (int i = 0; i < NCOV; i++) { free(g_cov[i].img.px); memset(&g_cov[i], 0, sizeof g_cov[i]); }
            g_nask = 0;
            memset(&g_art, 0, sizeof g_art);
            g_art.started = true;
            wake();
            pthread_mutex_unlock(&E.mu);
            continue;
        }
        if (list) { get_list(); continue; }
        if (!have) { usleep(80000); continue; }
        ArtImg img = { 0, 0, 0 };
        int st = fetch_cover(&a, &img);
        pthread_mutex_lock(&E.mu);
        Cover *c = cover_slot(a.key, false);
        if (c && !c->state) { c->state = st; c->img = img; wake(); }
        else { free(img.px); }
        pthread_mutex_unlock(&E.mu);
    }
    return NULL;
}

void art_get_list(void) { g_list_wanted = true; g_art.state = ART_GETTING; cpy(g_art.msg, "Starting…", sizeof g_art.msg); }
void art_forget(void) { g_forget_wanted = true; }

void art_start(void)
{
    static bool started;
    if (started) { return; }
    started = true;
    pthread_t th;
    pthread_create(&th, NULL, art_thread, NULL);
    pthread_detach(th);
}

/* without a platform layer (desktop tools), there is no network and no picture decoder */
__attribute__((weak)) int plat_fetch(const char *url, const char *dest, void (*progress)(long long, long long)) { (void)url; (void)dest; (void)progress; return -1; }
__attribute__((weak)) int plat_make_thumb(const char *src, const char *dst, int maxw, int maxh) { (void)src; (void)dst; (void)maxw; (void)maxh; return -1; }
__attribute__((weak)) uint32_t *plat_decode_image(const char *path, int maxw, int maxh, int *w, int *h) { (void)path; (void)maxw; (void)maxh; (void)w; (void)h; return NULL; }
