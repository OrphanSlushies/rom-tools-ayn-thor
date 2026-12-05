/* the one-off screens, at any scale: first launch, crash report, filtered picker, archive details, delete progress */
#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) { }
static int SC = 1;
static void save(UiState *ui, int w, int h, const char *name)
{
    w *= SC; h *= SC;
    Canvas c = { calloc((size_t)w * h, 4), w, h, w, 0, 0, w, h };
    for (int i = 0; i < 4; i++) { if (!ui_frame(ui, &c)) { break; } }
    FILE *f = fopen(name, "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { uint32_t v = c.px[i]; fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); }
    fclose(f); free(c.px);
}
static int find(const char *part) { for (int i = 0; i < E.ndl; i++) { if (strstr(E.dl[i].name, part)) { return i; } } return 0; }
int main(int argc, char **argv)
{
    if (getenv("HD_SCALE")) { SC = atoi(getenv("HD_SCALE")); }
    engine_start(argv[1]); usleep(1500000);
    pthread_mutex_lock(&E.mu);
    E.cfg.auto_sort = false; snprintf(E.cfg.downloads, MAXP, "/storage/emulated/0/Download");
    snprintf(E.cfg.int_roms, MAXP, "/storage/emulated/0/Roms"); snprintf(E.cfg.sd_roms, MAXP, "/storage/3A1F-0C42/Roms");
    engine_refresh(); engine_scan_library();
    pthread_mutex_unlock(&E.mu);
    usleep(3000000);
    int W[2] = { 1920, 1240 }; const char *nm[2] = { "top", "bottom" };
    for (int s = 0; s < 2; s++)
    {
        char f[96];
        /* first launch */
        g_has_access = false;
        UiState *ui = ui_new(); ui_set_screens(ui, 2, s, true);
        snprintf(f, sizeof f, "%s_first_launch.ppm", nm[s]); save(ui, W[s], 1080, f);
        g_has_access = true;
        /* crash report */
        g_crash_report = "ROM Tools 1.3.1 crashed: SIGSEGV code 1\nstep: window: first frame\nfault address: 0x7a3c001000\npc: lib+0x21a4c   lr: lib+0x219f0\nstack:\n  lib+0x2207c  lib+0x22a10  0x7d1c2e8f40\n  0x7d1c2e9a18  0x7d1c2d0c3c\n";
        ui = ui_new(); ui_set_screens(ui, 2, s, true);
        snprintf(f, sizeof f, "%s_crash_report.ppm", nm[s]); save(ui, W[s], 1080, f);
        g_crash_report = NULL;
        /* archive details + filtered picker */
        ui = ui_new(); ui_set_screens(ui, 2, s, true); save(ui, W[s], 1080, "/dev/null");
        pthread_mutex_lock(&E.mu); ui_debug_open(ui, 1, find("Mystery Disc")); pthread_mutex_unlock(&E.mu);
        snprintf(f, sizeof f, "%s_skipped_details.ppm", nm[s]); save(ui, W[s], 1080, f);
        pthread_mutex_lock(&E.mu); ui_debug_open(ui, 2, 0); pthread_mutex_unlock(&E.mu);
        snprintf(f, sizeof f, "%s_picker_ciso.ppm", nm[s]); save(ui, W[s], 1080, f);
        /* delete progress on the library */
        ui = ui_new(); ui_set_screens(ui, 2, s, true); ui_open_page(ui, 1);
        pthread_mutex_lock(&E.mu);
        Progress *p = &E.prog; p->busy = true; p->indeterminate = false; p->area = PA_LIB;
        snprintf(p->label, sizeof p->label, "Deleting"); snprintf(p->detail, sizeof p->detail, "0400486024DEC000-work");
        p->total = 0; p->done = 0; p->files_total = 42912; p->files_done = 12403; p->t0 = now_s() - 38;
        pthread_mutex_unlock(&E.mu);
        snprintf(f, sizeof f, "%s_library_deleting.ppm", nm[s]); save(ui, W[s], 1080, f);
        pthread_mutex_lock(&E.mu); p->busy = false; pthread_mutex_unlock(&E.mu);
    }
    printf("ok\n");
    return 0;
}
