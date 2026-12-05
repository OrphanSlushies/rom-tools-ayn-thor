/* chd.c: reads the first sectors of a CHD disc image (see chd.h). Written from MAME's CHD v5 layout
   (chd.cpp, chdcodec.cpp, huffman.cpp, cdrom.h). Only what's needed to read a disc header is here:
   hunks are decompressed on demand, one at a time, and audio/subcode data is never decoded. */
#include "chd.h"
#include "unarc.h"

#define CD_FRAME 2448          /* 2352 bytes of sector data + 96 of subcode */
#define CD_DATA 2352

enum { CT_0 = 0, CT_NONE = 4, CT_SELF = 5, CT_PARENT = 6, CT_RLE_SMALL = 7, CT_RLE_LARGE = 8,
       CT_SELF_0 = 9, CT_SELF_1 = 10, CT_PARENT_SELF = 11, CT_PARENT_0 = 12, CT_PARENT_1 = 13 };
#define FOURCC(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

typedef struct { uint8_t type; uint16_t crc; uint32_t len; uint64_t off; } MapEnt;

struct Chd {
    int fd;
    uint32_t comp[4], hunkbytes, unitbytes, nhunks;
    uint64_t logical, mapoff, metaoff;
    bool compressed;
    MapEnt *map;
    int kind;
    char t1type[24];
    uint32_t t1frames, t1start, t1size;    /* track 1: frames, first frame, data bytes per frame */
    uint8_t *hunk; int64_t hunk_no;        /* the last hunk decompressed */
    uint8_t *tmp, *tmp2;
    int zero_crc;                          /* CRC-16 of an all-zero hunk (-1 until worked out) */
};

static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint64_t be48(const uint8_t *p) { return ((uint64_t)be32(p) << 16) | ((uint64_t)p[4] << 8) | p[5]; }
static uint64_t be64(const uint8_t *p) { return ((uint64_t)be32(p) << 32) | be32(p + 4); }

static bool rd(Chd *c, uint64_t off, void *buf, size_t n) { return pread(c->fd, buf, n, (off_t)off) == (ssize_t)n; }

/* ---------------------------------------------------------------- bit reader (MSB first) + Huffman */
typedef struct { const uint8_t *p; size_t n, pos; uint32_t buf; int bits; } Bits;
static uint32_t bpeek(Bits *b, int k)
{
    if (k == 0) { return 0; }
    if (k > b->bits)
    {
        while (b->bits <= 24) { if (b->pos < b->n) { b->buf |= (uint32_t)b->p[b->pos] << (24 - b->bits); } b->pos++; b->bits += 8; }
    }
    return b->buf >> (32 - k);
}
static void bskip(Bits *b, int k) { b->buf <<= k; b->bits -= k; }
static uint32_t bread(Bits *b, int k) { uint32_t v = bpeek(b, k); bskip(b, k); return v; }

/* the map's Huffman code: 16 symbols, at most 8 bits, tree sent as run-length coded bit lengths */
typedef struct { uint8_t nbits[16]; uint16_t lut[256]; } Huff16;
static bool huff_import(Huff16 *h, Bits *b)
{
    int node = 0;
    while (node < 16)
    {
        int nb = (int)bread(b, 4);
        if (nb != 1) { h->nbits[node++] = (uint8_t)nb; continue; }
        nb = (int)bread(b, 4);
        if (nb == 1) { h->nbits[node++] = 1; continue; }
        int rep = (int)bread(b, 4) + 3;
        while (rep--) { if (node >= 16) { return false; } h->nbits[node++] = (uint8_t)nb; }
    }
    /* canonical codes, assigned from the longest length down (as MAME does) */
    uint32_t histo[33] = { 0 }, code[16];
    for (int i = 0; i < 16; i++) { if (h->nbits[i] > 8) { return false; } histo[h->nbits[i]]++; }
    uint32_t start = 0;
    for (int len = 32; len > 0; len--)
    {
        uint32_t next = (start + histo[len]) >> 1;
        if (len != 1 && next * 2 != start + histo[len]) { return false; }
        histo[len] = start;
        start = next;
    }
    for (int i = 0; i < 16; i++) { code[i] = h->nbits[i] ? histo[h->nbits[i]]++ : 0; }
    memset(h->lut, 0, sizeof h->lut);
    for (int i = 0; i < 16; i++)
    {
        int nb = h->nbits[i];
        if (!nb) { continue; }
        uint32_t first = code[i] << (8 - nb), cnt = 1u << (8 - nb);
        for (uint32_t k = 0; k < cnt && first + k < 256; k++) { h->lut[first + k] = (uint16_t)((i << 5) | nb); }
    }
    return true;
}
static int huff_one(Huff16 *h, Bits *b)
{
    uint16_t e = h->lut[bpeek(b, 8)];
    bskip(b, e & 31);
    return e >> 5;
}

