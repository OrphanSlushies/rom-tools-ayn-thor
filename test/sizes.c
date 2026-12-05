/* draws every page at odd window sizes and padded row strides, with buffers sized exactly like Android's */
#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) { }
static void run(UiState *ui, int w, int h, int stride)
{
    size_t n = (size_t)stride * (h > 0 ? h : 1);
    uint32_t *px = malloc(n * 4 + 1);
    Canvas c = { px, w, h, stride, 0, 0, w, h };
    for (int i = 0; i < 2; i++) { ui_frame(ui, &c); }
    /* tap around and press keys so pages and dialogs open */
    for (int k = 0; k < 6; k++) { ui_key(ui, K_DOWN); ui_frame(ui, &c); }
    ui_key(ui, K_A); ui_frame(ui, &c); ui_key(ui, K_B); ui_frame(ui, &c);
    ui_key(ui, K_R1); ui_frame(ui, &c); ui_key(ui, K_R1); ui_frame(ui, &c); ui_key(ui, K_R1); ui_frame(ui, &c);
    for (int y = 40; y < h; y += 211) for (int x = 30; x < w; x += 307) { ui_pointer(ui, P_DOWN, x, y); ui_frame(ui, &c); ui_pointer(ui, P_UP, x, y); ui_frame(ui, &c); ui_key(ui, K_B); ui_frame(ui, &c); }
    free(px);
}
int main(int argc, char **argv)
{
    engine_start(argv[1]);
    usleep(500000);
    int sz[][3] = { {1920,1080,1920}, {1240,1080,1280}, {1240,1080,1248}, {1080,1920,1088}, {1080,1240,1088},
                    {1,1,64}, {64,64,64}, {300,200,320}, {1920,1,1920}, {1,1080,64}, {2400,1080,2432}, {960,540,960}, {0,0,64}, {1240,1080,1240} };
    for (int pass = 0; pass < 2; pass++)
    {
        g_has_access = pass == 1;
        UiState *ui = ui_new();
        for (unsigned i = 0; i < sizeof sz / sizeof sz[0]; i++) { fprintf(stderr, "size %dx%d/%d access=%d\n", sz[i][0], sz[i][1], sz[i][2], pass); run(ui, sz[i][0], sz[i][1], sz[i][2]); }
        /* same UiState across resizes (window moved between screens) */
    }
    printf("ok\n");
    return 0;
}
