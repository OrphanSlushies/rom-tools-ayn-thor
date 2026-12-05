/* un7z.c: .7z unpacking. LZMA, LZMA2, Deflate, Copy, with the BCJ (x86), ARM and Delta filters.
   Encoded (compressed) headers, solid blocks, empty files/folders and split .7z.001 sets are handled.
   Written from the 7z format description (7zFormat.txt) and the LZMA specification. */
#include "unarc.h"

typedef struct Sink Sink;
struct Sink { int (*write)(Sink *, const uint8_t *, size_t); int (*finish)(Sink *); };

/* ================================================================ LZMA */
typedef struct { uint16_t choice, choice2, low[16][8], mid[16][8], high[256]; } LenDec;
typedef struct {
    UaIn *in; uint32_t range, code;
    uint8_t *win; size_t wsize, wpos, wflush; bool full;
    uint64_t pos;
    unsigned lc, lp, pb;
    uint16_t *lit; size_t nlit;
    uint16_t is_match[192], is_rep[12], is_g0[12], is_g1[12], is_g2[12], is_rep0_long[192];
    uint16_t slot[4][64], spec[115], align[16];
    LenDec ld, rd;
    unsigned state; uint32_t rep0, rep1, rep2, rep3;
    Sink *out; int err;
    volatile int *stop;
} Lzma;

#define NORM() do { if (d->range < (1u << 24)) { d->range <<= 8; d->code = (d->code << 8) | (uint32_t)ua_in_byte(d->in); } } while (0)

static inline int rbit(Lzma *d, uint16_t *p)
{
    uint32_t bound = (d->range >> 11) * *p;
    int b;
    if (d->code < bound) { d->range = bound; *p = (uint16_t)(*p + ((2048 - *p) >> 5)); b = 0; }
    else { d->range -= bound; d->code -= bound; *p = (uint16_t)(*p - (*p >> 5)); b = 1; }
    NORM();
    return b;
}

static inline unsigned tree(Lzma *d, uint16_t *p, int bits)
{
    unsigned m = 1;
    for (int i = 0; i < bits; i++) { m = (m << 1) + (unsigned)rbit(d, p + m); }
    return m - (1u << bits);
}

static inline unsigned rtree(Lzma *d, uint16_t *p, int bits)
{
    unsigned m = 1, s = 0;
    for (int i = 0; i < bits; i++) { unsigned b = (unsigned)rbit(d, p + m); m = (m << 1) + b; s |= b << i; }
    return s;
}

static uint32_t direct(Lzma *d, int n)
{
    uint32_t res = 0;
    do
    {
        d->range >>= 1;
        d->code -= d->range;
        uint32_t t = 0u - (d->code >> 31);
        d->code += d->range & t;
        NORM();
        res = (res << 1) + (t + 1);
    } while (--n);
    return res;
}

static void rc_init(Lzma *d)
{
    d->range = 0xFFFFFFFFu; d->code = 0;
    ua_in_byte(d->in);
    for (int i = 0; i < 4; i++) { d->code = (d->code << 8) | (uint32_t)ua_in_byte(d->in); }
}

static void fill16(uint16_t *p, size_t n) { for (size_t i = 0; i < n; i++) { p[i] = 1024; } }

static bool lzma_props(Lzma *d, unsigned lc, unsigned lp, unsigned pb)
{
    if (lc > 8 || lp > 4 || pb > 4) { return false; }
    size_t n = (size_t)0x300 << (lc + lp);
    if (n != d->nlit) { free(d->lit); d->lit = malloc(n * 2); d->nlit = n; if (!d->lit) { return false; } }
    d->lc = lc; d->lp = lp; d->pb = pb;
    return true;
}

static void lzma_reset_state(Lzma *d)
{
    fill16(d->lit, d->nlit);
    fill16(d->is_match, 192); fill16(d->is_rep, 12); fill16(d->is_g0, 12); fill16(d->is_g1, 12); fill16(d->is_g2, 12); fill16(d->is_rep0_long, 192);
    fill16(&d->slot[0][0], 256); fill16(d->spec, 115); fill16(d->align, 16);
    fill16((uint16_t *)&d->ld, sizeof(LenDec) / 2); fill16((uint16_t *)&d->rd, sizeof(LenDec) / 2);
    d->state = 0; d->rep0 = d->rep1 = d->rep2 = d->rep3 = 0;
}

static bool lzma_win(Lzma *d, uint64_t dict, uint64_t limit)
{
    uint64_t w = dict;
    if (limit && limit < w) { w = limit; }
    if (w < 4096) { w = 4096; }
    if (w > ((uint64_t)1 << 32)) { return false; }
    d->win = malloc((size_t)w);
    d->wsize = (size_t)w;
    d->wpos = d->wflush = 0; d->full = false; d->pos = 0;
    return d->win != NULL;
}

static int lzma_flush(Lzma *d)
{
    if (d->wpos > d->wflush)
    {
        int r = d->out->write(d->out, d->win + d->wflush, d->wpos - d->wflush);
        if (r) { return r; }
    }
    d->wflush = d->wpos;
    if (d->wpos == d->wsize) { d->wpos = d->wflush = 0; d->full = true; }
    return UA_OK;
}

static inline int put(Lzma *d, uint8_t b)
{
    d->win[d->wpos++] = b;
    d->pos++;
    if (d->wpos == d->wsize) { return lzma_flush(d); }
    return UA_OK;
}

static inline uint8_t back(Lzma *d, uint32_t dist)   /* dist: 0 = previous byte */
{
    size_t b = (size_t)dist + 1;
    return d->win[d->wpos >= b ? d->wpos - b : d->wsize + d->wpos - b];
}

static unsigned len_dec(Lzma *d, LenDec *l, unsigned ps)
{
    if (!rbit(d, &l->choice)) { return tree(d, l->low[ps], 3); }
    if (!rbit(d, &l->choice2)) { return 8 + tree(d, l->mid[ps], 3); }
    return 16 + tree(d, l->high, 8);
}