/* ---------------------------------------------------------------- the hunk map */
static bool load_map(Chd *c)
{
    c->map = calloc(c->nhunks ? c->nhunks : 1, sizeof(MapEnt));
    if (!c->map) { return false; }
    if (!c->compressed)
    {
        /* uncompressed v5: 4 bytes per hunk, the hunk's position in units of hunkbytes (0 = all zeros) */
        size_t n = (size_t)c->nhunks * 4;
        uint8_t *raw = malloc(n ? n : 1);
        if (!raw || !rd(c, c->mapoff, raw, n)) { free(raw); return false; }
        for (uint32_t i = 0; i < c->nhunks; i++)
        {
            uint32_t blk = be32(raw + 4 * i);
            c->map[i].type = blk ? CT_NONE : 0xFF;
            c->map[i].off = (uint64_t)blk * c->hunkbytes; c->map[i].len = c->hunkbytes;
        }
        free(raw);
        return true;
    }
    uint8_t h[16];
    if (!rd(c, c->mapoff, h, 16)) { return false; }
    uint32_t mapbytes = be32(h);
    uint64_t cur = be48(h + 4);
    int lenbits = h[12], selfbits = h[13], parbits = h[14];
    if (mapbytes > (64u << 20) || lenbits > 32 || selfbits > 32 || parbits > 32) { return false; }
    uint8_t *raw = malloc(mapbytes ? mapbytes : 1);
    if (!raw || !rd(c, c->mapoff + 16, raw, mapbytes)) { free(raw); return false; }
    Bits b = { raw, mapbytes, 0, 0, 0 };
    Huff16 hf;
    if (!huff_import(&hf, &b)) { free(raw); return false; }
    /* pass 1: each hunk's compression type (with run-length repeats) */
    uint8_t last = 0;
    int rep = 0;
    for (uint32_t i = 0; i < c->nhunks; i++)
    {
        if (rep > 0) { c->map[i].type = last; rep--; continue; }
        int v = huff_one(&hf, &b);
        if (v == CT_RLE_SMALL) { c->map[i].type = last; rep = 2 + huff_one(&hf, &b); }
        else if (v == CT_RLE_LARGE) { c->map[i].type = last; rep = 2 + 16 + (huff_one(&hf, &b) << 4); rep += huff_one(&hf, &b); }
        else { c->map[i].type = last = (uint8_t)v; }
    }
    /* pass 2: lengths and offsets */
    uint64_t last_self = 0, last_parent = 0;
    for (uint32_t i = 0; i < c->nhunks; i++)
    {
        MapEnt *m = &c->map[i];
        uint64_t off = cur;
        uint32_t len = 0;
        switch (m->type)
        {
        case 0: case 1: case 2: case 3: len = bread(&b, lenbits); cur += len; m->crc = (uint16_t)bread(&b, 16); break;
        case CT_NONE: len = c->hunkbytes; cur += len; m->crc = (uint16_t)bread(&b, 16); break;
        case CT_SELF: last_self = off = bread(&b, selfbits); break;
        case CT_PARENT: off = bread(&b, parbits); last_parent = off; break;
        case CT_SELF_1: last_self++; /* fall through */
        case CT_SELF_0: m->type = CT_SELF; off = last_self; break;
        case CT_PARENT_SELF: m->type = CT_PARENT; last_parent = off = ((uint64_t)i * c->hunkbytes) / c->unitbytes; break;
        case CT_PARENT_1: last_parent += c->hunkbytes / c->unitbytes; /* fall through */
        case CT_PARENT_0: m->type = CT_PARENT; off = last_parent; break;
        default: free(raw); return false;
        }
        m->off = off; m->len = len;
    }
    free(raw);
    return true;
}

/* ---------------------------------------------------------------- codecs */
static bool inflate_raw(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn)
{
    z_stream z;
    memset(&z, 0, sizeof z);
    if (inflateInit2(&z, -15) != Z_OK) { return false; }
    z.next_in = (void *)src; z.avail_in = (unsigned)sn; z.next_out = dst; z.avail_out = (unsigned)dn;
    int r = inflate(&z, Z_NO_FLUSH);
    bool ok = (r == Z_STREAM_END || r == Z_OK || r == Z_BUF_ERROR) && z.avail_out == 0;
    inflateEnd(&z);
    return ok;
}
/* MAME's LZMA settings: lc 3, lp 0, pb 2, one hunk per stream */
static bool lzma_raw(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn) { return ua_lzma_mem(src, sn, dst, dn, 3, 0, 2, (uint32_t)dn) == UA_OK; }

