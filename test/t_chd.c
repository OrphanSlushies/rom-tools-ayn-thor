/* test driver: t_chd <file.chd> [out.bin]
   prints the CHD's kind, track 1 type and data size; with out.bin, writes the first 66 KB of the
   disc as ROM Tools reads it (2048-byte sectors), to compare with the image the CHD was made from */
#include "../app/chd.h"
#include <stdio.h>
int main(int argc, char **argv)
{
    char why[200] = "";
    Chd *c = chd_open(argv[1], why, sizeof why);
    if (!c) { printf("open failed: %s\n", why); return 2; }
    static const char *k[] = { "unknown", "cd", "gd", "dvd", "hd" };
    printf("kind=%s track1=%s size=%lld\n", k[chd_kind(c)], chd_track1_type(c), chd_data_size(c));
    int rc = 0;
    if (argc > 2)
    {
        static uint8_t b[0x10800];
        size_t n = chd_read(c, 0, b, sizeof b);
        FILE *f = fopen(argv[2], "wb");
        fwrite(b, 1, n, f);
        fclose(f);
        printf("read=%zu\n", n);
        rc = n == sizeof b ? 0 : 1;
    }
    chd_close(c);
    return rc;
}
