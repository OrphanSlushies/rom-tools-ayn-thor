/* chd: just enough of MAME's CHD v5 format to read the start of a disc image (to tell its system apart).
   Supported: v5 files, compressed (cdlz, cdzl, lzma, zlib codecs, plus raw and self-reference hunks)
   or uncompressed. Not supported (the caller falls back to the file name): v3/v4 files, parent CHDs,
   and hunks stored with FLAC, Huffman or Zstandard. */
#pragma once
#include "plat.h"

enum { CHD_UNKNOWN = 0, CHD_CD, CHD_GD, CHD_DVD, CHD_HD };

typedef struct Chd Chd;
Chd *chd_open(const char *path, char *why, size_t why_n);   /* NULL on failure (why says what) */
void chd_close(Chd *c);
int chd_kind(const Chd *c);
/* the disc's data as 2048-byte sectors: track 1 of a CD (cooked, whatever its sector format), the
   whole image of a DVD. Returns the bytes read (0 past the end or on an unsupported hunk). */
size_t chd_read(Chd *c, uint64_t off, uint8_t *buf, size_t n);
long long chd_data_size(const Chd *c);
const char *chd_track1_type(const Chd *c);                 /* "MODE2_RAW", "MODE1", "AUDIO"... ("" if not a CD) */