static const uint8_t k_sync[12] = { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0 };

static bool decode(Chd *c, uint32_t codec, const uint8_t *src, size_t sn, uint8_t *dst)
{
    uint32_t hb = c->hunkbytes;
    if (codec == FOURCC('z', 'l', 'i', 'b')) { return inflate_raw(src, sn, dst, hb); }
    if (codec == FOURCC('l', 'z', 'm', 'a')) { return lzma_raw(src, sn, dst, hb); }
    if (codec == FOURCC('c', 'd', 'l', 'z') || codec == FOURCC('c', 'd', 'z', 'l'))
    {
        /* CD codecs: a bitmap of sectors whose sync/ECC was dropped, the sector data compressed as one
           block, then the subcode (not needed here, left zeroed) */
        uint32_t frames = hb / CD_FRAME;
        uint32_t ecc = (frames + 7) / 8, cl = hb < 65536 ? 2 : 3;
        if (sn < ecc + cl) { return false; }
        uint32_t base = ((uint32_t)src[ecc] << 8) | src[ecc + 1];
        if (cl > 2) { base = (base << 8) | src[ecc + 2]; }
        if (ecc + cl + base > sn) { return false; }
        uint8_t *data = c->tmp2;
        bool ok = codec == FOURCC('c', 'd', 'l', 'z') ? lzma_raw(src + ecc + cl, base, data, (size_t)frames * CD_DATA)
                                                      : inflate_raw(src + ecc + cl, base, data, (size_t)frames * CD_DATA);
        if (!ok) { return false; }
        memset(dst, 0, hb);
        for (uint32_t f = 0; f < frames; f++)
        {
            memcpy(dst + (size_t)f * CD_FRAME, data + (size_t)f * CD_DATA, CD_DATA);
            if (src[f / 8] & (1u << (f % 8))) { memcpy(dst + (size_t)f * CD_FRAME, k_sync, 12); }   /* ECC not rebuilt: not needed */
        }
        return true;
    }
    return false;   /* cdfl, cdzs, flac, huff, zstd, avhu: not needed to identify a disc */
}

/* MAME's CRC-16 (CCITT: polynomial 0x1021, starting at 0xffff) */
static uint16_t crc16(const uint8_t *p, size_t n, uint16_t crc)
{
    for (size_t i = 0; i < n; i++)
    {
        crc ^= (uint16_t)(p[i] << 8);
        for (int k = 0; k < 8; k++) { crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1); }
    }
    return crc;
}

/* chdman often stores an empty (all zero) hunk with FLAC, since that comes out smallest, and every
   other empty hunk then points at it. FLAC isn't decoded here, but the map's checksum still tells
   whether the hunk is all zeros. */
static bool zero_hunk(Chd *c, const MapEnt *m)
{
    if (c->zero_crc < 0)
    {
        uint8_t z[4096];
        memset(z, 0, sizeof z);
        uint16_t crc = 0xffff;
        for (uint32_t left = c->hunkbytes; left;) { uint32_t k = left > sizeof z ? (uint32_t)sizeof z : left; crc = crc16(z, k, crc); left -= k; }
        c->zero_crc = crc;
    }
    return m->crc == (uint16_t)c->zero_crc;
}

static bool load_hunk(Chd *c, uint32_t n, int depth)
{
    if (c->hunk_no == (int64_t)n) { return true; }
    if (n >= c->nhunks || depth > 8) { return false; }
    MapEnt *m = &c->map[n];
    bool ok = false;
    switch (m->type)
    {
    case 0xFF: memset(c->hunk, 0, c->hunkbytes); ok = true; break;
    case CT_NONE: ok = rd(c, m->off, c->hunk, c->hunkbytes); break;
    case CT_SELF: if (m->off != n) { ok = load_hunk(c, (uint32_t)m->off, depth + 1); if (ok) { c->hunk_no = n; } return ok; } break;
    case 0: case 1: case 2: case 3:
        if (m->len > c->hunkbytes * 2u + 1024 || !c->comp[m->type]) { break; }
        if (!rd(c, m->off, c->tmp, m->len)) { break; }
        ok = decode(c, c->comp[m->type], c->tmp, m->len, c->hunk);
        if (!ok && zero_hunk(c, m)) { memset(c->hunk, 0, c->hunkbytes); ok = true; }
        break;
    default: break;   /* parent CHDs */
    }
    c->hunk_no = ok ? (int64_t)n : -1;
    return ok;
}

