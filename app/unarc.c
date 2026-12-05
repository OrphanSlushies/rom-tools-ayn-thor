/* unarc.c: shared pieces for the .7z and .rar unpackers and the entry points. */
#include "unarc.h"

uint32_t ua_crc32(uint32_t crc, const void *p, size_t n)
{
    const unsigned char *b = p;
    while (n)
    {
        unsigned k = n > (1u << 30) ? (1u << 30) : (unsigned)n;
        crc = (uint32_t)crc32(crc, b, k);
        b += k; n -= k;
    }
    return crc;
}

bool ua_set_open(UaSet *s, const char *const *paths, int n)
{
    memset(s, 0, sizeof *s);
    s->v = calloc((size_t)n, sizeof(UaVol));
    s->n = n;
    for (int i = 0; i < n; i++)
    {
        s->v[i].fd = open(paths[i], O_RDONLY | O_CLOEXEC);
        struct stat st;
        if (s->v[i].fd < 0 || fstat(s->v[i].fd, &st) != 0) { for (int j = 0; j <= i; j++) { if (s->v[j].fd >= 0) { close(s->v[j].fd); } } free(s->v); s->v = NULL; return false; }
        s->v[i].size = st.st_size;
        s->v[i].start = s->total;
        s->total += st.st_size;
    }
    return true;
}

void ua_set_close(UaSet *s)
{
    for (int i = 0; s->v && i < s->n; i++) { if (s->v[i].fd >= 0) { close(s->v[i].fd); } }
    free(s->v);
    memset(s, 0, sizeof *s);
}

long long ua_set_read(UaSet *s, long long off, void *buf, long long len)
{
    long long done = 0;
    while (len > 0 && off < s->total)
    {
        int i = 0;
        while (i + 1 < s->n && s->v[i + 1].start <= off) { i++; }
        long long in_vol = off - s->v[i].start;
        long long can = s->v[i].size - in_vol;
        if (can > len) { can = len; }
        if (can > (1 << 30)) { can = 1 << 30; }
        ssize_t r = pread(s->v[i].fd, (char *)buf + done, (size_t)can, (off_t)in_vol);
        if (r <= 0) { break; }
        done += r; off += r; len -= r;
    }
    return done;
}

#define INBUF (1 << 20)
void ua_in_init(UaIn *in, UaSet *set, UaPiece *pieces, int n)
{
    memset(in, 0, sizeof *in);
    in->set = set; in->pc = pieces; in->npc = n;
    in->buf = malloc(INBUF);
}

void ua_in_free(UaIn *in) { free(in->buf); in->buf = NULL; }

size_t ua_in_fill(UaIn *in)
{
    in->bpos = in->blen = 0;
    while (in->cur < in->npc && in->pos >= in->pc[in->cur].len) { in->cur++; in->pos = 0; }
    if (in->cur >= in->npc || !in->buf) { return 0; }
    long long want = in->pc[in->cur].len - in->pos;
    if (want > INBUF) { want = INBUF; }
    long long got = ua_set_read(in->set, in->pc[in->cur].off + in->pos, in->buf, want);
    if (got <= 0) { in->cur = in->npc; return 0; }
    in->pos += got;
    in->blen = (size_t)got;
    in->total_read += got;
    return in->blen;
}

size_t ua_in_read(UaIn *in, void *dst, size_t n)
{
    size_t done = 0;
    while (done < n)
    {
        if (in->bpos == in->blen && !ua_in_fill(in)) { in->eof = true; break; }
        size_t k = in->blen - in->bpos;
        if (k > n - done) { k = n - done; }
        memcpy((char *)dst + done, in->buf + in->bpos, k);
        in->bpos += k; done += k;
    }
    return done;
}

