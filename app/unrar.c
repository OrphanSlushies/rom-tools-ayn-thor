/* unrar.c: .rar unpacking for RAR5 archives and RAR 2.9-4.x archives (the "RAR4" format).
   Multi-part sets (.partN.rar and .rar/.r00), solid archives, stored and compressed files, and the
   standard filters are handled. Not handled: passwords, RAR4's PPMd text mode, and very old RAR 1.5/2.0
   archives. Every file's checksum is verified, so a problem stops with an error and never leaves a
   damaged file behind. Written from the RAR format descriptions (this is not unrar code). */
#include "unarc.h"

/* ================================================================ bit reader */
typedef struct { UaIn *in; uint64_t acc; int nb; uint64_t used; int pad; } Bits;

static void bits_init(Bits *b, UaIn *in) { memset(b, 0, sizeof *b); b->in = in; }
static inline void bfill(Bits *b)
{
    while (b->nb <= 56)
    {
        int c;
        if (b->in->bpos < b->in->blen || ua_in_fill(b->in)) { c = b->in->buf[b->in->bpos++]; }
        else { c = 0; b->pad++; }
        b->acc |= (uint64_t)c << (56 - b->nb);
        b->nb += 8;
    }
}
static inline uint32_t gb16(Bits *b) { if (b->nb < 16) { bfill(b); } return (uint32_t)(b->acc >> 48); }
static inline uint32_t gb32(Bits *b) { if (b->nb < 32) { bfill(b); } return (uint32_t)(b->acc >> 32); }
static inline void ab(Bits *b, int n) { if (b->nb < n) { bfill(b); } b->acc <<= n; b->nb -= n; b->used += (uint64_t)n; }
static inline void balign(Bits *b) { int r = (int)(b->used & 7); if (r) { ab(b, 8 - r); } }
static inline bool bover(Bits *b) { return b->pad > 8 && b->used > (uint64_t)(b->in->total_read) * 8; }

/* small reader over a byte array (RAR4 filter code) */
typedef struct { const uint8_t *p; size_t n; size_t bit; } MemBits;
static uint32_t mb16(MemBits *m)
{
    size_t i = m->bit >> 3;
    uint32_t v = 0;
    for (int k = 0; k < 3; k++) { v = (v << 8) | (i + k < m->n ? m->p[i + k] : 0); }
    return (v >> (8 - (m->bit & 7))) & 0xffff;
}
static void mbadd(MemBits *m, int n) { m->bit += (size_t)n; }

/* ================================================================ Huffman (canonical, up to 15 bits) */
#define QB 10
typedef struct { uint32_t len[16], pos[16]; uint16_t num[512]; uint32_t max; uint8_t ql[1 << QB]; uint16_t qn[1 << QB]; } Huff;

static void huff_build(Huff *h, const uint8_t *L, uint32_t n)
{
    uint32_t cnt[16] = { 0 };
    for (uint32_t i = 0; i < n; i++) { cnt[L[i] & 15]++; }
    cnt[0] = 0;
    memset(h->num, 0, sizeof h->num);
    h->len[0] = 0; h->pos[0] = 0;
    uint32_t upper = 0;
    for (int i = 1; i < 16; i++)
    {
        upper += cnt[i];
        uint32_t left = upper << (16 - i);
        upper *= 2;
        h->len[i] = left;
        h->pos[i] = h->pos[i - 1] + cnt[i - 1];
    }
    uint32_t cp[16];
    memcpy(cp, h->pos, sizeof cp);
    for (uint32_t i = 0; i < n; i++) { int l = L[i] & 15; if (l && cp[l] < 512) { h->num[cp[l]++] = (uint16_t)i; } }
    h->max = n;
    for (uint32_t code = 0; code < (1u << QB); code++)
    {
        uint32_t bf = code << (16 - QB);
        int bl = 1;
        while (bl < 16 && bf >= h->len[bl]) { bl++; }
        h->ql[code] = (uint8_t)bl;
        uint32_t dist = (bf - h->len[bl - 1]) >> (16 - bl);
        uint32_t p = h->pos[bl < 16 ? bl : 15] + dist;
        h->qn[code] = p < n && p < 512 ? h->num[p] : 0;
    }
}

static inline uint32_t huff_dec(Bits *b, const Huff *h)
{
    uint32_t bf = gb16(b) & 0xfffe;
    if (bf < h->len[QB]) { uint32_t c = bf >> (16 - QB); ab(b, h->ql[c]); return h->qn[c]; }
    int bits = 15;
    for (int i = QB + 1; i < 15; i++) { if (bf < h->len[i]) { bits = i; break; } }
    ab(b, bits);
    uint32_t dist = (bf - h->len[bits - 1]) >> (16 - bits);
    uint32_t p = h->pos[bits] + dist;
    if (p >= h->max || p >= 512) { p = 0; }
    return h->num[p];
}

/* ================================================================ shared LZ window + filters */
enum { FT_DELTA, FT_E8, FT_E8E9, FT_ARM, FT_RGB, FT_AUDIO };
typedef struct { uint64_t start; uint32_t len; int type; uint32_t ch, r1; bool chained_ok; } Flt;

typedef struct {
    uint8_t *win; size_t wsize, wmask;
    uint64_t upos, wrpos, file_start, file_end;
    Flt flt[8192]; int nflt;
    uint8_t *fbuf; size_t fcap;
    UaOut *out; UaJob *job;
    bool rar5;
    /* RAR5 */
    Huff LD, DD, LDD, RD, BD;
    bool tables;
    uint32_t od[4]; uint32_t lastlen;
    uint64_t bstart, bsize; int bbits; bool blast, btable;
    /* RAR4 */
    Huff L3, D3, LD3, R3, B3;
    uint8_t old[404];
    uint32_t od3[4], lastlen3, prevlow, lowrep;
    bool tables3;
    int nfdef; int ftype3[1024]; uint32_t oldflen[1024]; int lastfilt;
} Rar;

static int win_alloc(Rar *r, uint64_t dict)
{
    uint64_t w = 1ull << 24;   /* 16 MB minimum: room for the largest filter blocks */
    while (w < dict) { w <<= 1; }
    if (w > (1ull << 32)) { snprintf(r->job->msg, sizeof r->job->msg, "Dictionary too large to unpack on this device"); return UA_UNSUPPORTED; }
    if (r->win && r->wsize >= w) { return UA_OK; }
    uint8_t *nw = calloc(1, (size_t)w);
    if (!nw) { snprintf(r->job->msg, sizeof r->job->msg, "Not enough memory to unpack this archive"); return UA_ERR; }
    if (r->win)
    {
        /* keep the history (solid archives) when the window grows */
        for (uint64_t i = r->upos > r->wsize ? r->upos - r->wsize : 0; i < r->upos; i++) { nw[i & (w - 1)] = r->win[i & r->wmask]; }
        free(r->win);
    }
    r->win = nw; r->wsize = (size_t)w; r->wmask = (size_t)w - 1;
    return UA_OK;
}