/* logical bytes [off, off+n) of the image (as the hunks see it) */
static size_t read_logical(Chd *c, uint64_t off, uint8_t *buf, size_t n)
{
    size_t done = 0;
    while (done < n && off < c->logical)
    {
        uint32_t h = (uint32_t)(off / c->hunkbytes), in = (uint32_t)(off % c->hunkbytes);
        if (!load_hunk(c, h, 0)) { break; }
        size_t k = c->hunkbytes - in;
        if (k > n - done) { k = n - done; }
        if (off + k > c->logical) { k = (size_t)(c->logical - off); }
        memcpy(buf + done, c->hunk + in, k);
        done += k; off += k;
    }
    return done;
}

/* ---------------------------------------------------------------- metadata */
static int tag_val(const char *s, const char *key, char *out, size_t n)
{
    const char *p = strstr(s, key);
    if (!p) { out[0] = 0; return 0; }
    p += strlen(key);
    size_t i = 0;
    while (p[i] && p[i] != ' ' && i + 1 < n) { out[i] = p[i]; i++; }
    out[i] = 0;
    return 1;
}

static void read_meta(Chd *c)
{
    uint64_t off = c->metaoff;
    uint32_t first_frame = 0;
    bool got1 = false;
    for (int guard = 0; off && guard < 512; guard++)
    {
        uint8_t h[16];
        if (!rd(c, off, h, 16)) { break; }
        uint32_t tag = be32(h), len = be32(h + 4) & 0xFFFFFF;
        uint64_t next = be64(h + 8);
        char txt[512] = "";
        if (len && len < sizeof txt) { if (!rd(c, off + 16, txt, len)) { break; } txt[len] = 0; }
        if (tag == FOURCC('C', 'H', 'G', 'T') || tag == FOURCC('C', 'H', 'G', 'D')) { c->kind = CHD_GD; }
        else if (tag == FOURCC('D', 'V', 'D', ' ')) { c->kind = CHD_DVD; }
        else if (tag == FOURCC('G', 'D', 'D', 'D')) { c->kind = CHD_HD; }
        else if (tag == FOURCC('C', 'H', 'T', '2') || tag == FOURCC('C', 'H', 'T', 'R'))
        {
            if (c->kind != CHD_GD) { c->kind = CHD_CD; }
            char v[32], ty[24], pg[24], pgt[24];
            tag_val(txt, "TRACK:", v, sizeof v);
            long track = strtol(v, NULL, 10);
            tag_val(txt, "TYPE:", ty, sizeof ty);
            tag_val(txt, "FRAMES:", v, sizeof v);
            long frames = strtol(v, NULL, 10);
            tag_val(txt, "PREGAP:", pg, sizeof pg);
            tag_val(txt, "PGTYPE:", pgt, sizeof pgt);
            long pregap = (pgt[0] == 'V') ? strtol(pg, NULL, 10) : 0;   /* a pregap stored in the image */
            if (track == 1 && !got1)
            {
                got1 = true;
                snprintf(c->t1type, sizeof c->t1type, "%s", ty);
                c->t1start = first_frame + (uint32_t)pregap;
                c->t1frames = (uint32_t)(frames > pregap ? frames - pregap : frames);
            }
            first_frame += (uint32_t)((frames + 3) & ~3L);   /* tracks are padded to 4 frames */
        }
        else if (tag == FOURCC('C', 'H', 'C', 'D') && !got1 && len >= 4 + 24)
        {
            /* the old binary track table: count, then per track type, subtype, datasize, subsize, frames, extra */
            if (c->kind != CHD_GD) { c->kind = CHD_CD; }
            uint8_t b[32];
            if (rd(c, off + 16, b, 28))
            {
                static const char *const types[] = { "MODE1", "MODE1_RAW", "MODE2", "MODE2_FORM1", "MODE2_FORM2", "MODE2_FORM_MIX", "MODE2_RAW", "AUDIO" };
                uint32_t t = be32(b + 4);
                snprintf(c->t1type, sizeof c->t1type, "%s", t < 8 ? types[t] : "?");
                c->t1frames = be32(b + 4 + 16); c->t1start = 0; got1 = true;
            }
        }
        off = next;
    }
}