/* produces up to `want` bytes; returns produced count, or <0 on error. *eos set on end marker. */
static long long lzma_run(Lzma *d, uint64_t want, bool *eos)
{
    uint64_t start = d->pos;
    unsigned pbm = (1u << d->pb) - 1, lpm = (1u << d->lp) - 1;
    int r;
    uint64_t checked = 0;
    while (d->pos - start < want)
    {
        if (d->pos - checked > (1 << 20)) { checked = d->pos; if (d->stop && *d->stop) { return UA_STOP; } if (d->in->eof) { return UA_ERR; } }
        unsigned ps = (unsigned)d->pos & pbm;
        if (!rbit(d, &d->is_match[(d->state << 4) + ps]))
        {
            uint8_t prev = (d->wpos || d->full) ? back(d, 0) : 0;
            uint16_t *p = d->lit + 0x300 * (((d->pos & lpm) << d->lc) + (prev >> (8 - d->lc)));
            unsigned sym = 1;
            if (d->state >= 7)
            {
                unsigned mb = back(d, d->rep0);
                do
                {
                    unsigned mbit = (mb >> 7) & 1;
                    mb <<= 1;
                    unsigned b = (unsigned)rbit(d, &p[((1 + mbit) << 8) + sym]);
                    sym = (sym << 1) | b;
                    if (mbit != b) { break; }
                } while (sym < 0x100);
            }
            while (sym < 0x100) { sym = (sym << 1) | (unsigned)rbit(d, &p[sym]); }
            if ((r = put(d, (uint8_t)sym))) { return r; }
            d->state = d->state < 4 ? 0 : (d->state < 10 ? d->state - 3 : d->state - 6);
            continue;
        }
        unsigned len;
        if (rbit(d, &d->is_rep[d->state]))
        {
            if (!d->wpos && !d->full) { return UA_ERR; }
            if (!rbit(d, &d->is_g0[d->state]))
            {
                if (!rbit(d, &d->is_rep0_long[(d->state << 4) + ps]))
                {
                    d->state = d->state < 7 ? 9 : 11;
                    if ((r = put(d, back(d, d->rep0)))) { return r; }
                    continue;
                }
            }
            else
            {
                uint32_t dist;
                if (!rbit(d, &d->is_g1[d->state])) { dist = d->rep1; }
                else
                {
                    if (!rbit(d, &d->is_g2[d->state])) { dist = d->rep2; }
                    else { dist = d->rep3; d->rep3 = d->rep2; }
                    d->rep2 = d->rep1;
                }
                d->rep1 = d->rep0; d->rep0 = dist;
            }
            len = len_dec(d, &d->rd, ps);
            d->state = d->state < 7 ? 8 : 11;
        }
        else
        {
            d->rep3 = d->rep2; d->rep2 = d->rep1; d->rep1 = d->rep0;
            len = len_dec(d, &d->ld, ps);
            d->state = d->state < 7 ? 7 : 10;
            unsigned ls = len < 3 ? len : 3;
            unsigned slot = tree(d, d->slot[ls], 6);
            uint32_t dist;
            if (slot < 4) { dist = slot; }
            else
            {
                int nd = (int)(slot >> 1) - 1;
                dist = (2 | (slot & 1)) << nd;
                if (slot < 14) { dist += rtree(d, d->spec + dist - slot, nd); }
                else { dist += direct(d, nd - 4) << 4; dist += rtree(d, d->align, 4); }
            }
            if (dist == 0xFFFFFFFFu) { if (eos) { *eos = true; } break; }
            d->rep0 = dist;
            if (!d->full && dist >= d->wpos) { return UA_ERR; }
            if (dist >= d->wsize) { return UA_ERR; }
        }
        len += 2;
        uint64_t room = want - (d->pos - start);
        if (len > room) { return UA_ERR; }
        size_t b = (size_t)d->rep0 + 1;
        size_t src = d->wpos >= b ? d->wpos - b : d->wsize + d->wpos - b;
        while (len--)
        {
            uint8_t c = d->win[src];
            if (++src == d->wsize) { src = 0; }
            if ((r = put(d, c))) { return r; }
        }
    }
    return (long long)(d->pos - start);
}

static void lzma_free(Lzma *d) { free(d->win); free(d->lit); d->win = NULL; d->lit = NULL; }

static long long in_consumed(UaIn *in) { return in->total_read - (long long)(in->blen - in->bpos); }

/* raw LZMA stream in memory with a known output size (no header, no end marker needed): CHD hunks */
typedef struct { Sink s; uint8_t *dst; size_t cap, n; } RawSink;
static int raw_write(Sink *s, const uint8_t *p, size_t n)
{
    RawSink *m = (RawSink *)s;
    if (m->n + n > m->cap) { return UA_ERR; }
    memcpy(m->dst + m->n, p, n); m->n += n;
    return UA_OK;
}
int ua_lzma_mem(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn, unsigned lc, unsigned lp, unsigned pb, uint32_t dict)
{
    UaIn in;
    memset(&in, 0, sizeof in);
    in.buf = (uint8_t *)src; in.blen = sn;          /* no set: reading past the end is EOF */
    RawSink m = { { raw_write, NULL }, dst, dn, 0 };
    Lzma d;
    memset(&d, 0, sizeof d);
    d.in = &in; d.out = &m.s;
    if (!lzma_props(&d, lc, lp, pb) || !lzma_win(&d, dict, dn)) { lzma_free(&d); return UA_ERR; }
    lzma_reset_state(&d);
    rc_init(&d);
    long long got = lzma_run(&d, dn, NULL);
    int rc = got < 0 ? (int)got : lzma_flush(&d);
    lzma_free(&d);
    return rc == UA_OK && m.n == dn ? UA_OK : UA_ERR;
}

/* 7z LZMA coder: props = lc/lp/pb byte + 4-byte dictionary size */
static int run_lzma(UaIn *in, const uint8_t *props, int np, uint64_t size, Sink *out, volatile int *stop)
{
    if (np < 5) { return UA_ERR; }
    Lzma d;
    memset(&d, 0, sizeof d);
    d.in = in; d.out = out; d.stop = stop;
    unsigned b = props[0];
    uint32_t dict = (uint32_t)props[1] | ((uint32_t)props[2] << 8) | ((uint32_t)props[3] << 16) | ((uint32_t)props[4] << 24);
    if (b >= 225 || !lzma_props(&d, b % 9, (b / 9) % 5, b / 45) || !lzma_win(&d, dict, size)) { lzma_free(&d); return UA_ERR; }
    lzma_reset_state(&d);
    rc_init(&d);
    bool eos = false;
    long long got = lzma_run(&d, size, &eos);
    int rc = got < 0 ? (int)got : UA_OK;
    if (rc == UA_OK) { rc = lzma_flush(&d); }
    if (rc == UA_OK && (uint64_t)got != size) { rc = UA_ERR; }
    lzma_free(&d);
    return rc;
}

