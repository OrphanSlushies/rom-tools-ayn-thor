/* renders the very first screen a new install shows (no file access yet), at both sizes, under valgrind */
#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) { printf("request access\n"); }
int main(void)
{
    mkdir("/tmp/fl", 0755);
    engine_start("/tmp/fl");
    usleep(300000);
    g_has_access = false;
    int W[2] = { 1920, 1240 };
    for (int s = 0; s < 2; s++)
    {
        UiState *ui = ui_new();
        Canvas c = { calloc((size_t)W[s] * 1080, 4), W[s], 1080, W[s], 0, 0, W[s], 1080 };
        for (int i = 0; i < 3; i++) { ui_frame(ui, &c); }
        char f[64]; snprintf(f, sizeof f, "/tmp/first_%d.ppm", W[s]);
        FILE *o = fopen(f, "wb"); fprintf(o, "P6\n%d %d\n255\n", W[s], 1080);
        for (int i = 0; i < W[s] * 1080; i++) { uint32_t v = c.px[i]; fputc(v & 255, o); fputc((v >> 8) & 255, o); fputc((v >> 16) & 255, o); }
        fclose(o);
        /* tap the button */
        ui_pointer(ui, P_DOWN, 300, 700); ui_frame(ui, &c); ui_pointer(ui, P_UP, 300, 700); ui_frame(ui, &c);
    }
    printf("ok\n");
    return 0;
}