/* ---------------------------------------------------------------- output files */
bool ua_safe_path(const char *outdir, const char *name, char *out, size_t n)
{
    char clean[MAXPATH_UA];
    size_t k = 0;
    const char *p = name;
    while (*p == '/' || *p == '\\') { p++; }
    if (!*p) { return false; }
    /* drive letters like C: */
    if (p[0] && p[1] == ':') { p += 2; while (*p == '/' || *p == '\\') { p++; } }
    while (*p && k + 1 < sizeof clean)
    {
        char c = *p++;
        if (c == '\\') { c = '/'; }
        if (c == '/' && k && clean[k - 1] == '/') { continue; }
        if ((unsigned char)c < 32) { c = '_'; }
        clean[k++] = c;
    }
    clean[k] = 0;
    for (const char *s = clean; *s;)
    {
        const char *e = strchr(s, '/');
        size_t len = e ? (size_t)(e - s) : strlen(s);
        if ((len == 2 && s[0] == '.' && s[1] == '.') || (len == 1 && s[0] == '.')) { return false; }
        if (!e) { break; }
        s = e + 1;
    }
    while (k && clean[k - 1] == '/') { clean[--k] = 0; }
    if (!k) { return false; }
    int w = snprintf(out, n, "%s/%s", outdir, clean);
    return w > 0 && (size_t)w < n;
}

int ua_mkdirs(const char *path)
{
    char b[MAXPATH_UA];
    size_t L = strlen(path);
    if (L >= sizeof b) { return -1; }
    memcpy(b, path, L + 1);
    for (char *p = b + 1; *p; p++) { if (*p == '/') { *p = 0; mkdir(b, 0775); *p = '/'; } }
    mkdir(b, 0775);
    struct stat st;
    return stat(b, &st) == 0 && S_ISDIR(st.st_mode) ? 0 : -1;
}

int ua_out_open(UaOut *o, const char *name, long long size)
{
    o->fd = -1;
    o->left = size;
    o->crc = 0;
    o->path[0] = 0;
    o->pos = 0;
    if (o->job->peek_name) { o->fd = strcmp(name, o->job->peek_name) ? -3 : -2; return UA_OK; }   /* peek: -2 keep, -3 skip */
    if (!ua_safe_path(o->outdir, name, o->path, sizeof o->path)) { snprintf(o->job->msg, sizeof o->job->msg, "Unsafe file name inside the archive"); return UA_ERR; }
    char dir[MAXPATH_UA];
    snprintf(dir, sizeof dir, "%s", o->path);
    char *s = strrchr(dir, '/');
    if (s) { *s = 0; ua_mkdirs(dir); }
    o->fd = open(o->path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0664);
    if (o->fd < 0) { snprintf(o->job->msg, sizeof o->job->msg, "Could not create %s", name); return UA_ERR; }
    return UA_OK;
}

int ua_out_write(UaOut *o, const uint8_t *p, size_t n)
{
    if (o->job->stop && *o->job->stop) { return UA_STOP; }
    if ((long long)n > o->left) { n = (size_t)o->left; }
    if (o->fd <= -2)
    {
        UaJob *j = o->job;
        long long at = o->pos;
        o->left -= (long long)n; o->pos += (long long)n;
        if (o->fd == -2)
        {
            /* keep the part of this chunk that falls in [peek_skip, peek_skip + cap) */
            long long want = j->peek_skip + (long long)j->peek_len;
            if (at + (long long)n > want && j->peek_len < j->peek_cap)
            {
                size_t from = (size_t)(want - at);
                size_t k = n - from;
                if (k > j->peek_cap - j->peek_len) { k = j->peek_cap - j->peek_len; }
                memcpy(j->peek_buf + j->peek_len, (const uint8_t *)p + from, k);
                j->peek_len += k;
            }
            if (j->peek_len >= j->peek_cap || o->left == 0) { return UA_STOP; }   /* got enough */
        }
        return UA_OK;
    }
    o->crc = ua_crc32(o->crc, p, n);
    o->left -= (long long)n;
    while (n)
    {
        ssize_t w = write(o->fd, p, n);
        if (w < 0) { if (errno == EINTR) { continue; } snprintf(o->job->msg, sizeof o->job->msg, "Write failed (storage full?)"); return UA_ERR; }
        if (o->job->on_bytes) { o->job->on_bytes(o->job->ctx, w); }
        p += w; n -= (size_t)w;
    }
    return UA_OK;
}