static int run_lzma2(UaIn *in, const uint8_t *props, int np, uint64_t size, Sink *out, volatile int *stop)
{
    if (np < 1 || props[0] > 40) { return UA_ERR; }
    uint64_t dict = props[0] == 40 ? 0xFFFFFFFFull : ((uint64_t)(2 | (props[0] & 1)) << (props[0] / 2 + 11));
    Lzma d;
    memset(&d, 0, sizeof d);
    d.in = in; d.out = out; d.stop = stop;
    if (!lzma_win(&d, dict, size)) { lzma_free(&d); return UA_ERR; }
    int rc = UA_OK;
    bool have_props = false;
    uint64_t total = 0;
    for (;;)
    {
        int c = ua_in_byte(in);
        if (in->eof) { rc = UA_ERR; break; }
        if (c == 0) { break; }
        if (c == 1 || c == 2)
        {
            if (c == 1) { if ((rc = lzma_flush(&d))) { break; } d.wpos = d.wflush = 0; d.full = false; d.pos = 0; }
            unsigned n = ((unsigned)ua_in_byte(in) << 8) | (unsigned)ua_in_byte(in);
            n++;
            for (unsigned i = 0; i < n && rc == UA_OK; i++) { rc = put(&d, (uint8_t)ua_in_byte(in)); }
            total += n;
            if (in->eof) { rc = UA_ERR; }
            if (rc) { break; }
            continue;
        }
        if (c < 0x80) { rc = UA_ERR; break; }
        uint64_t us = ((uint64_t)(c & 0x1f) << 16);
        us += ((unsigned)ua_in_byte(in) << 8); us += (unsigned)ua_in_byte(in); us++;
        unsigned ps = ((unsigned)ua_in_byte(in) << 8); ps += (unsigned)ua_in_byte(in); ps++;
        int mode = (c >> 5) & 3;
        if (mode == 3) { if ((rc = lzma_flush(&d))) { break; } d.wpos = d.wflush = 0; d.full = false; d.pos = 0; }
        if (mode >= 2)
        {
            unsigned pb = (unsigned)ua_in_byte(in);
            if (pb >= 225 || !lzma_props(&d, pb % 9, (pb / 9) % 5, pb / 45) || d.lc + d.lp > 4) { rc = UA_ERR; break; }
            have_props = true;
        }
        if (!have_props) { rc = UA_ERR; break; }
        if (mode >= 1) { lzma_reset_state(&d); }
        long long st = in_consumed(in);
        rc_init(&d);
        long long got = lzma_run(&d, us, NULL);
        if (got < 0) { rc = (int)got; break; }
        if ((uint64_t)got != us) { rc = UA_ERR; break; }
        long long used = in_consumed(in) - st;
        if (used > (long long)ps) { rc = UA_ERR; break; }
        while (used < (long long)ps) { ua_in_byte(in); used++; }
        total += us;
    }
    if (rc == UA_OK) { rc = lzma_flush(&d); }
    if (rc == UA_OK && total != size) { rc = UA_ERR; }
    lzma_free(&d);
    return rc;
}

static int run_copy(UaIn *in, uint64_t size, Sink *out, volatile int *stop)
{
    uint8_t *buf = malloc(1 << 20);
    int rc = buf ? UA_OK : UA_ERR;
    while (size && rc == UA_OK)
    {
        if (stop && *stop) { rc = UA_STOP; break; }
        size_t k = size > (1 << 20) ? (1 << 20) : (size_t)size;
        size_t got = ua_in_read(in, buf, k);
        if (got != k) { rc = UA_ERR; break; }
        rc = out->write(out, buf, k);
        size -= k;
    }
    free(buf);
    return rc;
}

static int run_deflate(UaIn *in, uint64_t size, Sink *out, volatile int *stop)
{
    z_stream zs;
    memset(&zs, 0, sizeof zs);
    if (inflateInit2(&zs, -15) != Z_OK) { return UA_ERR; }
    uint8_t *ob = malloc(1 << 20);
    uint64_t total = 0;
    int rc = ob ? UA_OK : UA_ERR;
    bool done = false;
    while (!done && rc == UA_OK)
    {
        if (stop && *stop) { rc = UA_STOP; break; }
        if (in->bpos == in->blen && !ua_in_fill(in)) { rc = UA_ERR; break; }
        zs.next_in = in->buf + in->bpos; zs.avail_in = (unsigned)(in->blen - in->bpos);
        do
        {
            zs.next_out = ob; zs.avail_out = 1 << 20;
            int r = inflate(&zs, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) { rc = UA_ERR; break; }
            size_t have = (1 << 20) - zs.avail_out;
            if (have) { total += have; rc = out->write(out, ob, have); }
            if (r == Z_STREAM_END) { done = true; break; }
            if (r == Z_BUF_ERROR && zs.avail_in == 0) { break; }
        } while (rc == UA_OK && (zs.avail_out == 0 || zs.avail_in > 0));
        in->bpos = in->blen - zs.avail_in;
    }
    inflateEnd(&zs);
    free(ob);
    if (rc == UA_OK && total != size) { rc = UA_ERR; }
    return rc;
}

/* ================================================================ filters (as sinks) */
typedef struct { Sink base; Sink *next; int kind; uint8_t *buf; size_t n, cap; uint32_t ip, state; unsigned dist; uint8_t hist[256]; uint32_t hpos; } Filter;
enum { F_X86, F_ARM, F_DELTA };

#define T86(b) ((((b) + 1) & 0xFE) == 0)
static size_t x86_convert(uint8_t *data, size_t size, uint32_t ip, uint32_t *state)
{
    size_t pos = 0;
    uint32_t mask = *state & 7;
    if (size < 5) { return 0; }
    size -= 4;
    ip += 5;
    for (;;)
    {
        uint8_t *p = data + pos;
        const uint8_t *limit = data + size;
        for (; p < limit; p++) { if ((*p & 0xFE) == 0xE8) { break; } }
        {
            size_t d = (size_t)(p - data - pos);
            pos = (size_t)(p - data);
            if (p >= limit) { *state = (d > 2 ? 0 : mask >> (unsigned)d); return pos; }
            if (d > 2) { mask = 0; }
            else
            {
                mask >>= (unsigned)d;
                if (mask != 0 && (mask > 4 || mask == 3 || T86(p[(size_t)(mask >> 1) + 1]))) { mask = (mask >> 1) | 4; pos++; continue; }
            }
        }
        if (T86(p[4]))
        {
            uint32_t v = ((uint32_t)p[4] << 24) | ((uint32_t)p[3] << 16) | ((uint32_t)p[2] << 8) | ((uint32_t)p[1]);
            uint32_t cur = ip + (uint32_t)pos;
            pos += 5;
            v -= cur;
            if (mask != 0)
            {
                unsigned sh = (mask & 6) << 2;
                if (T86((uint8_t)(v >> sh))) { v ^= (((uint32_t)0x100 << sh) - 1); v -= cur; }
                mask = 0;
            }
            p[1] = (uint8_t)v; p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)(v >> 16); p[4] = (uint8_t)(0 - ((v >> 24) & 1));
        }
        else { mask = (mask >> 1) | 4; pos++; }
    }
}

