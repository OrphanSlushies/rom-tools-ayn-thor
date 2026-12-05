#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) { }
int main(void)
{
    engine_start("/tmp/fl"); usleep(300000);
    int W[2] = { 1920, 1240 };
    for (int s = 0; s < 2; s++)
    {
        g_crash_report = "ROM Tools 1.2.5 crashed: SIGSEGV code 1\nstep: window: first frame\nfault address: 0x7a3c001000\npc: lib+0x21a4c   lr: lib+0x219f0\nstack:\n  lib+0x2207c  lib+0x22a10  0x7d1c2e8f40\n  0x7d1c2e9a18  0x7d1c2d0c3c\n";
        UiState *ui = ui_new();
        Canvas c = { calloc((size_t)W[s] * 1080, 4), W[s], 1080, W[s], 0, 0, W[s], 1080 };
        for (int i = 0; i < 3; i++) { ui_frame(ui, &c); }
        char f[64]; snprintf(f, sizeof f, "/tmp/crash_%d.ppm", W[s]);
        FILE *o = fopen(f, "wb"); fprintf(o, "P6\n%d %d\n255\n", W[s], 1080);
        for (int i = 0; i < W[s] * 1080; i++) { uint32_t v = c.px[i]; fputc(v & 255, o); fputc((v >> 8) & 255, o); fputc((v >> 16) & 255, o); }
        fclose(o);
        ui_key(ui, K_B); ui_frame(ui, &c);
        printf("after back: %s\n", g_crash_report ? "still shown" : "dismissed");
    }
    return 0;
}