/* where a 2048-byte user sector sits inside a 2352-byte frame, by track type */
static int user_offset(const char *t, uint32_t *size)
{
    *size = 2048;
    if (!strcmp(t, "MODE1") || !strcmp(t, "MODE2_FORM1")) { return 0; }
    if (!strcmp(t, "MODE1_RAW")) { return 16; }
    if (!strcmp(t, "MODE2_RAW")) { return 24; }
    if (!strcmp(t, "MODE2") || !strcmp(t, "MODE2_FORM_MIX")) { return 8; }
    return -1;   /* audio or form 2 only: no file system to read */
}

/* ---------------------------------------------------------------- public */
Chd *chd_open(const char *path, char *why, size_t why_n)
{
    Chd *c = calloc(1, sizeof *c);
    if (!c) { return NULL; }
    c->hunk_no = -1; c->zero_crc = -1;
    c->fd = open(path, O_RDONLY | O_CLOEXEC);
    uint8_t h[124];
    const char *err = NULL;
    if (c->fd < 0 || pread(c->fd, h, 16, 0) != 16) { err = "can't read the file"; }
    else if (memcmp(h, "MComprHD", 8)) { err = "not a CHD file"; }
    else if (be32(h + 12) != 5) { err = "an old CHD version (v3/v4)"; }
    else if (!rd(c, 0, h, sizeof h)) { err = "the header is cut short"; }
    if (!err)
    {
        for (int i = 0; i < 4; i++) { c->comp[i] = be32(h + 16 + 4 * i); }
        c->logical = be64(h + 32); c->mapoff = be64(h + 40); c->metaoff = be64(h + 48);
        c->hunkbytes = be32(h + 56); c->unitbytes = be32(h + 60);
        c->compressed = c->comp[0] != 0;
        bool has_parent = false;
        for (int i = 0; i < 20; i++) { if (h[104 + i]) { has_parent = true; } }
        if (c->hunkbytes == 0 || c->hunkbytes > (1u << 24) || c->unitbytes == 0 || c->logical == 0) { err = "a damaged header"; }
        else if (has_parent) { err = "a CHD that needs a parent file"; }
        else
        {
            uint64_t nh = (c->logical + c->hunkbytes - 1) / c->hunkbytes;
            if (nh > (1u << 26)) { err = "a damaged header"; }
            c->nhunks = (uint32_t)nh;
        }
    }
    if (!err)
    {
        c->hunk = malloc(c->hunkbytes);
        c->tmp = malloc((size_t)c->hunkbytes * 2 + 1024);
        c->tmp2 = malloc(c->hunkbytes);
        if (!c->hunk || !c->tmp || !c->tmp2 || !load_map(c)) { err = "a hunk map that couldn't be read"; }
    }
    if (!err)
    {
        read_meta(c);
        if (c->kind == CHD_CD || c->kind == CHD_GD)
        {
            if (c->unitbytes != CD_FRAME || c->hunkbytes % CD_FRAME) { err = "an unexpected CD layout"; }
            int o = user_offset(c->t1type, &c->t1size);
            if (!err && o < 0) { c->t1size = 0; }
        }
    }
    if (err)
    {
        if (why) { snprintf(why, why_n, "%s", err); }
        chd_close(c);
        return NULL;
    }
    return c;
}

void chd_close(Chd *c)
{
    if (!c) { return; }
    if (c->fd >= 0) { close(c->fd); }
    free(c->map); free(c->hunk); free(c->tmp); free(c->tmp2);
    free(c);
}

int chd_kind(const Chd *c) { return c->kind; }
const char *chd_track1_type(const Chd *c) { return c->t1type; }

long long chd_data_size(const Chd *c)
{
    if (c->kind == CHD_CD || c->kind == CHD_GD) { return (long long)c->t1frames * (c->t1size ? 2048 : CD_DATA); }
    return (long long)c->logical;
}

size_t chd_read(Chd *c, uint64_t off, uint8_t *buf, size_t n)
{
    if (c->kind != CHD_CD && c->kind != CHD_GD) { return read_logical(c, off, buf, n); }
    if (!c->t1size) { return 0; }
    uint32_t dummy;
    int uo = user_offset(c->t1type, &dummy);
    size_t done = 0;
    uint8_t frame[CD_DATA];
    while (done < n)
    {
        uint64_t sec = off / 2048;
        uint32_t in = (uint32_t)(off % 2048);
        if (sec >= c->t1frames) { break; }
        uint64_t at = (uint64_t)(c->t1start + sec) * CD_FRAME;
        if (read_logical(c, at, frame, CD_DATA) != CD_DATA) { break; }
        size_t k = 2048 - in;
        if (k > n - done) { k = n - done; }
        memcpy(buf + done, frame + uo + in, k);
        done += k; off += k;
    }
    return done;
}