static size_t arm_convert(uint8_t *data, size_t size, uint32_t ip)
{
    size &= ~(size_t)3;
    ip += 8;
    for (size_t i = 0; i < size; i += 4)
    {
        if (data[i + 3] == 0xEB)
        {
            uint32_t src = ((uint32_t)data[i + 2] << 16) | ((uint32_t)data[i + 1] << 8) | data[i];
            src <<= 2;
            uint32_t dest = src - (ip + (uint32_t)i);
            dest >>= 2;
            data[i + 2] = (uint8_t)(dest >> 16); data[i + 1] = (uint8_t)(dest >> 8); data[i] = (uint8_t)dest;
        }
    }
    return size;
}

static int filter_write(Sink *s, const uint8_t *p, size_t n)
{
    Filter *f = (Filter *)s;
    if (f->kind == F_DELTA)
    {
        uint8_t tmp[65536];
        while (n)
        {
            size_t k = n > sizeof tmp ? sizeof tmp : n;
            for (size_t i = 0; i < k; i++)
            {
                uint8_t v = (uint8_t)(p[i] + f->hist[(f->hpos - f->dist) & 255]);
                f->hist[f->hpos & 255] = v;
                f->hpos++;
                tmp[i] = v;
            }
            int r = f->next->write(f->next, tmp, k);
            if (r) { return r; }
            p += k; n -= k;
        }
        return UA_OK;
    }
    while (n)
    {
        size_t k = f->cap - f->n;
        if (k > n) { k = n; }
        memcpy(f->buf + f->n, p, k);
        f->n += k; p += k; n -= k;
        size_t done = f->kind == F_X86 ? x86_convert(f->buf, f->n, f->ip, &f->state) : arm_convert(f->buf, f->n, f->ip);
        f->ip += (uint32_t)done;
        if (done)
        {
            int r = f->next->write(f->next, f->buf, done);
            if (r) { return r; }
            memmove(f->buf, f->buf + done, f->n - done);
            f->n -= done;
        }
    }
    return UA_OK;
}

static int filter_finish(Sink *s)
{
    Filter *f = (Filter *)s;
    if (f->n) { int r = f->next->write(f->next, f->buf, f->n); f->n = 0; if (r) { return r; } }
    return f->next->finish ? f->next->finish(f->next) : UA_OK;
}

/* ================================================================ 7z container */
enum { kEnd, kHeader, kArchiveProperties, kAdditionalStreamsInfo, kMainStreamsInfo, kFilesInfo, kPackInfo, kUnPackInfo,
       kSubStreamsInfo, kSize, kCRC, kFolder, kCodersUnPackSize, kNumUnPackStream, kEmptyStream, kEmptyFile, kAnti,
       kName, kCTime, kATime, kMTime, kWinAttributes, kComment, kEncodedHeader, kStartPos, kDummy };

typedef struct { uint8_t id[16]; int idlen, nin, nout; uint8_t props[64]; int nprops; } Coder;
typedef struct {
    int ncoders; Coder c[8]; int nbind, bin[8], bout[8]; int npacked, packed[8];
    uint64_t usize[8]; int nout; bool crc_def; uint32_t crc; uint64_t nsub; int first_pack;
} Folder;
typedef struct {
    uint64_t packpos; uint64_t npack; uint64_t *packsize;
    uint64_t nfolders; Folder *folders;
    uint64_t nsubs; uint64_t *subsize; bool *subcrc_def; uint32_t *subcrc;
} Streams;
typedef struct { char *name; uint64_t size; bool has_stream, dir, crc_def; uint32_t crc; } Entry;

typedef struct { const uint8_t *p, *e; bool bad; } Cur;
static int rb(Cur *c) { if (c->p >= c->e) { c->bad = true; return 0; } return *c->p++; }
static uint64_t rnum(Cur *c)
{
    int first = rb(c);
    int mask = 0x80;
    uint64_t v = 0;
    for (int i = 0; i < 8; i++)
    {
        if ((first & mask) == 0) { v |= (uint64_t)(first & (mask - 1)) << (8 * i); return v; }
        v |= (uint64_t)rb(c) << (8 * i);
        mask >>= 1;
    }
    return v;
}
static uint32_t ru32(Cur *c) { uint32_t v = 0; for (int i = 0; i < 4; i++) { v |= (uint32_t)rb(c) << (8 * i); } return v; }
static void rbits(Cur *c, bool *v, uint64_t n)
{
    int b = 0, m = 0;
    for (uint64_t i = 0; i < n; i++) { if (!m) { b = rb(c); m = 0x80; } v[i] = (b & m) != 0; m >>= 1; }
}
static void rdigests(Cur *c, uint64_t n, bool *def, uint32_t *crc)
{
    int all = rb(c);
    if (all) { for (uint64_t i = 0; i < n; i++) { def[i] = true; } } else { rbits(c, def, n); }
    for (uint64_t i = 0; i < n; i++) { if (def[i]) { crc[i] = ru32(c); } }
}

static bool too_many(Cur *c, uint64_t n) { return n > (uint64_t)(c->e - c->p) + 16 || n > 10000000; }

static void streams_free(Streams *s) { free(s->packsize); free(s->folders); free(s->subsize); free(s->subcrc_def); free(s->subcrc); memset(s, 0, sizeof *s); }

