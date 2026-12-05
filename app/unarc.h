/* unarc: .7z and .rar unpacking (no external tools). Shared pieces live in unarc.c. */
#pragma once
#include "plat.h"

enum { UA_OK = 0, UA_ERR = -1, UA_STOP = -2, UA_UNSUPPORTED = -3, UA_PASSWORD = -4, UA_MISSING = -5 };

typedef struct {
    void (*on_name)(void *ctx, const char *name, long long size, bool dir);   /* listing */
    void (*on_bytes)(void *ctx, long long n);                                /* extraction progress */
    volatile int *stop;
    void *ctx;
    char msg[200];                                                           /* reason on failure */
    /* peek mode (ua_extract): nothing is written to disk; peek_cap bytes of the entry named peek_name,
       starting peek_skip bytes in, land in peek_buf (peek_len), then unpacking stops early with UA_STOP */
    const char *peek_name; uint8_t *peek_buf; size_t peek_cap, peek_len; long long peek_skip;
} UaJob;

/* vols: the parts in order (one path for a single archive). */
int ua_list(const char *const *vols, int n, UaJob *job);
int ua_extract(const char *const *vols, int n, const char *outdir, UaJob *job);

/* ---------------------------------------------------------------- internal */
typedef struct { int fd; long long size, start; } UaVol;
typedef struct { UaVol *v; int n; long long total; } UaSet;   /* volumes seen as one byte range */
bool ua_set_open(UaSet *s, const char *const *paths, int n);
void ua_set_close(UaSet *s);
long long ua_set_read(UaSet *s, long long off, void *buf, long long len);   /* bytes read */

/* buffered sequential reader over a list of (offset, length) pieces of a set */
typedef struct { long long off, len; } UaPiece;
typedef struct {
    UaSet *set; UaPiece *pc; int npc, cur; long long pos;   /* pos within current piece */
    uint8_t *buf; size_t bpos, blen; bool eof; long long total_read;
} UaIn;
void ua_in_init(UaIn *in, UaSet *set, UaPiece *pieces, int n);
void ua_in_free(UaIn *in);
size_t ua_in_fill(UaIn *in);
static inline int ua_in_byte(UaIn *in)
{
    if (in->bpos == in->blen && !ua_in_fill(in)) { in->eof = true; return 0; }
    return in->buf[in->bpos++];
}
size_t ua_in_read(UaIn *in, void *dst, size_t n);

/* output files */
#define MAXPATH_UA 1024
typedef struct {
    const char *outdir; UaJob *job;
    int fd; char path[MAXPATH_UA]; long long left, pos; uint32_t crc; bool has_crc; uint32_t want_crc;
} UaOut;
bool ua_safe_path(const char *outdir, const char *name, char *out, size_t n);   /* rejects .. and absolute */
int ua_mkdirs(const char *path);
int ua_out_open(UaOut *o, const char *name, long long size);
int ua_out_write(UaOut *o, const uint8_t *p, size_t n);
int ua_out_close(UaOut *o, bool check_crc, uint32_t crc);
uint32_t ua_crc32(uint32_t crc, const void *p, size_t n);
void ua_utf16_to_utf8(const uint16_t *w, size_t n, char *out, size_t cap);

int ua_lzma_mem(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn, unsigned lc, unsigned lp, unsigned pb, uint32_t dict);
int ua_7z_list(UaSet *s, UaJob *job);
int ua_7z_extract(UaSet *s, const char *outdir, UaJob *job);
int ua_rar_run(const char *const *vols, int n, const char *outdir, UaJob *job);   /* outdir NULL = list */