/* writes window bytes [a, b) that belong to the current file */
static int emit(Rar *r, uint64_t a, uint64_t b, const uint8_t *data)
{
    if (a < r->file_start) { if (data) { data += r->file_start - a; } a = r->file_start; }
    if (b > r->file_end) { b = r->file_end; }
    while (a < b)
    {
        size_t n;
        const uint8_t *p;
        if (data) { p = data; n = (size_t)(b - a); }
        else
        {
            size_t i = (size_t)(a & r->wmask);
            n = r->wsize - i;
            if (n > b - a) { n = (size_t)(b - a); }
            p = r->win + i;
        }
        int rc = ua_out_write(r->out, p, n);
        if (rc) { return rc; }
        a += n;
        if (data) { data += n; }
    }
    return UA_OK;
}

static uint32_t rd4(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr4(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* runs a filter on src (len bytes) and returns the filtered data (may be src itself) */
static uint8_t *apply(Rar *r, Flt *f, uint8_t *src, uint32_t len, uint64_t file_off)
{
    uint32_t off = (uint32_t)file_off;
    switch (f->type)
    {
    case FT_E8: case FT_E8E9:
    {
        uint8_t cmp2 = f->type == FT_E8E9 ? 0xe9 : 0xe8;
        const uint32_t FS = 0x1000000;
        if (len < 4) { return src; }
        for (uint32_t cur = 0; cur + 4 < len + (r->rar5 ? 0 : 0);)
        {
            if (!r->rar5 && cur >= len - 4) { break; }
            uint8_t c = src[cur++];
            if (c == 0xe8 || c == cmp2)
            {
                uint32_t o = r->rar5 ? (cur + off) % FS : cur + off;
                uint32_t addr = rd4(src + cur);
                if (addr & 0x80000000u) { if (((addr + o) & 0x80000000u) == 0) { wr4(src + cur, addr + FS); } }
                else if (((addr - FS) & 0x80000000u) != 0) { wr4(src + cur, addr - o); }
                cur += 4;
            }
        }
        return src;
    }
    case FT_ARM:
        for (uint32_t cur = 0; cur + 3 < len; cur += 4)
        {
            uint8_t *d = src + cur;
            if (d[3] == 0xeb)
            {
                uint32_t o = d[0] + ((uint32_t)d[1] << 8) + ((uint32_t)d[2] << 16);
                o -= (off + cur) / 4;
                d[0] = (uint8_t)o; d[1] = (uint8_t)(o >> 8); d[2] = (uint8_t)(o >> 16);
            }
        }
        return src;
    case FT_DELTA:
    {
        uint8_t *dst = src + len;
        uint32_t sp = 0;
        for (uint32_t c = 0; c < f->ch; c++)
        {
            uint8_t prev = 0;
            for (uint32_t d = c; d < len; d += f->ch) { dst[d] = prev = (uint8_t)(prev - src[sp++]); }
        }
        return dst;
    }
    case FT_RGB:
    {
        uint32_t width = f->ch - 3, posr = f->r1;
        uint8_t *dst = src + len, *s = src;
        if (len < 3 || width > len || posr > 2) { return NULL; }
        for (uint32_t c = 0; c < 3; c++)
        {
            uint32_t prev = 0;
            for (uint32_t i = c; i < len; i += 3)
            {
                uint32_t pred;
                if (i >= width + 3)
                {
                    uint8_t *up = dst + i - width;
                    uint32_t u = up[0], ul = *(up - 3);
                    pred = prev + u - ul;
                    int pa = (int)(pred - prev), pb = (int)(pred - u), pc = (int)(pred - ul);
                    pa = pa < 0 ? -pa : pa; pb = pb < 0 ? -pb : pb; pc = pc < 0 ? -pc : pc;
                    if (pa <= pb && pa <= pc) { pred = prev; } else if (pb <= pc) { pred = u; } else { pred = ul; }
                }
                else { pred = prev; }
                dst[i] = (uint8_t)(prev = (uint8_t)(pred - *s++));
            }
        }
        for (uint32_t i = posr; i + 2 < len; i += 3) { uint8_t g = dst[i + 1]; dst[i] = (uint8_t)(dst[i] + g); dst[i + 2] = (uint8_t)(dst[i + 2] + g); }
        return dst;
    }
    case FT_AUDIO:
    {
        uint8_t *dst = src + len, *s = src;
        for (uint32_t c = 0; c < f->ch; c++)
        {
            uint32_t prev = 0, prevd = 0, dif[7] = { 0 };
            int d1 = 0, d2 = 0, d3, k1 = 0, k2 = 0, k3 = 0;
            for (uint32_t i = c, bc = 0; i < len; i += f->ch, bc++)
            {
                d3 = d2; d2 = (int)prevd - d1; d1 = (int)prevd;
                uint32_t pred = 8 * prev + (uint32_t)(k1 * d1 + k2 * d2 + k3 * d3);
                pred = (pred >> 3) & 0xff;
                uint32_t cur = *s++;
                pred -= cur;
                dst[i] = (uint8_t)pred;
                prevd = (uint32_t)(int8_t)(pred - prev);
                prev = pred & 0xff;
                int D = (int8_t)cur;
                D <<= 3;
#define AB(x) ((uint32_t)((x) < 0 ? -(x) : (x)))
                dif[0] += AB(D); dif[1] += AB(D - d1); dif[2] += AB(D + d1); dif[3] += AB(D - d2); dif[4] += AB(D + d2); dif[5] += AB(D - d3); dif[6] += AB(D + d3);
                if ((bc & 0x1f) == 0)
                {
                    uint32_t mind = dif[0], nm = 0;
                    dif[0] = 0;
                    for (uint32_t j = 1; j < 7; j++) { if (dif[j] < mind) { mind = dif[j]; nm = j; } dif[j] = 0; }
                    switch (nm)
                    {
                    case 1: if (k1 >= -16) { k1--; } break;
                    case 2: if (k1 < 16) { k1++; } break;
                    case 3: if (k2 >= -16) { k2--; } break;
                    case 4: if (k2 < 16) { k2++; } break;
                    case 5: if (k3 >= -16) { k3--; } break;
                    case 6: if (k3 < 16) { k3++; } break;
                    }
                }
            }
        }
        return dst;
    }
    }
    return NULL;
}

/* writes everything decoded so far, running filters whose block is complete */
static int flush(Rar *r)
{
    while (r->wrpos < r->upos)
    {
        Flt *f = r->nflt ? &r->flt[0] : NULL;
        if (f && f->start < r->wrpos)
        {
            /* a filter that starts in already-written data is invalid: drop it */
            memmove(r->flt, r->flt + 1, sizeof(Flt) * (size_t)(--r->nflt));
            continue;
        }
        if (f && f->start < r->upos)
        {
            if (r->wrpos < f->start) { int rc = emit(r, r->wrpos, f->start, NULL); if (rc) { return rc; } r->wrpos = f->start; }
            if (r->upos < f->start + f->len) { return UA_OK; }   /* wait for the whole block */
            size_t need = (size_t)f->len * 2 + 16;
            if (need > r->fcap) { free(r->fbuf); r->fbuf = malloc(need); r->fcap = need; if (!r->fbuf) { return UA_ERR; } }
            for (uint32_t i = 0; i < f->len; i++) { r->fbuf[i] = r->win[(f->start + i) & r->wmask]; }
            uint8_t *res = apply(r, f, r->fbuf, f->len, f->start - r->file_start);
            if (!res) { snprintf(r->job->msg, sizeof r->job->msg, "The archive is damaged (bad filter)"); return UA_ERR; }
            uint64_t start = f->start;
            uint32_t len = f->len;
            memmove(r->flt, r->flt + 1, sizeof(Flt) * (size_t)(--r->nflt));
            /* RAR4: further filters on the same block run on the result */
            while (!r->rar5 && r->nflt && r->flt[0].start == start && r->flt[0].len == len)
            {
                if (res != r->fbuf) { memmove(r->fbuf, res, len); }
                res = apply(r, &r->flt[0], r->fbuf, len, start - r->file_start);
                if (!res) { return UA_ERR; }
                memmove(r->flt, r->flt + 1, sizeof(Flt) * (size_t)(--r->nflt));
            }
            int rc = emit(r, start, start + len, res);
            if (rc) { return rc; }
            r->wrpos = start + len;
            continue;
        }
        int rc = emit(r, r->wrpos, r->upos, NULL);
        if (rc) { return rc; }
        r->wrpos = r->upos;
    }
    return UA_OK;
}

static inline void copy_str(Rar *r, uint32_t len, uint32_t dist)
{
    uint64_t src = r->upos - dist;
    while (len--) { r->win[r->upos & r->wmask] = r->win[src & r->wmask]; r->upos++; src++; }
}

static bool add_filter(Rar *r, Flt *f)
{
    if (r->nflt >= (int)(sizeof r->flt / sizeof r->flt[0])) { return false; }
    r->flt[r->nflt++] = *f;
    return true;
}

/* ================================================================ RAR5 */
static bool r5_block_header(Rar *r, Bits *b)
{
    balign(b);
    uint32_t flags = gb16(b) >> 8; ab(b, 8);
    uint32_t bc = ((flags >> 3) & 3) + 1;
    if (bc == 4) { return false; }
    uint32_t cs = gb16(b) >> 8; ab(b, 8);
    uint32_t size = 0;
    for (uint32_t i = 0; i < bc; i++) { size += (gb16(b) >> 8) << (i * 8); ab(b, 8); }
    if (((0x5a ^ flags ^ size ^ (size >> 8) ^ (size >> 16)) & 0xff) != cs) { return false; }
    r->bstart = b->used / 8; r->bsize = size; r->bbits = (int)(flags & 7) + 1;
    r->blast = (flags & 0x40) != 0; r->btable = (flags & 0x80) != 0;
    return true;
}

#define NC5 306
#define DC5 64
#define LDC5 16
#define RC5 44
static bool r5_tables(Rar *r, Bits *b)
{
    if (!r->btable) { return true; }
    uint8_t bl[20];
    for (int i = 0; i < 20; i++)
    {
        uint32_t l = gb16(b) >> 12; ab(b, 4);
        if (l == 15)
        {
            uint32_t z = gb16(b) >> 12; ab(b, 4);
            if (z == 0) { bl[i] = 15; }
            else { z += 2; while (z-- > 0 && i < 20) { bl[i++] = 0; } i--; }
        }
        else { bl[i] = (uint8_t)l; }
    }
    huff_build(&r->BD, bl, 20);
    uint8_t t[NC5 + DC5 + LDC5 + RC5];
    const int TS = NC5 + DC5 + LDC5 + RC5;
    for (int i = 0; i < TS;)
    {
        if (bover(b)) { return false; }
        uint32_t n = huff_dec(b, &r->BD);
        if (n < 16) { t[i++] = (uint8_t)n; }
        else if (n < 18)
        {
            uint32_t c;
            if (n == 16) { c = (gb16(b) >> 13) + 3; ab(b, 3); } else { c = (gb16(b) >> 9) + 11; ab(b, 7); }
            if (i == 0) { return false; }
            while (c-- > 0 && i < TS) { t[i] = t[i - 1]; i++; }
        }
        else
        {
            uint32_t c;
            if (n == 18) { c = (gb16(b) >> 13) + 3; ab(b, 3); } else { c = (gb16(b) >> 9) + 11; ab(b, 7); }
            while (c-- > 0 && i < TS) { t[i++] = 0; }
        }
    }
    huff_build(&r->LD, t, NC5);
    huff_build(&r->DD, t + NC5, DC5);
    huff_build(&r->LDD, t + NC5 + DC5, LDC5);
    huff_build(&r->RD, t + NC5 + DC5 + LDC5, RC5);
    r->tables = true;
    return true;
}

static uint32_t r5_len(Bits *b, uint32_t slot)
{
    uint32_t lb, len = 2;
    if (slot < 8) { lb = 0; len += slot; }
    else { lb = slot / 4 - 1; len += (4 | (slot & 3)) << lb; }
    if (lb) { len += gb16(b) >> (16 - lb); ab(b, (int)lb); }
    return len;
}

static uint32_t r5_fdata(Bits *b)
{
    uint32_t n = (gb16(b) >> 14) + 1; ab(b, 2);
    uint32_t d = 0;
    for (uint32_t i = 0; i < n; i++) { d += (gb16(b) >> 8) << (i * 8); ab(b, 8); }
    return d;
}

static int r5_file(Rar *r, UaIn *in, bool solid)
{
    Bits b;
    bits_init(&b, in);
    if (!solid) { r->tables = false; memset(r->od, 0, sizeof r->od); r->lastlen = 0; r->nflt = 0; }
    if (!r5_block_header(r, &b) || !r5_tables(r, &b) || !r->tables) { snprintf(r->job->msg, sizeof r->job->msg, "The archive is damaged"); return UA_ERR; }
    uint64_t checked = 0;
    while (r->upos < r->file_end)
    {
        uint64_t pos = b.used / 8;
        if (pos > r->bstart + r->bsize - 1 || (pos == r->bstart + r->bsize - 1 && (int)(b.used & 7) >= r->bbits))
        {
            if (r->blast) { break; }
            if (!r5_block_header(r, &b) || !r5_tables(r, &b)) { snprintf(r->job->msg, sizeof r->job->msg, "The archive is damaged"); return UA_ERR; }
            continue;
        }
        if (r->upos - r->wrpos > r->wsize / 2) { int rc = flush(r); if (rc) { return rc; } }
        if (r->upos - checked > (1 << 22)) { checked = r->upos; if (bover(&b)) { snprintf(r->job->msg, sizeof r->job->msg, "The archive ended early (a part may be missing)"); return UA_ERR; } }
        uint32_t s = huff_dec(&b, &r->LD);
        if (s < 256) { r->win[r->upos & r->wmask] = (uint8_t)s; r->upos++; continue; }
        if (s >= 262)
        {
            uint32_t len = r5_len(&b, s - 262);
            uint32_t db, dist = 1, ds = huff_dec(&b, &r->DD);
            if (ds < 4) { db = 0; dist += ds; }
            else { db = ds / 2 - 1; dist += (2 | (ds & 1)) << db; }
            if (db > 0)
            {
                if (db >= 4)
                {
                    if (db > 4) { dist += ((gb32(&b) >> (36 - db)) << 4); ab(&b, (int)db - 4); }
                    dist += huff_dec(&b, &r->LDD);
                }
                else { dist += gb32(&b) >> (32 - db); ab(&b, (int)db); }
            }
            if (dist > 0x100) { len++; if (dist > 0x2000) { len++; if (dist > 0x40000) { len++; } } }
            r->od[3] = r->od[2]; r->od[2] = r->od[1]; r->od[1] = r->od[0]; r->od[0] = dist;
            r->lastlen = len;
            copy_str(r, len, dist);
            continue;
        }
        if (s == 256)
        {
            Flt f;
            memset(&f, 0, sizeof f);
            uint32_t bs = r5_fdata(&b), bl = r5_fdata(&b);
            uint32_t type = gb16(&b) >> 13; ab(&b, 3);
            f.start = r->upos + bs; f.len = bl;
            if (type == 0) { f.type = FT_DELTA; f.ch = (gb16(&b) >> 11) + 1; ab(&b, 5); }
            else if (type == 1) { f.type = FT_E8; }
            else if (type == 2) { f.type = FT_E8E9; }
            else if (type == 3) { f.type = FT_ARM; }
            else { snprintf(r->job->msg, sizeof r->job->msg, "The archive uses an unknown filter"); return UA_UNSUPPORTED; }
            if (bl <= 0x400000 && !add_filter(r, &f)) { return UA_ERR; }
            continue;
        }
        if (s == 257) { if (r->lastlen) { copy_str(r, r->lastlen, r->od[0]); } continue; }
        uint32_t dn = s - 258, dist = r->od[dn];
        for (uint32_t i = dn; i > 0; i--) { r->od[i] = r->od[i - 1]; }
        r->od[0] = dist;
        uint32_t len = r5_len(&b, huff_dec(&b, &r->RD));
        r->lastlen = len;
        copy_str(r, len, dist);
    }
    if (r->upos > r->file_end) { r->upos = r->file_end; }
    return flush(r);
}

/* ================================================================ RAR 2.9 - 4.x (LZ mode) */
#define NC3 299
#define DC3 60
#define LDC3 17
#define RC3 28
static const uint8_t LDEC[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224 };
static const uint8_t LBITS[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5 };
static const uint8_t SDDEC[] = { 0, 4, 8, 16, 32, 64, 128, 192 };
static const uint8_t SDBITS[] = { 2, 2, 3, 4, 5, 6, 6, 6 };
static uint32_t DDEC3[DC3]; static uint8_t DBITS3[DC3];

static void r3_init_tables(void)
{
    static const int counts[] = { 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 14, 0, 12 };
    uint32_t dist = 0; int slot = 0;
    for (int i = 0; i < (int)(sizeof counts / sizeof counts[0]); i++)
    {
        for (int j = 0; j < counts[i] && slot < DC3; j++, slot++, dist += 1u << i) { DDEC3[slot] = dist; DBITS3[slot] = (uint8_t)i; }
    }
}

static int r3_tables(Rar *r, Bits *b)
{
    balign(b);
    uint32_t bf = gb16(b);
    if (bf & 0x8000) { snprintf(r->job->msg, sizeof r->job->msg, "Uses RAR's PPMd text compression, which ROM Tools can't unpack"); return UA_UNSUPPORTED; }
    r->prevlow = 0; r->lowrep = 0;
    if (!(bf & 0x4000)) { memset(r->old, 0, sizeof r->old); }
    ab(b, 2);
    uint8_t bl[20];
    for (int i = 0; i < 20; i++)
    {
        uint32_t l = gb16(b) >> 12; ab(b, 4);
        if (l == 15)
        {
            uint32_t z = gb16(b) >> 12; ab(b, 4);
            if (z == 0) { bl[i] = 15; }
            else { z += 2; while (z-- > 0 && i < 20) { bl[i++] = 0; } i--; }
        }
        else { bl[i] = (uint8_t)l; }
    }
    huff_build(&r->B3, bl, 20);
    uint8_t t[404];
    for (int i = 0; i < 404;)
    {
        if (bover(b)) { return UA_ERR; }
        uint32_t n = huff_dec(b, &r->B3);
        if (n < 16) { t[i] = (uint8_t)((n + r->old[i]) & 15); i++; }
        else if (n < 18)
        {
            uint32_t c;
            if (n == 16) { c = (gb16(b) >> 13) + 3; ab(b, 3); } else { c = (gb16(b) >> 9) + 11; ab(b, 7); }
            if (i == 0) { return UA_ERR; }
            while (c-- > 0 && i < 404) { t[i] = t[i - 1]; i++; }
        }
        else
        {
            uint32_t c;
            if (n == 18) { c = (gb16(b) >> 13) + 3; ab(b, 3); } else { c = (gb16(b) >> 9) + 11; ab(b, 7); }
            while (c-- > 0 && i < 404) { t[i++] = 0; }
        }
    }
    r->tables3 = true;
    huff_build(&r->L3, t, NC3);
    huff_build(&r->D3, t + NC3, DC3);
    huff_build(&r->LD3, t + NC3 + DC3, LDC3);
    huff_build(&r->R3, t + NC3 + DC3 + LDC3, RC3);
    memcpy(r->old, t, sizeof r->old);
    return UA_OK;
}

static uint32_t vm_data(MemBits *m)
{
    uint32_t d = mb16(m);
    switch (d & 0xc000)
    {
    case 0: mbadd(m, 6); return (d >> 10) & 0xf;
    case 0x4000:
        if ((d & 0x3c00) == 0) { d = 0xffffff00u | ((d >> 2) & 0xff); mbadd(m, 14); }
        else { d = (d >> 6) & 0xff; mbadd(m, 10); }
        return d;
    case 0x8000: mbadd(m, 2); d = mb16(m); mbadd(m, 16); return d;
    default: mbadd(m, 2); d = mb16(m) << 16; mbadd(m, 16); d |= mb16(m); mbadd(m, 16); return d;
    }
}

static int std_filter(const uint8_t *code, uint32_t n)
{
    static const struct { uint32_t len, crc; int type; } list[] = {
        { 53, 0xad576887u, FT_E8 }, { 57, 0x3cd7e57eu, FT_E8E9 }, { 120, 0x3769893fu, -2 },
        { 29, 0x0e06077du, FT_DELTA }, { 149, 0x1c2c5dc8u, FT_RGB }, { 216, 0xbc85e701u, FT_AUDIO },
    };
    uint8_t x = 0;
    for (uint32_t i = 1; i < n; i++) { x ^= code[i]; }
    if (!n || x != code[0]) { return -1; }
    uint32_t c = ua_crc32(0, code, n);
    for (size_t i = 0; i < sizeof list / sizeof list[0]; i++) { if (list[i].len == n && list[i].crc == c) { return list[i].type; } }
    return -1;
}

static int r3_vmcode(Rar *r, Bits *b)
{
    uint32_t first = gb16(b) >> 8; ab(b, 8);
    uint32_t len = (first & 7) + 1;
    if (len == 7) { len = (gb16(b) >> 8) + 7; ab(b, 8); }
    else if (len == 8) { len = gb16(b); ab(b, 16); }
    if (len == 0) { return UA_ERR; }
    static uint8_t code[0x10000 + 8];   /* worker thread only; kept off the stack */
    for (uint32_t i = 0; i < len; i++) { code[i] = (uint8_t)(gb16(b) >> 8); ab(b, 8); }
    MemBits m = { code, len, 0 };
    uint32_t fp;
    if (first & 0x80) { fp = vm_data(&m); if (fp == 0) { r->nfdef = 0; } else { fp--; } }
    else { fp = (uint32_t)r->lastfilt; }
    if (fp > (uint32_t)r->nfdef || fp >= 1024) { return UA_ERR; }
    r->lastfilt = (int)fp;
    bool fresh = fp == (uint32_t)r->nfdef;
    if (fresh) { r->nfdef++; r->ftype3[fp] = -1; r->oldflen[fp] = 0; }
    Flt f;
    memset(&f, 0, sizeof f);
    uint32_t bs = vm_data(&m);
    if (first & 0x40) { bs += 258; }
    f.start = r->upos + bs;
    if (first & 0x20) { f.len = vm_data(&m); r->oldflen[fp] = f.len; } else { f.len = r->oldflen[fp]; }
    uint32_t regs[7] = { 0 };
    if (first & 0x10)
    {
        uint32_t mask = mb16(&m) >> 9; mbadd(&m, 7);
        for (int i = 0; i < 7; i++) { if (mask & (1u << i)) { regs[i] = vm_data(&m); } }
    }
    if (fresh)
    {
        uint32_t cs = vm_data(&m);
        if (cs >= 0x10000 || cs == 0 || (m.bit >> 3) + cs > len) { return UA_ERR; }
        static uint8_t prog[0x10000];
        for (uint32_t i = 0; i < cs; i++) { prog[i] = (uint8_t)(mb16(&m) >> 8); mbadd(&m, 8); }
        r->ftype3[fp] = std_filter(prog, cs);
    }
    if (r->ftype3[fp] < 0)
    {
        snprintf(r->job->msg, sizeof r->job->msg, "Uses a custom RAR filter that ROM Tools can't run");
        return UA_UNSUPPORTED;
    }
    f.type = r->ftype3[fp];
    f.ch = regs[0]; f.r1 = regs[1];
    if (f.len > 0x3C000 || (f.type == FT_DELTA && (f.ch == 0 || f.ch > 1024)) || (f.type == FT_AUDIO && (f.ch == 0 || f.ch > 128))) { return UA_ERR; }
    if (f.type == FT_DELTA || f.type == FT_RGB || f.type == FT_AUDIO) { if (f.len > 0x3C000 / 2) { return UA_ERR; } }
    return add_filter(r, &f) ? UA_OK : UA_ERR;
}

static void od3_insert(Rar *r, uint32_t d) { r->od3[3] = r->od3[2]; r->od3[2] = r->od3[1]; r->od3[1] = r->od3[0]; r->od3[0] = d; }

static int r3_file(Rar *r, UaIn *in, bool solid)
{
    Bits b;
    bits_init(&b, in);
    if (!solid)
    {
        r->tables3 = false; memset(r->old, 0, sizeof r->old); memset(r->od3, 0, sizeof r->od3);
        r->lastlen3 = 0; r->prevlow = 0; r->lowrep = 0; r->nflt = 0; r->nfdef = 0; r->lastfilt = 0;
    }
    int rc;
    if (!solid || !r->tables3) { if ((rc = r3_tables(r, &b))) { if (!r->job->msg[0]) { snprintf(r->job->msg, sizeof r->job->msg, "The archive is damaged"); } return rc; } }
    uint64_t checked = 0;
    bool ended = false;
    while (r->upos < r->file_end)
    {
        if (r->upos - r->wrpos > r->wsize / 2) { if ((rc = flush(r))) { return rc; } }
        if (r->upos - checked > (1 << 22)) { checked = r->upos; if (bover(&b)) { snprintf(r->job->msg, sizeof r->job->msg, "The archive ended early (a part may be missing)"); return UA_ERR; } }
        uint32_t n = huff_dec(&b, &r->L3);
        if (n < 256) { r->win[r->upos & r->wmask] = (uint8_t)n; r->upos++; continue; }
        if (n >= 271)
        {
            n -= 271;
            if (n >= 28) { return UA_ERR; }
            uint32_t len = LDEC[n] + 3u, bits = LBITS[n];
            if (bits) { len += gb16(&b) >> (16 - bits); ab(&b, (int)bits); }
            uint32_t dn = huff_dec(&b, &r->D3);
            if (dn >= DC3) { return UA_ERR; }
            uint32_t dist = DDEC3[dn] + 1;
            bits = DBITS3[dn];
            if (bits)
            {
                if (dn > 9)
                {
                    if (bits > 4) { dist += ((gb16(&b) >> (20 - bits)) << 4); ab(&b, (int)bits - 4); }
                    if (r->lowrep > 0) { r->lowrep--; dist += r->prevlow; }
                    else
                    {
                        uint32_t low = huff_dec(&b, &r->LD3);
                        if (low == 16) { r->lowrep = 15; dist += r->prevlow; }
                        else { dist += low; r->prevlow = low; }
                    }
                }
                else { dist += gb16(&b) >> (16 - bits); ab(&b, (int)bits); }
            }
            if (dist >= 0x2000) { len++; if (dist >= 0x40000) { len++; } }
            od3_insert(r, dist);
            r->lastlen3 = len;
            copy_str(r, len, dist);
            continue;
        }
        if (n == 256)
        {
            uint32_t bf = gb16(&b);
            bool newtable, newfile = false;
            if (bf & 0x8000) { newtable = true; ab(&b, 1); }
            else { newfile = true; newtable = (bf & 0x4000) != 0; ab(&b, 2); }
            r->tables3 = !newtable;
            if (newfile) { ended = true; break; }
            if (newtable && (rc = r3_tables(r, &b))) { return rc; }
            continue;
        }
        if (n == 257) { if ((rc = r3_vmcode(r, &b))) { if (!r->job->msg[0]) { snprintf(r->job->msg, sizeof r->job->msg, "The archive is damaged"); } return rc; } continue; }
        if (n == 258) { if (r->lastlen3) { copy_str(r, r->lastlen3, r->od3[0]); } continue; }
        if (n < 263)
        {
            uint32_t dn = n - 259, dist = r->od3[dn];
            for (uint32_t i = dn; i > 0; i--) { r->od3[i] = r->od3[i - 1]; }
            r->od3[0] = dist;
            uint32_t ln = huff_dec(&b, &r->R3);
            if (ln >= 28) { return UA_ERR; }
            uint32_t len = LDEC[ln] + 2u, bits = LBITS[ln];
            if (bits) { len += gb16(&b) >> (16 - bits); ab(&b, (int)bits); }
            r->lastlen3 = len;
            copy_str(r, len, dist);
            continue;
        }
        if (n < 272)
        {
            n -= 263;
            uint32_t dist = SDDEC[n] + 1u, bits = SDBITS[n];
            if (bits) { dist += gb16(&b) >> (16 - bits); ab(&b, (int)bits); }
            od3_insert(r, dist);
            r->lastlen3 = 2;
            copy_str(r, 2, dist);
            continue;
        }
        return UA_ERR;
    }
    if (!ended && r->upos >= r->file_end && !bover(&b))
    {
        /* the file's data is complete; read its end-of-file marker, which says whether the next
           file in a solid archive starts with new tables */
        if (huff_dec(&b, &r->L3) == 256 && !bover(&b))
        {
            uint32_t bf = gb16(&b);
            if (bf & 0x8000) { r->tables3 = false; }
            else { r->tables3 = (bf & 0x4000) == 0; }
        }
    }
    if (r->upos > r->file_end) { r->upos = r->file_end; }
    return flush(r);
}

/* ================================================================ containers */
typedef struct {
    char *name; bool dir, enc, solid, crc_def, has_size, link;   /* link: a symbolic link (unpacked to keep a solid stream in step, then removed) */
    uint64_t size; uint32_t crc; int method, ver; uint64_t dict;
    UaPiece *pc; int npc;
} REnt;
typedef struct { REnt *e; int n; bool rar5, more, password, solid_arc; } RList;

static void rlist_free(RList *l)
{
    for (int i = 0; i < l->n; i++) { free(l->e[i].name); free(l->e[i].pc); }
    free(l->e);
    memset(l, 0, sizeof *l);
}

static REnt *rlist_add(RList *l)
{
    l->e = realloc(l->e, sizeof(REnt) * (size_t)(l->n + 1));
    REnt *e = &l->e[l->n++];
    memset(e, 0, sizeof *e);
    return e;
}

static void add_piece(REnt *e, long long off, long long len)
{
    e->pc = realloc(e->pc, sizeof(UaPiece) * (size_t)(e->npc + 1));
    e->pc[e->npc].off = off; e->pc[e->npc].len = len;
    e->npc++;
}

static char *dupn(const char *s, size_t n) { char *d = malloc(n + 1); memcpy(d, s, n); d[n] = 0; return d; }

static long long find_sig(UaSet *s, long long base, const uint8_t *sig, int n)
{
    uint8_t buf[4096];
    long long lim = s->v[0].size < (1 << 20) ? s->v[0].size : (1 << 20);
    for (long long off = 0; off < lim; off += sizeof buf - 16)
    {
        long long got = ua_set_read(s, base + off, buf, sizeof buf);
        for (long long i = 0; i + n <= got; i++) { if (!memcmp(buf + i, sig, (size_t)n)) { return off + i; } }
        if (got < (long long)sizeof buf) { break; }
    }
    return -1;
}

static bool vint(const uint8_t *p, size_t n, size_t *i, uint64_t *v)
{
    *v = 0;
    for (int sh = 0; sh < 64 && *i < n; sh += 7)
    {
        uint8_t c = p[(*i)++];
        *v |= (uint64_t)(c & 0x7f) << sh;
        if (!(c & 0x80)) { return true; }
    }
    return false;
}

/* reads one volume's headers (RAR5); vbase = start of the volume in the set */
static int scan5(UaSet *s, int vi, long long sig, RList *l, UaJob *job)
{
    long long base = s->v[vi].start, end = base + s->v[vi].size;
    long long pos = base + sig + 8;
    l->more = false;
    while (pos + 7 <= end)
    {
        uint8_t h[16];
        long long got = ua_set_read(s, pos, h, 16);
        if (got < 7) { break; }
        uint32_t crc = rd4(h);
        size_t i = 4;
        uint64_t hs;
        if (!vint(h, (size_t)got, &i, &hs) || hs > (2u << 20) || hs < 2) { return UA_ERR; }
        size_t hdr_len = i - 4 + (size_t)hs;
        uint8_t *hb = malloc(hdr_len);
        if (!hb || ua_set_read(s, pos + 4, hb, (long long)hdr_len) != (long long)hdr_len) { free(hb); return UA_ERR; }
        if (ua_crc32(0, hb, hdr_len) != crc) { free(hb); return UA_ERR; }
        size_t k = i - 4;
        uint64_t type, flags, extra = 0, dsize = 0;
        vint(hb, hdr_len, &k, &type); vint(hb, hdr_len, &k, &flags);
        if (flags & 1) { vint(hb, hdr_len, &k, &extra); }
        if (flags & 2) { vint(hb, hdr_len, &k, &dsize); }
        long long data = pos + 4 + (long long)hdr_len;
        if (type == 4) { free(hb); l->password = true; snprintf(job->msg, sizeof job->msg, "Password-protected archive"); return UA_PASSWORD; }
        if (type == 1)
        {
            uint64_t af; vint(hb, hdr_len, &k, &af);
            if (af & 4) { l->solid_arc = true; }
        }
        else if (type == 2)
        {
            uint64_t ff, usize, attr, ci, host, nl;
            uint32_t mtime = 0, dcrc = 0;
            vint(hb, hdr_len, &k, &ff); vint(hb, hdr_len, &k, &usize); vint(hb, hdr_len, &k, &attr);
            if (ff & 2) { if (k + 4 <= hdr_len) { mtime = rd4(hb + k); } k += 4; }
            if (ff & 4) { if (k + 4 <= hdr_len) { dcrc = rd4(hb + k); } k += 4; }
            vint(hb, hdr_len, &k, &ci); vint(hb, hdr_len, &k, &host); vint(hb, hdr_len, &k, &nl);
            (void)mtime; (void)host;
            if (k + nl > hdr_len) { free(hb); return UA_ERR; }
            char *name = dupn((const char *)hb + k, (size_t)nl);
            k += (size_t)nl;
            bool enc = false, link = host == 1 && (attr & 0xF000) == 0xA000;
            /* extra records: 1 = encryption, 5 = a link (file system redirection) */
            size_t xe = k + (size_t)extra;
            while (extra && k < xe && k < hdr_len)
            {
                uint64_t rs, rt; size_t r0 = k;
                if (!vint(hb, hdr_len, &k, &rs)) { break; }
                size_t rend = k + (size_t)rs;
                vint(hb, hdr_len, &k, &rt);
                if (rt == 1) { enc = true; }
                if (rt == 5) { link = true; }
                k = rend; (void)r0;
            }
            REnt *e;
            if ((flags & 0x08) && l->n && !strcmp(l->e[l->n - 1].name, name)) { e = &l->e[l->n - 1]; free(name); }
            else if (flags & 0x08) { free(name); free(hb); snprintf(job->msg, sizeof job->msg, "The first part of this archive is missing"); return UA_MISSING; }
            else { e = rlist_add(l); e->name = name; }
            e->dir = (ff & 1) != 0; e->enc = enc; e->link = link;
            e->size = usize; e->has_size = !(ff & 8);
            e->crc_def = (ff & 4) != 0; e->crc = dcrc;
            e->ver = (int)(ci & 0x3f); e->solid = (ci & 0x40) != 0; e->method = (int)((ci >> 7) & 7);
            uint64_t dict = 0x20000ull << ((ci >> 10) & 15);
            uint64_t frac = (ci >> 15) & 31;
            dict += dict / 32 * frac;
            e->dict = dict;
            if (dsize) { add_piece(e, data, (long long)dsize); }
        }
        else if (type == 5)
        {
            uint64_t ef = 0; vint(hb, hdr_len, &k, &ef);
            l->more = (ef & 1) != 0;
            free(hb);
            return UA_OK;
        }
        free(hb);
        pos = data + (long long)dsize;
    }
    return UA_OK;
}

static uint16_t r16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static char *rar4_name(const uint8_t *nm, size_t n, bool unicode)
{
    if (!unicode) { return dupn((const char *)nm, n); }
    size_t a = 0;
    while (a < n && nm[a]) { a++; }
    if (a == n) { return dupn((const char *)nm, n); }   /* already UTF-8 */
    uint16_t w[2048];
    size_t max = sizeof w / 2 - 1, dp = 0, ep = a + 1;
    const uint8_t *enc = nm;
    uint8_t high = ep < n ? enc[ep++] : 0;
    unsigned flags = 0, fb = 0;
    while (ep < n && dp < max)
    {
        if (fb == 0) { flags = enc[ep++]; fb = 8; }
        switch (flags >> 6)
        {
        case 0: if (ep < n) { w[dp++] = enc[ep++]; } break;
        case 1: if (ep < n) { w[dp++] = (uint16_t)(enc[ep++] + (high << 8)); } break;
        case 2: if (ep + 1 < n) { w[dp++] = (uint16_t)(enc[ep] + (enc[ep + 1] << 8)); ep += 2; } else { ep = n; } break;
        case 3:
        {
            if (ep >= n) { break; }
            int len = enc[ep++];
            if (len & 0x80)
            {
                if (ep >= n) { break; }
                uint8_t corr = enc[ep++];
                for (len = (len & 0x7f) + 2; len > 0 && dp < max && dp < a; len--, dp++) { w[dp] = (uint16_t)(((nm[dp] + corr) & 0xff) + (high << 8)); }
            }
            else { for (len += 2; len > 0 && dp < max && dp < a; len--, dp++) { w[dp] = nm[dp]; } }
            break;
        }
        }
        flags = (flags << 2) & 0xff; fb -= 2;
    }
    char *out = malloc(dp * 4 + 1);
    ua_utf16_to_utf8(w, dp, out, dp * 4 + 1);
    return out;
}

static int scan4(UaSet *s, int vi, long long sig, RList *l, UaJob *job)
{
    long long base = s->v[vi].start, end = base + s->v[vi].size;
    long long pos = base + sig + 7;
    l->more = false;
    while (pos + 7 <= end)
    {
        uint8_t h[7];
        if (ua_set_read(s, pos, h, 7) != 7) { break; }
        uint16_t hcrc = r16(h), flags = r16(h + 3), hsize = r16(h + 5);
        int type = h[2];
        if (hsize < 7) { return UA_ERR; }
        uint8_t *hb = malloc(hsize);
        if (!hb || ua_set_read(s, pos, hb, hsize) != hsize) { free(hb); return UA_ERR; }
        uint64_t add = 0;
        if ((flags & 0x8000) && hsize >= 11) { add = rd4(hb + 7); }
        if (type == 0x73)
        {
            if ((uint16_t)ua_crc32(0, hb + 2, hsize - 2u) != hcrc) { free(hb); return UA_ERR; }
            if (flags & 0x80) { free(hb); snprintf(job->msg, sizeof job->msg, "Password-protected archive"); return UA_PASSWORD; }
            if (flags & 0x08) { l->solid_arc = true; }
        }
        else if (type == 0x74)
        {
            if (hsize < 32 || (uint16_t)ua_crc32(0, hb + 2, hsize - 2u) != hcrc) { free(hb); return UA_ERR; }
            uint64_t psize = rd4(hb + 7), usize = rd4(hb + 11);
            uint32_t fcrc = rd4(hb + 16);
            int ver = hb[24], method = hb[25];
            uint16_t nl = r16(hb + 26);
            size_t k = 32;
            if (flags & 0x100) { if (hsize < 40) { free(hb); return UA_ERR; } psize |= (uint64_t)rd4(hb + 32) << 32; usize |= (uint64_t)rd4(hb + 36) << 32; k = 40; }
            if (k + nl > hsize) { free(hb); return UA_ERR; }
            char *name = rar4_name(hb + k, nl, (flags & 0x200) != 0);
            add = psize;
            REnt *e;
            if ((flags & 0x01) && l->n && !strcmp(l->e[l->n - 1].name, name)) { e = &l->e[l->n - 1]; free(name); }
            else if (flags & 0x01) { free(name); free(hb); snprintf(job->msg, sizeof job->msg, "The first part of this archive is missing"); return UA_MISSING; }
            else { e = rlist_add(l); e->name = name; }
            e->dir = (flags & 0xe0) == 0xe0;
            e->link = hb[15] == 3 && (rd4(hb + 28) & 0xF000) == 0xA000;   /* made on Unix, S_IFLNK */
            e->enc = (flags & 0x04) != 0;
            e->solid = (flags & 0x10) != 0;
            e->size = usize; e->has_size = true;
            e->method = method - 0x30; e->ver = ver;
            e->dict = e->dir ? 0 : (0x10000ull << ((flags >> 5) & 7));
            if (!(flags & 0x02)) { e->crc_def = true; e->crc = fcrc; }   /* the last part holds the file's checksum */
            if (psize) { add_piece(e, pos + hsize, (long long)psize); }
        }
        else if (type == 0x7b)
        {
            l->more = (flags & 0x01) != 0;
            free(hb);
            return UA_OK;
        }
        else if (type == 0x7a && (flags & 0x100) && hsize >= 32) { add |= (uint64_t)rd4(hb + 32) << 32; }
        free(hb);
        pos += hsize + (long long)add;
    }
    return UA_OK;
}

static int scan(const char *const *vols, int n, UaSet *set, RList *l, UaJob *job)
{
    memset(l, 0, sizeof *l);
    if (!ua_set_open(set, vols, n)) { snprintf(job->msg, sizeof job->msg, "Could not open the archive"); return UA_ERR; }
    for (int i = 0; i < n; i++)
    {
        static const uint8_t s5[] = { 'R', 'a', 'r', '!', 0x1a, 7, 1, 0 }, s4[] = { 'R', 'a', 'r', '!', 0x1a, 7, 0 };
        long long p5 = find_sig(set, set->v[i].start, s5, 8), p4 = p5 < 0 ? find_sig(set, set->v[i].start, s4, 7) : -1;
        if (p5 < 0 && p4 < 0) { snprintf(job->msg, sizeof job->msg, "A part of the archive is damaged"); return UA_ERR; }
        if (i == 0) { l->rar5 = p5 >= 0; }
        int rc = l->rar5 ? scan5(set, i, p5 >= 0 ? p5 : 0, l, job) : scan4(set, i, p4 >= 0 ? p4 : 0, l, job);
        if (rc) { if (!job->msg[0]) { snprintf(job->msg, sizeof job->msg, "The archive is damaged"); } return rc; }
        if (!l->more) { break; }
        if (i == n - 1) { snprintf(job->msg, sizeof job->msg, "A later part of this archive is missing"); return UA_MISSING; }
    }
    for (int i = 0; i < l->n; i++)
    {
        REnt *e = &l->e[i];
        if (e->enc) { snprintf(job->msg, sizeof job->msg, "Password-protected archive"); return UA_PASSWORD; }
        if (e->dir) { continue; }
        if (l->rar5 && (e->ver != 0 || e->method > 5)) { snprintf(job->msg, sizeof job->msg, "Made with a newer RAR version that ROM Tools can't unpack"); return UA_UNSUPPORTED; }
        if (!l->rar5 && e->method != 0 && e->ver != 29 && e->ver != 36)
        {
            snprintf(job->msg, sizeof job->msg, "Made with an old RAR version (%d.%d) that ROM Tools can't unpack", e->ver / 10, e->ver % 10);
            return UA_UNSUPPORTED;
        }
        if (!e->has_size) { snprintf(job->msg, sizeof job->msg, "Unsupported RAR archive"); return UA_UNSUPPORTED; }
    }
    return UA_OK;
}

int ua_rar_run(const char *const *vols, int n, const char *outdir, UaJob *job)
{
    static bool init;
    if (!init) { r3_init_tables(); init = true; }
    UaSet set;
    RList l;
    int rc = scan(vols, n, &set, &l, job);
    if (rc || !outdir)
    {
        if (rc == UA_OK) { for (int i = 0; i < l.n; i++) { if (job->on_name && !l.e[i].link) { job->on_name(job->ctx, l.e[i].name, (long long)l.e[i].size, l.e[i].dir); } } }
        rlist_free(&l); ua_set_close(&set);
        return rc;
    }
    Rar *r = calloc(1, sizeof(Rar));
    r->job = job;
    r->rar5 = l.rar5;
    UaOut out = { outdir, job, -1 };
    r->out = &out;
    for (int i = 0; i < l.n && rc == UA_OK; i++)
    {
        REnt *e = &l.e[i];
        char p[MAXPATH_UA];
        if (e->dir) { if (!job->peek_name && ua_safe_path(outdir, e->name, p, sizeof p)) { ua_mkdirs(p); } continue; }
        if ((rc = ua_out_open(&out, e->name, (long long)e->size))) { break; }
        UaIn in;
        ua_in_init(&in, &set, e->pc, e->npc);
        if (e->size == 0) { }
        else if (e->method == 0)
        {
            uint8_t *buf = malloc(1 << 20);
            uint64_t left = e->size;
            while (left && rc == UA_OK)
            {
                size_t k = left > (1 << 20) ? (1 << 20) : (size_t)left;
                if (ua_in_read(&in, buf, k) != k) { rc = UA_ERR; snprintf(job->msg, sizeof job->msg, "The archive ended early (a part may be missing)"); break; }
                rc = ua_out_write(&out, buf, k);
                left -= k;
            }
            free(buf);
        }
        else
        {
            rc = win_alloc(r, e->dict);
            bool solid = e->solid && i > 0;
            r->file_start = r->upos; r->file_end = r->upos + e->size; r->wrpos = r->upos;
            if (rc == UA_OK) { rc = l.rar5 ? r5_file(r, &in, solid) : r3_file(r, &in, solid); }
            if (rc == UA_OK && r->upos < r->file_end) { rc = UA_ERR; snprintf(job->msg, sizeof job->msg, "The archive is damaged"); }
            if (rc == UA_ERR && !job->msg[0]) { snprintf(job->msg, sizeof job->msg, "The archive is damaged"); }
        }
        ua_in_free(&in);
        int c2 = ua_out_close(&out, e->crc_def, e->crc);
        if (rc == UA_OK) { rc = c2; }
        if ((rc != UA_OK || e->link) && out.path[0]) { unlink(out.path); }
    }
    free(r->win); free(r->fbuf); free(r);
    rlist_free(&l);
    ua_set_close(&set);
    return rc;
}