static bool read_folder(Cur *c, Folder *f)
{
    memset(f, 0, sizeof *f);
    uint64_t nc = rnum(c);
    if (nc < 1 || nc > 8) { return false; }
    f->ncoders = (int)nc;
    int tin = 0, tout = 0;
    for (int i = 0; i < f->ncoders; i++)
    {
        Coder *k = &f->c[i];
        int fl = rb(c);
        k->idlen = fl & 15;
        if (k->idlen > 16) { return false; }
        for (int j = 0; j < k->idlen; j++) { k->id[j] = (uint8_t)rb(c); }
        if (fl & 0x10) { k->nin = (int)rnum(c); k->nout = (int)rnum(c); } else { k->nin = k->nout = 1; }
        if (k->nin > 4 || k->nout > 4) { return false; }
        if (fl & 0x20)
        {
            uint64_t np = rnum(c);
            if (np > 64) { for (uint64_t j = 0; j < np; j++) { rb(c); } k->nprops = 0; }
            else { k->nprops = (int)np; for (int j = 0; j < k->nprops; j++) { k->props[j] = (uint8_t)rb(c); } }
        }
        tin += k->nin; tout += k->nout;
    }
    if (tout > 8 || tin > 8) { return false; }
    f->nout = tout;
    f->nbind = tout - 1;
    for (int i = 0; i < f->nbind; i++) { f->bin[i] = (int)rnum(c); f->bout[i] = (int)rnum(c); }
    f->npacked = tin - f->nbind;
    if (f->npacked < 1 || f->npacked > 8) { return false; }
    if (f->npacked == 1)
    {
        for (int i = 0; i < tin; i++)
        {
            bool bound = false;
            for (int j = 0; j < f->nbind; j++) { if (f->bin[j] == i) { bound = true; } }
            if (!bound) { f->packed[0] = i; break; }
        }
    }
    else { for (int i = 0; i < f->npacked; i++) { f->packed[i] = (int)rnum(c); } }
    /* every stream index must point inside this folder (a malformed archive must not send us
       outside the coder table) */
    for (int i = 0; i < f->nbind; i++) { if (f->bin[i] < 0 || f->bin[i] >= tin || f->bout[i] < 0 || f->bout[i] >= tout) { return false; } }
    for (int i = 0; i < f->npacked; i++) { if (f->packed[i] < 0 || f->packed[i] >= tin) { return false; } }
    return !c->bad;
}

static bool read_streams(Cur *c, Streams *s)
{
    memset(s, 0, sizeof *s);
    for (;;)
    {
        int t = rb(c);
        if (c->bad) { return false; }
        if (t == kEnd) { break; }
        if (t == kPackInfo)
        {
            s->packpos = rnum(c);
            s->npack = rnum(c);
            if (too_many(c, s->npack)) { return false; }
            s->packsize = calloc(s->npack + 1, sizeof(uint64_t));
            for (;;)
            {
                int u = rb(c);
                if (c->bad) { return false; }
                if (u == kEnd) { break; }
                if (u == kSize) { for (uint64_t i = 0; i < s->npack; i++) { s->packsize[i] = rnum(c); } }
                else if (u == kCRC) { bool *d = calloc(s->npack + 1, 1); uint32_t *x = calloc(s->npack + 1, 4); rdigests(c, s->npack, d, x); free(d); free(x); }
                else { return false; }
            }
        }
        else if (t == kUnPackInfo)
        {
            if (rb(c) != kFolder) { return false; }
            s->nfolders = rnum(c);
            if (too_many(c, s->nfolders)) { return false; }
            if (rb(c) != 0) { return false; }   /* external */
            s->folders = calloc(s->nfolders + 1, sizeof(Folder));
            for (uint64_t i = 0; i < s->nfolders; i++) { if (!read_folder(c, &s->folders[i])) { return false; } s->folders[i].nsub = 1; }
            if (rb(c) != kCodersUnPackSize) { return false; }
            for (uint64_t i = 0; i < s->nfolders; i++) { for (int j = 0; j < s->folders[i].nout; j++) { s->folders[i].usize[j] = rnum(c); } }
            for (;;)
            {
                int u = rb(c);
                if (c->bad) { return false; }
                if (u == kEnd) { break; }
                if (u == kCRC)
                {
                    bool *d = calloc(s->nfolders + 1, 1); uint32_t *x = calloc(s->nfolders + 1, 4);
                    rdigests(c, s->nfolders, d, x);
                    for (uint64_t i = 0; i < s->nfolders; i++) { s->folders[i].crc_def = d[i]; s->folders[i].crc = x[i]; }
                    free(d); free(x);
                }
                else { return false; }
            }
        }
        else if (t == kSubStreamsInfo)
        {
            int u = rb(c);
            if (u == kNumUnPackStream)
            {
                for (uint64_t i = 0; i < s->nfolders; i++) { s->folders[i].nsub = rnum(c); if (s->folders[i].nsub > 10000000) { return false; } }
                u = rb(c);
            }
            uint64_t total = 0;
            for (uint64_t i = 0; i < s->nfolders; i++) { total += s->folders[i].nsub; }
            if (too_many(c, total / 2)) { return false; }
            s->nsubs = total;
            s->subsize = calloc(total + 1, sizeof(uint64_t));
            s->subcrc_def = calloc(total + 1, 1);
            s->subcrc = calloc(total + 1, 4);
            uint64_t k = 0;
            for (uint64_t i = 0; i < s->nfolders; i++)
            {
                Folder *f = &s->folders[i];
                int mo = 0;
                for (int o = 0; o < f->nout; o++) { bool bound = false; for (int j = 0; j < f->nbind; j++) { if (f->bout[j] == o) { bound = true; } } if (!bound) { mo = o; } }
                uint64_t fsz = f->usize[mo], sum = 0;
                if (!f->nsub) { continue; }
                for (uint64_t j = 0; j + 1 < f->nsub; j++)
                {
                    uint64_t v = (u == kSize) ? rnum(c) : 0;
                    s->subsize[k++] = v; sum += v;
                }
                if (sum > fsz) { return false; }
                s->subsize[k++] = fsz - sum;
            }
            if (u == kSize) { u = rb(c); }
            /* streams whose CRC is not known yet */
            uint64_t nunk = 0;
            for (uint64_t i = 0; i < s->nfolders; i++) { if (!(s->folders[i].nsub == 1 && s->folders[i].crc_def)) { nunk += s->folders[i].nsub; } }
            k = 0;
            for (uint64_t i = 0; i < s->nfolders; i++) { if (s->folders[i].nsub == 1 && s->folders[i].crc_def) { s->subcrc_def[k] = true; s->subcrc[k] = s->folders[i].crc; } k += s->folders[i].nsub; }
            while (u != kEnd && !c->bad)
            {
                if (u == kCRC)
                {
                    bool *d = calloc(nunk + 1, 1); uint32_t *x = calloc(nunk + 1, 4);
                    rdigests(c, nunk, d, x);
                    uint64_t q = 0; k = 0;
                    for (uint64_t i = 0; i < s->nfolders; i++)
                    {
                        if (s->folders[i].nsub == 1 && s->folders[i].crc_def) { k++; continue; }
                        for (uint64_t j = 0; j < s->folders[i].nsub; j++, k++, q++) { s->subcrc_def[k] = d[q]; s->subcrc[k] = x[q]; }
                    }
                    free(d); free(x);
                }
                else { return false; }
                u = rb(c);
            }
        }
        else { return false; }
    }
    if (s->nfolders && !s->subsize)
    {
        /* no SubStreamsInfo: one stream per folder */
        s->nsubs = s->nfolders;
        s->subsize = calloc(s->nfolders + 1, sizeof(uint64_t));
        s->subcrc_def = calloc(s->nfolders + 1, 1);
        s->subcrc = calloc(s->nfolders + 1, 4);
        for (uint64_t i = 0; i < s->nfolders; i++)
        {
            Folder *f = &s->folders[i];
            int mo = 0;
            for (int o = 0; o < f->nout; o++) { bool bound = false; for (int j = 0; j < f->nbind; j++) { if (f->bout[j] == o) { bound = true; } } if (!bound) { mo = o; } }
            s->subsize[i] = f->usize[mo]; s->subcrc_def[i] = f->crc_def; s->subcrc[i] = f->crc;
        }
    }
    /* where each folder's packed streams start */
    uint64_t pi = 0;
    for (uint64_t i = 0; i < s->nfolders; i++) { s->folders[i].first_pack = (int)pi; pi += (uint64_t)s->folders[i].npacked; }
    if (pi > s->npack) { return false; }
    return !c->bad;
}