int ua_out_close(UaOut *o, bool check_crc, uint32_t crc)
{
    int rc = UA_OK;
    if (o->fd <= -2) { bool kept = o->fd == -2; o->fd = -1; return kept && o->job->peek_len ? UA_STOP : UA_OK; }
    if (o->fd >= 0)
    {
        if (fsync(o->fd) != 0) { rc = UA_ERR; }
        close(o->fd);
    }
    o->fd = -1;
    /* the first reason wins: an unpacker that stopped (unsupported, stopped by the user) has already said why */
    if (o->left != 0) { if (!o->job->msg[0]) { snprintf(o->job->msg, sizeof o->job->msg, "Archive ended early (damaged or a part is missing)"); } rc = UA_ERR; }
    else if (check_crc && o->crc != crc) { snprintf(o->job->msg, sizeof o->job->msg, "Checksum mismatch: the archive is damaged"); rc = UA_ERR; }
    return rc;
}

void ua_utf16_to_utf8(const uint16_t *w, size_t n, char *out, size_t cap)
{
    size_t k = 0;
    for (size_t i = 0; i < n && w[i]; i++)
    {
        uint32_t c = w[i];
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < n && w[i + 1] >= 0xdc00 && w[i + 1] < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (w[i + 1] - 0xdc00); i++; }
        uint8_t b[4]; int L;
        if (c < 0x80) { b[0] = (uint8_t)c; L = 1; }
        else if (c < 0x800) { b[0] = (uint8_t)(0xc0 | (c >> 6)); b[1] = (uint8_t)(0x80 | (c & 63)); L = 2; }
        else if (c < 0x10000) { b[0] = (uint8_t)(0xe0 | (c >> 12)); b[1] = (uint8_t)(0x80 | ((c >> 6) & 63)); b[2] = (uint8_t)(0x80 | (c & 63)); L = 3; }
        else { b[0] = (uint8_t)(0xf0 | (c >> 18)); b[1] = (uint8_t)(0x80 | ((c >> 12) & 63)); b[2] = (uint8_t)(0x80 | ((c >> 6) & 63)); b[3] = (uint8_t)(0x80 | (c & 63)); L = 4; }
        if (k + (size_t)L + 1 > cap) { break; }
        memcpy(out + k, b, (size_t)L); k += (size_t)L;
    }
    out[k] = 0;
}

/* ---------------------------------------------------------------- entry points */
static int kind_of(const char *const *vols, int n)
{
    UaSet s;
    if (!ua_set_open(&s, vols, n)) { return -1; }
    unsigned char sig[8] = { 0 };
    ua_set_read(&s, 0, sig, 8);
    ua_set_close(&s);
    if (!memcmp(sig, "7z\xBC\xAF\x27\x1C", 6)) { return 7; }
    if (!memcmp(sig, "Rar!\x1a\x07", 6)) { return 'r'; }
    return 0;
}

static int run(const char *const *vols, int n, const char *outdir, UaJob *job)
{
    job->msg[0] = 0;
    int k = kind_of(vols, n);
    if (k < 0) { snprintf(job->msg, sizeof job->msg, "Could not open the archive"); return UA_ERR; }
    if (k == 'r') { return ua_rar_run(vols, n, outdir, job); }
    if (k != 7) { snprintf(job->msg, sizeof job->msg, "Not a .7z or .rar archive"); return UA_UNSUPPORTED; }
    UaSet s;
    if (!ua_set_open(&s, vols, n)) { snprintf(job->msg, sizeof job->msg, "Could not open the archive"); return UA_ERR; }
    int rc = outdir ? ua_7z_extract(&s, outdir, job) : ua_7z_list(&s, job);
    ua_set_close(&s);
    return rc;
}

int ua_list(const char *const *vols, int n, UaJob *job) { return run(vols, n, NULL, job); }
int ua_extract(const char *const *vols, int n, const char *outdir, UaJob *job) { return run(vols, n, outdir, job); }
