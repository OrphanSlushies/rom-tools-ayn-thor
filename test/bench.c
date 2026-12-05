#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) {}
int main(int argc, char **argv)
{
    engine_start("/tmp/rt/data");
    usleep(500000);
    pthread_mutex_lock(&E.mu);
    snprintf(E.cfg.downloads, MAXP, "/tmp/rt/storage/emulated/0/Download"); snprintf(E.cfg.int_roms, MAXP, "/tmp/rt/storage/emulated/0/Roms");
    E.cfg.auto_sort = false; engine_scan_library(); pthread_mutex_unlock(&E.mu);
    usleep(800000);
    UiState *ui = ui_new();
    ui_open_page(ui, 1);
    Canvas c = { calloc(1920 * 1080, 4), 1920, 1080, 1920, 0, 0, 1920, 1080 };
    ui_frame(ui, &c);
    double t = now_s();
    ui_pointer(ui, P_DOWN, 1000, 800);
    for (int i = 0; i < 60; i++) { ui_pointer(ui, P_MOVE, 1000, 800 - i * 5); ui_frame(ui, &c); }
    printf("%.1f ms per frame (1920x1080, scrolling library)\n", (now_s() - t) / 60 * 1000);
    return 0;
}