static bool id_is(const Coder *k, const uint8_t *id, int n) { return k->idlen == n && !memcmp(k->id, id, (size_t)n); }
static const uint8_t ID_COPY[] = { 0 }, ID_LZMA[] = { 3, 1, 1 }, ID_LZMA2[] = { 0x21 }, ID_DEFLATE[] = { 4, 1, 8 };
static const uint8_t ID_X86[] = { 3, 3, 1, 3 }, ID_ARM[] = { 3, 3, 5, 1 }, ID_DELTA[] = { 3 }, ID_AES[] = { 6, 0xf1, 7, 1 };

static bool is_filter(const Coder *k) { return id_is(k, ID_X86, 4) || id_is(k, ID_ARM, 4) || id_is(k, ID_DELTA, 1); }
static bool is_decoder(const Coder *k) { return id_is(k, ID_COPY, 1) || id_is(k, ID_LZMA, 3) || id_is(k, ID_LZMA2, 1) || id_is(k, ID_DEFLATE, 3); }

static const char *coder_name(const Coder *k)
{
    static const struct { uint8_t id[4]; int n; const char *name; } names[] = {
        { { 3, 3, 1, 0x1b }, 4, "BCJ2" }, { { 3, 4, 1 }, 3, "PPMd" }, { { 4, 2, 2 }, 3, "BZip2" }, { { 0xa }, 1, "ARM64" },
        { { 3, 3, 2, 5 }, 4, "PowerPC" }, { { 3, 3, 4, 1 }, 4, "IA64" }, { { 3, 3, 7, 1 }, 4, "ARM Thumb" }, { { 3, 3, 8, 5 }, 4, "SPARC" },
        { { 4, 1, 9 }, 3, "Deflate64" }, { { 4, 0xf7, 0x11, 1 }, 4, "Zstandard" }, { { 0xb }, 1, "RISC-V" },
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) { if (id_is(k, names[i].id, names[i].n)) { return names[i].name; } }
    return "an unknown";
}

/* checks a folder can be unpacked here; fills msg and returns UA_* */
static int folder_ok(const Folder *f, UaJob *job)
{
    for (int i = 0; i < f->ncoders; i++)
    {
        const Coder *k = &f->c[i];
        if (id_is(k, ID_AES, 4)) { snprintf(job->msg, sizeof job->msg, "Password-protected archive"); return UA_PASSWORD; }
        if (k->nin != 1 || k->nout != 1 || (!is_filter(k) && !is_decoder(k)))
        {
            snprintf(job->msg, sizeof job->msg, "Uses %s compression, which ROM Tools can't unpack", coder_name(k));
            return UA_UNSUPPORTED;
        }
    }
    if (f->ncoders < 1 || f->npacked != 1 || f->packed[0] >= f->ncoders) { snprintf(job->msg, sizeof job->msg, "Unsupported 7z layout"); return UA_UNSUPPORTED; }
    return UA_OK;
}

/* unpacks one folder into `out` */
static int unpack_folder(UaSet *set, const Streams *s, uint64_t fi, Sink *out, UaJob *job)
{
    const Folder *f = &s->folders[fi];
    int rc = folder_ok(f, job);
    if (rc) { return rc; }
    /* order the coders: from the one reading the packed stream to the one giving the output */
    int order[8], n = 0, cur = f->packed[0];
    while (n < f->ncoders)
    {
        order[n++] = cur;
        int next = -1;
        for (int j = 0; j < f->nbind; j++) { if (f->bout[j] == cur) { next = f->bin[j]; } }
        if (next < 0) { break; }
        for (int j = 0; j < n; j++) { if (order[j] == next) { next = -2; } }
        if (next < 0 || next >= f->ncoders) { snprintf(job->msg, sizeof job->msg, "The archive is damaged"); return UA_ERR; }
        cur = next;
    }
    uint64_t off = 32 + s->packpos;
    for (int i = 0; i < f->first_pack; i++) { off += s->packsize[i]; }
    UaPiece pc = { (long long)off, (long long)s->packsize[f->first_pack] };
    UaIn in;
    ua_in_init(&in, set, &pc, 1);
    Filter filters[8];
    memset(filters, 0, sizeof filters);
    Sink *sink = out;
    for (int i = n - 1; i >= 0; i--)
    {
        const Coder *k = &f->c[order[i]];
        if (!is_filter(k)) { continue; }
        Filter *fl = &filters[i];
        memset(fl, 0, sizeof *fl);
        fl->base.write = filter_write; fl->base.finish = filter_finish; fl->next = sink;
        fl->kind = id_is(k, ID_X86, 4) ? F_X86 : id_is(k, ID_ARM, 4) ? F_ARM : F_DELTA;
        fl->dist = (k->nprops >= 1 ? k->props[0] : 0) + 1u;
        fl->cap = 1 << 16;
        fl->buf = malloc(fl->cap);
        sink = &fl->base;
    }
    const Coder *first = &f->c[order[0]];
    uint64_t usz = f->usize[order[0]];
    if (is_filter(first)) { rc = run_copy(&in, s->packsize[f->first_pack], sink, job->stop); }
    else if (id_is(first, ID_LZMA, 3)) { rc = run_lzma(&in, first->props, first->nprops, usz, sink, job->stop); }
    else if (id_is(first, ID_LZMA2, 1)) { rc = run_lzma2(&in, first->props, first->nprops, usz, sink, job->stop); }
    else if (id_is(first, ID_DEFLATE, 3)) { rc = run_deflate(&in, usz, sink, job->stop); }
    else { rc = run_copy(&in, usz, sink, job->stop); }
    if (rc == UA_OK && sink->finish) { rc = sink->finish(sink); }
    for (int i = 0; i < n; i++) { if (is_filter(&f->c[order[i]])) { free(filters[i].buf); } }
    ua_in_free(&in);
    if (rc == UA_ERR && !job->msg[0]) { snprintf(job->msg, sizeof job->msg, "The archive is damaged or a part is missing"); }
    return rc;
}

