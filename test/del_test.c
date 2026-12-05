#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) { }
int main(int argc, char **argv)
{
    engine_start(argv[1]); usleep(800000);
    pthread_mutex_lock(&E.mu);
    snprintf(E.cfg.int_roms, MAXP, "%s", argv[2]); E.cfg.sd_roms[0] = 0; E.cfg.auto_sort = false;
    pthread_mutex_unlock(&E.mu);
    engine_delete_entry("switch2", 0, "big-work");
    int stop_at = argc > 3 ? atoi(argv[3]) : -1;
    double t0 = now_s(); int last = -1;
    for (;;)
    {
        usleep(20000);
        pthread_mutex_lock(&E.mu);
        bool busy = E.prog.busy; int d = E.prog.files_done, t = E.prog.files_total, area = E.prog.area; bool ind = E.prog.indeterminate;
        pthread_mutex_unlock(&E.mu);
        if (busy && d != last) { printf("progress %d / %d  area=%s indet=%d\n", d, t, area == PA_LIB ? "library" : "sort", ind); last = d; }
        if (busy && stop_at >= 0 && d >= stop_at) { engine_stop(); stop_at = -1; }
        if (!busy && now_s() - t0 > 1.0) { break; }
    }
    pthread_mutex_lock(&E.mu); printf("log: %s\n", E.log[(E.log_head + LOGN - 1) % LOGN]); pthread_mutex_unlock(&E.mu);
    return 0;
}