/* sink that collects into memory (for compressed headers) */
typedef struct { Sink base; uint8_t *p; size_t n, cap; } MemSink;
static int mem_write(Sink *s, const uint8_t *p, size_t n)
{
    MemSink *m = (MemSink *)s;
    if (m->n + n > (256u << 20)) { return UA_ERR; }
    if (m->n + n > m->cap) { m->cap = (m->n + n) * 2 + 4096; m->p = realloc(m->p, m->cap); if (!m->p) { return UA_ERR; } }
    memcpy(m->p + m->n, p, n);
    m->n += n;
    return UA_OK;
}

typedef struct { Entry *e; uint64_t n; Streams st; uint8_t *hdr; } Archive;

static void archive_free(Archive *a)
{
    for (uint64_t i = 0; i < a->n; i++) { free(a->e[i].name); }
    free(a->e); streams_free(&a->st); free(a->hdr);
    memset(a, 0, sizeof *a);
}

static int read_files(Cur *c, Archive *a)
{
    uint64_t n = rnum(c);
    if (too_many(c, n / 4)) { return UA_ERR; }
    a->n = n;
    a->e = calloc(n + 1, sizeof(Entry));
    bool *empty = calloc(n + 1, 1), *emptyfile = calloc(n + 1, 1), *anti = calloc(n + 1, 1);
    uint64_t nempty = 0;
    for (;;)
    {
        int t = (int)rnum(c);
        if (c->bad) { break; }
        if (t == kEnd) { break; }
        uint64_t size = rnum(c);
        if (size > (uint64_t)(c->e - c->p)) { c->bad = true; break; }
        Cur sub = { c->p, c->p + size, false };
        c->p += size;
        if (t == kEmptyStream) { rbits(&sub, empty, n); nempty = 0; for (uint64_t i = 0; i < n; i++) { nempty += empty[i]; } }
        else if (t == kEmptyFile) { bool *tmp = calloc(nempty + 1, 1); rbits(&sub, tmp, nempty); uint64_t k = 0; for (uint64_t i = 0; i < n; i++) { if (empty[i]) { emptyfile[i] = tmp[k++]; } } free(tmp); }
        else if (t == kAnti) { bool *tmp = calloc(nempty + 1, 1); rbits(&sub, tmp, nempty); uint64_t k = 0; for (uint64_t i = 0; i < n; i++) { if (empty[i]) { anti[i] = tmp[k++]; } } free(tmp); }
        else if (t == kName)
        {
            if (rb(&sub) != 0) { continue; }
            for (uint64_t i = 0; i < n; i++)
            {
                const uint8_t *st = sub.p;
                while (sub.p + 1 < sub.e && (sub.p[0] || sub.p[1])) { sub.p += 2; }
                size_t chars = (size_t)(sub.p - st) / 2;
                uint16_t *w = malloc((chars + 1) * 2);
                for (size_t j = 0; j < chars; j++) { w[j] = (uint16_t)(st[2 * j] | (st[2 * j + 1] << 8)); }
                w[chars] = 0;
                a->e[i].name = malloc(chars * 4 + 1);
                ua_utf16_to_utf8(w, chars, a->e[i].name, chars * 4 + 1);
                free(w);
                sub.p += 2;
            }
        }
    }
    uint64_t k = 0;
    for (uint64_t i = 0; i < n; i++)
    {
        Entry *e = &a->e[i];
        if (!e->name) { char tmp[32]; snprintf(tmp, sizeof tmp, "file%llu", (unsigned long long)i); e->name = malloc(strlen(tmp) + 1); memcpy(e->name, tmp, strlen(tmp) + 1); }
        e->has_stream = !empty[i];
        e->dir = empty[i] && !emptyfile[i] && !anti[i];
        if (anti[i]) { e->dir = false; e->has_stream = false; }
        if (e->has_stream)
        {
            if (k >= a->st.nsubs) { c->bad = true; break; }
            e->size = a->st.subsize[k]; e->crc_def = a->st.subcrc_def[k]; e->crc = a->st.subcrc[k];
            k++;
        }
    }
    free(empty); free(emptyfile); free(anti);
    return c->bad ? UA_ERR : UA_OK;
}

static int open_archive(UaSet *set, Archive *a, UaJob *job)
{
    memset(a, 0, sizeof *a);
    uint8_t sh[32];
    if (ua_set_read(set, 0, sh, 32) != 32) { return UA_ERR; }
    Cur hc = { sh + 12, sh + 32, false };
    uint64_t off = 0, size = 0;
    for (int i = 0; i < 8; i++) { off |= (uint64_t)rb(&hc) << (8 * i); }
    for (int i = 0; i < 8; i++) { size |= (uint64_t)rb(&hc) << (8 * i); }
    uint32_t crc = ru32(&hc);
    if (off + 32 + size > (uint64_t)set->total)
    {
        snprintf(job->msg, sizeof job->msg, set->n > 1 ? "A part of this archive is missing" : "The archive is incomplete");
        return UA_MISSING;
    }
    if (size == 0 || size > (256u << 20)) { snprintf(job->msg, sizeof job->msg, "The archive is damaged"); return UA_ERR; }
    uint8_t *h = malloc((size_t)size);
    if (!h || ua_set_read(set, (long long)(32 + off), h, (long long)size) != (long long)size || ua_crc32(0, h, (size_t)size) != crc)
    {
        free(h);
        snprintf(job->msg, sizeof job->msg, "The archive is damaged or incomplete");
        return UA_ERR;
    }
    for (int round = 0; round < 4; round++)
    {
        Cur c = { h, h + size, false };
        int t = rb(&c);
        if (t == kEncodedHeader)
        {
            Streams s;
            if (!read_streams(&c, &s) || s.nfolders < 1) { streams_free(&s); free(h); snprintf(job->msg, sizeof job->msg, "The archive is damaged"); return UA_ERR; }
            MemSink m;
            memset(&m, 0, sizeof m);
            m.base.write = mem_write;
            int rc = unpack_folder(set, &s, 0, &m.base, job);
            if (rc == UA_OK && s.folders[0].crc_def && ua_crc32(0, m.p, m.n) != s.folders[0].crc) { rc = UA_ERR; snprintf(job->msg, sizeof job->msg, "The archive is damaged"); }
            streams_free(&s);
            free(h);
            if (rc) { free(m.p); return rc; }
            h = m.p; size = m.n;
            continue;
        }
        if (t != kHeader) { free(h); snprintf(job->msg, sizeof job->msg, "The archive is damaged"); return UA_ERR; }
        a->hdr = h;
        for (;;)
        {
            int u = (int)rnum(&c);
            if (c.bad) { break; }
            if (u == kEnd) { break; }
            if (u == kArchiveProperties) { for (;;) { uint64_t pt = rnum(&c); if (!pt || c.bad) { break; } uint64_t ps = rnum(&c); c.p += ps; } }
            else if (u == kAdditionalStreamsInfo) { Streams tmp; read_streams(&c, &tmp); streams_free(&tmp); }
            else if (u == kMainStreamsInfo) { if (!read_streams(&c, &a->st)) { c.bad = true; } }
            else if (u == kFilesInfo) { if (read_files(&c, a)) { c.bad = true; } break; }
            else { c.bad = true; }
        }
        if (c.bad) { archive_free(a); snprintf(job->msg, sizeof job->msg, "The archive is damaged"); return UA_ERR; }
        return UA_OK;
    }
    free(h);
    return UA_ERR;
}

int ua_7z_list(UaSet *s, UaJob *job)
{
    Archive a;
    int rc = open_archive(s, &a, job);
    if (rc) { return rc; }
    for (uint64_t i = 0; i < a.st.nfolders && rc == UA_OK; i++) { rc = folder_ok(&a.st.folders[i], job); }
    for (uint64_t i = 0; i < a.n && rc == UA_OK; i++) { if (job->on_name) { job->on_name(job->ctx, a.e[i].name, (long long)a.e[i].size, a.e[i].dir); } }
    archive_free(&a);
    return rc;
}

/* sink that splits a folder's output into its files */
typedef struct { Sink base; Archive *a; uint64_t next; UaOut out; bool open; int err; UaJob *job; } Split;

static int split_open_next(Split *s)
{
    while (s->next < s->a->n && !s->a->e[s->next].has_stream) { s->next++; }
    if (s->next >= s->a->n) { return UA_ERR; }
    Entry *e = &s->a->e[s->next];
    int r = ua_out_open(&s->out, e->name, (long long)e->size);
    if (r) { return r; }
    s->open = true;
    return UA_OK;
}

static int split_close(Split *s)
{
    Entry *e = &s->a->e[s->next];
    int r = ua_out_close(&s->out, e->crc_def, e->crc);
    s->open = false;
    s->next++;
    return r;
}

static int split_write(Sink *sk, const uint8_t *p, size_t n)
{
    Split *s = (Split *)sk;
    while (n)
    {
        if (!s->open)
        {
            int r = split_open_next(s);
            if (r) { return r; }
        }
        size_t k = s->out.left < (long long)n ? (size_t)s->out.left : n;
        if (k) { int r = ua_out_write(&s->out, p, k); if (r) { return r; } p += k; n -= k; }
        if (s->out.left == 0) { int r = split_close(s); if (r) { return r; } }
    }
    return UA_OK;
}

int ua_7z_extract(UaSet *set, const char *outdir, UaJob *job)
{
    Archive a;
    int rc = open_archive(set, &a, job);
    if (rc) { return rc; }
    for (uint64_t i = 0; i < a.st.nfolders && rc == UA_OK; i++) { rc = folder_ok(&a.st.folders[i], job); }
    /* folders and empty files first */
    for (uint64_t i = 0; i < a.n && rc == UA_OK; i++)
    {
        Entry *e = &a.e[i];
        if (e->has_stream) { continue; }
        char p[MAXPATH_UA];
        if (!ua_safe_path(outdir, e->name, p, sizeof p)) { continue; }
        if (e->dir) { if (!job->peek_name) { ua_mkdirs(p); } continue; }
        UaOut o = { outdir, job, -1 };
        rc = ua_out_open(&o, e->name, 0);
        if (rc == UA_OK) { rc = ua_out_close(&o, false, 0); }
    }
    Split sp;
    memset(&sp, 0, sizeof sp);
    sp.base.write = split_write; sp.a = &a; sp.job = job;
    sp.out.outdir = outdir; sp.out.job = job; sp.out.fd = -1;
    for (uint64_t fi = 0; fi < a.st.nfolders && rc == UA_OK; fi++)
    {
        /* a folder whose files are all empty still has to be consumed; zero-size streams open and close here */
        rc = unpack_folder(set, &a.st, fi, &sp.base, job);
        while (rc == UA_OK && !sp.open)
        {
            /* close out any zero-length streams that end this folder */
            uint64_t k = sp.next;
            while (k < a.n && !a.e[k].has_stream) { k++; }
            if (k >= a.n || a.e[k].size != 0) { break; }
            if ((rc = split_open_next(&sp)) == UA_OK) { rc = split_close(&sp); }
        }
        if (rc == UA_OK && sp.open) { rc = UA_ERR; snprintf(job->msg, sizeof job->msg, "The archive is damaged"); }
    }
    if (sp.open) { ua_out_close(&sp.out, false, 0); }
    archive_free(&a);
    return rc;
}
