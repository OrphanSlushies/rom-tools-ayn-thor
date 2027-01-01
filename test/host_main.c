/* Desktop test run: real engine on a fake storage tree, frames written as PPM files. */
#include "../app/ui.h"
#include "../app/engine.h"
#include <stdio.h>
void plat_request_access(void) {}
#include "../app/art.h"
#include "../app/backup.h"
/* the network, for the tests: a URL is the file of the same name in $ROMTOOLS_FAKE_NET */
int plat_fetch(const char *url, const char *dest, void (*progress)(long long, long long))
{
    const char *dir = getenv("ROMTOOLS_FAKE_NET"), *nm = strrchr(url, '/');
    if (!dir || !nm) { return -1; }
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", dir, nm + 1);
    FILE *in = fopen(p, "rb"), *out = in ? fopen(dest, "wb") : NULL;
    if (!out) { if (in) { fclose(in); } return -1; }
    char buf[65536]; size_t n; long long done = 0;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) { fwrite(buf, 1, n, out); done += (long long)n; if (progress) { progress(done, done); } }
    fclose(in); fclose(out);
    return 0;
}
/* Android's side of the backups, for the tests: $ROMTOOLS_FAKE_APPS is the app list; root commands run through $ROMTOOLS_FAKE_ROOT */
char *plat_java(const char *what, const char *arg)
{
    const char *apps = getenv("ROMTOOLS_FAKE_APPS"), *root = getenv("ROMTOOLS_FAKE_ROOT");
    if (!strcmp(what, "apps") && apps) { char *b = calloc(1, 20000); FILE *f = fopen(apps, "rb"); if (f) { if (fread(b, 1, 19999, f) == 0) { } fclose(f); } return b; }
    if (!strcmp(what, "root") && root)
    {
        if (!strcmp(arg, "id -u")) { return strdup("0"); }
        char *cmd = malloc(strlen(root) + strlen(arg) + 40);
        sprintf(cmd, "%s '%s'", root, arg);
        if (system(cmd) != 0) { }
        free(cmd);
        return strdup("");
    }
    return !strcmp(what, "schedule") ? strdup("on") : NULL;
}
/* pictures, for the tests: binary PPM (P6), scaled to fit */
uint32_t *plat_decode_image(const char *path, int maxw, int maxh, int *w, int *h)
{
    FILE *f = fopen(path, "rb");
    if (!f) { return NULL; }
    int iw, ih, mx;
    if (fscanf(f, "P6 %d %d %d", &iw, &ih, &mx) != 3 || iw <= 0 || ih <= 0 || iw > 4096 || ih > 4096) { fclose(f); return NULL; }
    fgetc(f);
    unsigned char *rgb = malloc((size_t)iw * ih * 3);
    if (fread(rgb, 3, (size_t)iw * ih, f) != (size_t)iw * ih) { free(rgb); fclose(f); return NULL; }
    fclose(f);
    float k = (float)maxw / iw < (float)maxh / ih ? (float)maxw / iw : (float)maxh / ih;
    if (k > 1) { k = 1; }
    int tw = (int)(iw * k + 0.5f), th = (int)(ih * k + 0.5f);
    uint32_t *px = malloc(sizeof(uint32_t) * (size_t)tw * th);
    for (int y = 0; y < th; y++)
    {
        for (int x = 0; x < tw; x++)
        {
            const unsigned char *s = rgb + ((size_t)(y * ih / th) * iw + (size_t)(x * iw / tw)) * 3;
            px[(size_t)y * tw + x] = 0xff000000u | s[0] | (s[1] << 8) | ((uint32_t)s[2] << 16);
        }
    }
    free(rgb);
    *w = tw; *h = th;
    return px;
}
/* small copies, for the tests: the picture scaled to fit, written back as a PPM */
int plat_make_thumb(const char *src, const char *dst, int maxw, int maxh)
{
    int w, h;
    uint32_t *px = plat_decode_image(src, maxw, maxh, &w, &h);
    if (!px) { return -1; }
    FILE *f = fopen(dst, "wb");
    if (!f) { free(px); return -1; }
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; i++) { fputc(px[i] & 255, f); fputc((px[i] >> 8) & 255, f); fputc((px[i] >> 16) & 255, f); }
    fclose(f); free(px);
    return 0;
}
static int art_wait_ready(void)
{
    for (int i = 0; i < 600; i++)
    {
        usleep(50000);
        pthread_mutex_lock(&E.mu);
        int st = g_art.state;
        pthread_mutex_unlock(&E.mu);
        if (i > 4 && (st == ART_READY || st == ART_FAILED || st == ART_OFF)) { return st; }
    }
    return -1;
}
static void wait_idle(void)
{
    for (int i = 0; i < 400; i++)
    {
        usleep(30000);
        pthread_mutex_lock(&E.mu);
        bool busy = E.prog.busy;
        pthread_mutex_unlock(&E.mu);
        if (!busy && i > 10) { break; }
    }
}
static UiState *cur;
static int SC = 1;   /* HD_SCALE=2: render at twice the size (3840x2160 / 2480x2160) */
static void shot(int w, int h, const char *name)
{
    w *= SC; h *= SC;
    Canvas c = { calloc((size_t)w * h, 4), w, h, w, 0, 0, w, h };
    for (int i = 0; i < 4; i++) { if (!ui_frame(cur, &c)) { break; } }
    FILE *f = fopen(name, "wb");
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { uint32_t v = c.px[i]; fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); }
    fclose(f);
    free(c.px);
}
int main(int argc, char **argv)
{
    const char *root = argv[1], *mode = argc > 2 ? argv[2] : "shots";
    if (getenv("HD_SCALE")) { SC = atoi(getenv("HD_SCALE")); if (SC < 1) { SC = 1; } }
    if (getenv("SYSLIGHT")) { g_sys_dark = false; }   /* render as if Android were in light mode */
    char p[1024];
    snprintf(p, sizeof p, "%s/data", root); mkdir(p, 0755);
    engine_start(p);
    wait_idle();
    pthread_mutex_lock(&E.mu);
    /* the mock storage tree lives under <root>/storage (STORAGE_ROOT must be <root>/storage for the SD card) */
    snprintf(E.cfg.downloads, MAXP, "%s/storage/emulated/0/Download", root);
    snprintf(E.cfg.int_roms, MAXP, "%s/storage/emulated/0/Roms", root);
    E.cfg.sd_roms[0] = 0;
    E.cfg.auto_sort = !strcmp(mode, "shots") || !strcmp(mode, "showcase");
    E.cfg.extract_zips = false;
    E.cfg.delete_archives = getenv("DELARC") != NULL;
    E.cfg.move_unknown = getenv("MOVEUNK") != NULL;
    E.cfg.sort_apks = getenv("SORTAPK") != NULL;
    E.cfg.style = getenv("GLASS") != NULL;   /* render the Glass UI Kit style */
    engine_refresh();
    engine_scan_library();
    pthread_mutex_unlock(&E.mu);
    wait_idle(); usleep(300000); wait_idle();

    /* the Backups page: "backups" draws it and its dialogs, "bkrun <words>" presses the buttons */
    if (!strcmp(mode, "backups"))
    {
        static const struct { int w; const char *n; } v[2] = { { 1920, "top" }, { 1240, "bottom" } };
        for (int k = 0; k < 2; k++)
        {
            cur = ui_new(); ui_set_screens(cur, 2, k, false);
            char nm[64];
            ui_open_page(cur, 5);
            snprintf(nm, sizeof nm, "bk_%s_page.ppm", v[k].n); shot(v[k].w, 1080, nm);
            for (int m = 12; m <= 15; m++)
            {
                for (int a = 0; a < 3; a++)
                {
                    pthread_mutex_lock(&E.mu); ui_debug_open(cur, m, a); pthread_mutex_unlock(&E.mu);
                    snprintf(nm, sizeof nm, "bk_%s_%d_%d.ppm", v[k].n, m, a); shot(v[k].w, 1080, nm);
                    ui_key(cur, K_B); shot(v[k].w, 1080, "/dev/null"); ui_key(cur, K_B); shot(v[k].w, 1080, "/dev/null");
                }
            }
        }
        return 0;
    }
    if (!strcmp(mode, "bkrun"))
    {
        E.visible = true;
        for (int i = 0; i < 100 && !g_bk.ready; i++) { usleep(50000); }
        sleep(2);
        pthread_mutex_lock(&E.mu);
        if (!strcmp(argv[3], "auto")) { bk_set_auto(true); }
        if (!strcmp(argv[3], "off")) { bk_set_off(argv[4], true); }
        if (!strcmp(argv[3], "now")) { bk_now(argc > 4 ? argv[4] : NULL); }
        if (!strcmp(argv[3], "restore")) { bk_restore(argv[4], argc > 5 ? atol(argv[5]) : 0); }
        if (!strcmp(argv[3], "restoreall")) { bk_restore_all(argc > 4); }
        if (!strcmp(argv[3], "forget")) { bk_forget(argv[4]); }
        pthread_mutex_unlock(&E.mu);
        for (int i = 0; i < 300; i++) { usleep(100000); pthread_mutex_lock(&E.mu); bool r = g_bk.running; pthread_mutex_unlock(&E.mu); if (!r && i > 10) { break; } }
        usleep(700000);
        pthread_mutex_lock(&E.mu);
        printf("root %d card %d auto %d last %s saved %d same %d failed %d text %s\n", g_bk.root, g_bk.card, g_bk.automatic, g_bk.last_mode, g_bk.last_saved, g_bk.last_same, g_bk.last_failed, g_bk.last_text);
        for (int i = 0; i < g_bk.n; i++) { BkApp *a = &g_bk.app[i]; printf("%s|%s|%d|%lld|%d|%d|%s\n", a->pkg, a->name, a->when > 0, a->bytes, a->installed, a->off, a->problem); }
        for (int i = 0; i < E.log_count; i++) { printf("log %s\n", log_line(i)); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }

    if (!strcmp(mode, "showcase"))
    {
        pthread_mutex_lock(&E.mu);
        static const char *lines[] = {
            "Auto-sort on",
            "Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba  ->  SD card / gba",
            "Chrono Trigger (USA).zip  ->  SD card / snes",
            "The Legend of Zelda - Tears of the Kingdom [0100F2C0115B6000][v0].nsp  ->  Internal / switch",
            "Pokemon Ruby Version (USA).7z  (unpacked, 1 file)  ->  SD card / gba",
            "Final Fantasy VII (USA) (Disc 1) PSX.7z  (unpacked, 2 files)  ->  SD card / psx",
            "Crash Bandicoot (USA) PSX.chd  ->  SD card / psx",
            "Mario Kart 8 Deluxe [NSP].rar  (unpacked, 1 file)  ->  Internal / switch",
            "Mystery Download 2.bin  ->  Internal / _Unsorted",
            "gba: moved 3 files to the SD card",
            "Sorted 9 files.",
            "Metroid Prime (USA).rvz  ->  SD card / gc",
        };
        for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) { engine_log("%s", lines[i]); }
        E.sorted_count = 10;
        Progress *p = &E.prog;
        p->busy = true; p->indeterminate = false; p->area = PA_SORT;
        snprintf(E.cfg.sd_roms, MAXP, "/storage/3A1F-0C42/Roms");   /* as on the device, not the test folder */
        snprintf(E.cfg.downloads, MAXP, "/storage/emulated/0/Download");
        snprintf(E.cfg.int_roms, MAXP, "/storage/emulated/0/Roms");
        snprintf(p->label, sizeof p->label, "Auto-sorting new downloads");
        snprintf(p->detail, sizeof p->detail, "Metroid Prime 2 - Echoes (USA).part1.rar");
        p->total = 1468006400LL; p->done = 917504000LL; p->files_total = 3; p->files_done = 1;
        p->t0 = now_s() - 11.2;
        pthread_mutex_unlock(&E.mu);
        UiState *top = cur = ui_new(), *bot = ui_new();
        ui_set_screens(top, 2, 0, true); ui_set_screens(bot, 2, 1, true);
        ui_open_page(top, 0); shot(1920, 1080, "show_top_sort.ppm");
        ui_open_page(top, 2); shot(1920, 1080, "show_top_activity.ppm");
        ui_open_page(top, 1); shot(1920, 1080, "show_top_library.ppm");
        cur = bot;
        ui_open_page(bot, 1); shot(1240, 1080, "show_bottom_library.ppm");
        ui_open_page(bot, 0); shot(1240, 1080, "show_bottom_sort.ppm");
        pthread_mutex_lock(&E.mu); p->busy = false; pthread_mutex_unlock(&E.mu);
        pthread_mutex_lock(&E.mu); ui_debug_open(bot, 1, 2); pthread_mutex_unlock(&E.mu); shot(1240, 1080, "show_bottom_unpack.ppm");
        ui_key(bot, K_B); shot(1240, 1080, "/dev/null");
        ui_set_screens(bot, 2, 1, false);
        pthread_mutex_lock(&E.mu); ui_debug_open(bot, 5, 0); pthread_mutex_unlock(&E.mu); shot(1240, 1080, "show_bottom_screens.ppm");
        cur = top;
        ui_open_page(top, 3);
        ui_pointer(top, P_DOWN, 1300 * SC, 950 * SC); shot(1920, 1080, "/dev/null");
        for (int k = 1; k <= 20; k++) { ui_pointer(top, P_MOVE, 1300 * SC, (950 - k * 32) * SC); }
        ui_pointer(top, P_UP, 1300 * SC, 310 * SC);
        shot(1920, 1080, "show_top_settings.ppm");
        /* 1.6 and 1.7 screens: Sort preview, Undo, Settings > Look */
        pthread_mutex_lock(&E.mu);
        E.total_b[0] = 256LL << 30; E.total_b[1] = 512LL << 30;
        E.free_b[0] = 61LL << 30; E.free_b[1] = 214LL << 30;
        {
            static const char *names[] = { "Chrono Trigger (USA).zip", "Final Fantasy VII (USA) (Disc 1).7z", "Metroid Prime (USA).rvz",
                                           "Pokemon - Emerald Version (USA, Europe).zip", "Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba",
                                           "The Legend of Zelda - Tears of the Kingdom [0100F2C0115B6000][v0].nsp" };
            static const int files[] = { 1, 2, 1, 1, 1, 1 };
            UndoInfo *u = &E.undo;
            memset(u, 0, sizeof *u);
            u->avail = true; u->when = (long)time(NULL) - 180; snprintf(u->label, sizeof u->label, "Sort now");
            u->nitems = 7; u->nok = 6; u->nfiles = 7;
            for (int i = 0; i < 6; i++) { snprintf(u->items[i].name, sizeof u->items[i].name, "%s", names[i]); u->items[i].ok = true; u->items[i].files = files[i]; }
            snprintf(u->items[6].name, sizeof u->items[6].name, "Pokemon Ruby Version (USA).7z");
            snprintf(u->items[6].why, sizeof u->items[6].why, "The original archive was deleted after unpacking");
        }
        pthread_mutex_unlock(&E.mu);
        cur = top;
        ui_open_page(top, 0); shot(1920, 1080, "/dev/null");
        pthread_mutex_lock(&E.mu); ui_debug_open(top, 6, 0); pthread_mutex_unlock(&E.mu); shot(1920, 1080, "show_top_preview.ppm");
        ui_key(top, K_B); shot(1920, 1080, "/dev/null");
        ui_open_page(top, 2); shot(1920, 1080, "show_top_activity_undo.ppm");
        cur = bot;
        ui_set_screens(bot, 2, 1, true);
        ui_open_page(bot, 2); shot(1240, 1080, "/dev/null");
        pthread_mutex_lock(&E.mu); ui_debug_open(bot, 7, 0); pthread_mutex_unlock(&E.mu); shot(1240, 1080, "show_bottom_undo.ppm");
        ui_key(bot, K_B); shot(1240, 1080, "/dev/null");
        ui_open_page(bot, 0); pthread_mutex_lock(&E.mu); ui_debug_open(bot, 6, 0); pthread_mutex_unlock(&E.mu); shot(1240, 1080, "show_bottom_preview.ppm");
        ui_key(bot, K_B); shot(1240, 1080, "/dev/null");
        /* Settings scrolled down to Look */
        cur = top;
        ui_open_page(top, 3);
        for (int r = 0; r < 3; r++)
        {
            ui_pointer(top, P_DOWN, 1300 * SC, 1000 * SC); shot(1920, 1080, "/dev/null");
            for (int k = 1; k <= 24; k++) { ui_pointer(top, P_MOVE, 1300 * SC, (1000 - k * 30) * SC); }
            ui_pointer(top, P_UP, 1300 * SC, 280 * SC);
        }
        shot(1920, 1080, "show_top_settings_look.ppm");
        return 0;
    }
    if (!strcmp(mode, "auto"))
    {
        /* auto-sort as on the device (app open and visible) for a few seconds, then the log */
        pthread_mutex_lock(&E.mu); E.cfg.auto_sort = true; E.visible = true; pthread_mutex_unlock(&E.mu);
        usleep(6000000); wait_idle();
        pthread_mutex_lock(&E.mu); E.visible = false;
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "scan") || !strcmp(mode, "sortonly") || !strcmp(mode, "undo"))
    {
        /* scan: the downloads list as the app sees it; sortonly: Sort now; undo: Undo last sort.
           Each prints the activity log, then the downloads list and the undo summary */
        if (strcmp(mode, "scan"))
        {
            pthread_mutex_lock(&E.mu);
            if (!strcmp(mode, "undo")) { engine_undo_last(); } else { engine_sort_all(); }
            pthread_mutex_unlock(&E.mu);
            usleep(300000); wait_idle(); usleep(200000); wait_idle();
        }
        pthread_mutex_lock(&E.mu); engine_refresh(); pthread_mutex_unlock(&E.mu);
        usleep(300000); wait_idle();
        pthread_mutex_lock(&E.mu);
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        static const char *kinds[] = { "rom", "extract", "unsorted", "wait", "archive", "part", "unpack", "parts", "skip", "ignore" };
        for (int i = 0; i < E.ndl; i++)
        {
            DlItem *it = &E.dl[i];
            printf("DL\t%s\t%s\t%s\t%s\t%lld\t%d\t%s\t%d\n", it->name, kinds[it->kind], it->sys >= 0 ? g_systems[it->sys].folder : "-",
                   it->storage == ST_SD ? "sd" : "int", it->need, it->nofit, it->note, it->held);
        }
        printf("UNDO\t%d\t%s\t%d\t%d\t%d\n", E.undo.avail, E.undo.label, E.undo.nitems, E.undo.nok, E.undo.nfiles);
        for (int i = 0; i < E.undo.nitems && i < UNDO_MAX; i++) { printf("UNDOITEM\t%s\t%d\t%s\n", E.undo.items[i].name, E.undo.items[i].ok, E.undo.items[i].why); }
        printf("CACHEHITS\t%d\n", g_cache_hits);
        printf("SD\t%s\n", E.cfg.sd_roms);
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "moveself") || !strcmp(mode, "fileas"))
    {
        /* moveself: Library > a file and a folder in gba > "Move to which system?" > GBA (where they already are)
           fileas: Downloads > pics.zip > "File it under..." > GBA, with "Unzip" on */
        pthread_mutex_lock(&E.mu);
        if (!strcmp(mode, "moveself"))
        {
            engine_move_entry("gba", ST_INT, "game.gba", "gba", ST_INT);
            engine_move_entry("gba", ST_INT, "Pack", "GBA", ST_INT);
        }
        else { E.cfg.extract_zips = true; engine_sort_one("pics.zip", sys_by_folder("gba")); }
        pthread_mutex_unlock(&E.mu);
        usleep(300000); wait_idle(); usleep(200000); wait_idle();
        pthread_mutex_lock(&E.mu);
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "browse") || !strcmp(mode, "delpath"))
    {
        /* browse <path>: the Storage page's list of that folder, sizes included.
           delpath <path>...: deletes each one as the Storage page's Delete button does, then lists the log and deletions */
        pthread_mutex_lock(&E.mu); engine_refresh(); pthread_mutex_unlock(&E.mu);
        usleep(200000); wait_idle();
        for (int i = 3; i < argc; i++)
        {
            pthread_mutex_lock(&E.mu);
            char why[200] = "";
            bool ok = deletable_path(argv[i], why, sizeof why);
            printf("CAN\t%s\t%d\t%s\n", argv[i], ok, why);
            if (!strcmp(mode, "browse")) { engine_browse(argv[i], true); } else { engine_delete_path(argv[i]); }
            pthread_mutex_unlock(&E.mu);
            for (int k = 0; k < 200; k++)
            {
                usleep(30000);
                pthread_mutex_lock(&E.mu);
                bool done = !E.prog.busy && E.br_valid && !E.br_sizing && k > 5;
                pthread_mutex_unlock(&E.mu);
                if (done) { break; }
            }
        }
        pthread_mutex_lock(&E.mu);
        printf("BRPATH\t%s\t%d\n", E.br_path, E.br_games);
        for (int i = 0; i < E.nbr; i++) { char g[300]; game_name(g, sizeof g, E.br[i].name); printf("BR\t%s\t%d\t%d\t%lld\t%d\t%s\t%s\t%d\n", E.br[i].name, E.br[i].dir, E.br[i].sized, E.br[i].bytes, E.br[i].files, E.br[i].sys >= 0 ? g_systems[E.br[i].sys].folder : "-", g, E.br[i].dir ? folder_kind(E.br[i].name) : 0); }
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        for (int i = 0; i < E.ndels; i++) { printf("DEL\t%s\t%lld\t%d\t%d\n", E.dels[i].path, E.dels[i].bytes, E.dels[i].files, E.dels[i].ok); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "libdel"))
    {
        /* libdel <folder> <storage 0|1> <name>...: deletes as a system's page in the Library does */
        pthread_mutex_lock(&E.mu); engine_refresh(); pthread_mutex_unlock(&E.mu);
        usleep(200000); wait_idle();
        for (int i = 5; i < argc; i++)
        {
            pthread_mutex_lock(&E.mu); engine_delete_entry(argv[3], atoi(argv[4]), argv[i]); pthread_mutex_unlock(&E.mu);
            usleep(200000); wait_idle();
        }
        pthread_mutex_lock(&E.mu); engine_scan_library(); pthread_mutex_unlock(&E.mu);
        usleep(200000); wait_idle();
        pthread_mutex_lock(&E.mu);
        for (int i = 0; i < E.nlib; i++) { printf("LIB\t%s\t%d\t%d\n", E.lib[i].folder, E.lib[i].games[0], E.lib[i].games[1]); }
        printf("LIBVALID\t%d\n", E.lib_valid);
        for (int i = 0; i < E.ndir; i++) { printf("DIR\t%s\t%d\n", E.dir[i].name, E.dir[i].storage); }
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        for (int i = 0; i < E.ndels; i++) { printf("DEL\t%s\t%lld\t%d\t%d\n", E.dels[i].path, E.dels[i].bytes, E.dels[i].files, E.dels[i].ok); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "art"))
    {
        /* art <name>...: turns box art on (the game list comes from $ROMTOOLS_FAKE_NET), then asks for the
           cover of each name as a Game Boy Advance game. KEY lines: the title key of each name */
        for (int i = 3; i < argc; i++) { char g[300], k[300]; game_name(g, sizeof g, argv[i]); title_key(k, sizeof k, g); printf("KEY\t%s\t%s\n", argv[i], k); }
        for (int i = 0; i < 200; i++) { pthread_mutex_lock(&E.mu); bool st = g_art.started; pthread_mutex_unlock(&E.mu); if (st) { break; } usleep(20000); }
        pthread_mutex_lock(&E.mu);
        bool again = getenv("ART_AGAIN") != NULL || g_art.state != ART_READY;
        E.cfg.art = true;
        if (again) { art_get_list(); }
        pthread_mutex_unlock(&E.mu);
        int st = art_wait_ready();
        pthread_mutex_lock(&E.mu);
        printf("ART\t%d\t%d\t%s\n", st, g_art.games, g_art.msg);
        pthread_mutex_unlock(&E.mu);
        int sys = sys_by_folder("gba");
        for (int i = 3; i < argc; i++)
        {
            const ArtImg *im = NULL; bool miss = false;
            for (int k = 0; k < 200 && !im && !miss; k++)
            {
                pthread_mutex_lock(&E.mu);
                im = art_cover(sys, argv[i]);
                miss = art_missing(sys, argv[i]);
                if (im) { printf("COVER\t%s\t%d\t%d\t%08x\n", argv[i], im->w, im->h, im->px[0]); }
                pthread_mutex_unlock(&E.mu);
                usleep(20000);
            }
            if (!im) { printf("NOCOVER\t%s\t%d\n", argv[i], miss); }
        }
        pthread_mutex_lock(&E.mu);
        for (int i = 0; i < E.log_count; i++) { printf("LOG\t%s\n", log_line(i) + 10); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    if (!strcmp(mode, "showcase18"))
    {
        /* README images for 1.8 (data from test/mkshowcase18.py): Storage, box art, Delete, Activity, Settings */
        char in[MAXP], sd[MAXP], p1[MAXP + 200], p2[MAXP + 200];
        pthread_mutex_lock(&E.mu);
        snprintf(in, sizeof in, "%s", storage_root(ST_INT)); snprintf(sd, sizeof sd, "%s", E.sd_root);
        pthread_mutex_unlock(&E.mu);
        snprintf(p1, sizeof p1, "%s/Download/Firmware.22.5.0.zip", in);
        snprintf(p2, sizeof p2, "%s/Roms/psx/Spyro the Dragon (USA).chd", sd);
        pthread_mutex_lock(&E.mu); engine_delete_path(p1); engine_delete_path(p2); pthread_mutex_unlock(&E.mu);
        usleep(300000); wait_idle();
        for (int i = 0; i < 200; i++) { pthread_mutex_lock(&E.mu); bool st = g_art.started; pthread_mutex_unlock(&E.mu); if (st) { break; } usleep(20000); }
        pthread_mutex_lock(&E.mu); E.cfg.art = true; art_get_list(); pthread_mutex_unlock(&E.mu);
        art_wait_ready();
        UiState *top = ui_new(), *bot = ui_new();
        ui_set_screens(top, 2, 0, true); ui_set_screens(bot, 2, 1, true);
        struct { UiState *ui; int w; const char *path; int sort; const char *out; } v[] = {
            { top, 1920, NULL, 0, "show_top_storage.ppm" },
            { top, 1920, "@sd/Roms", 1, "show_top_storage_roms.ppm" },
            { top, 1920, "@sd/Roms/gba", 0, "show_top_storage_games.ppm" },
            { bot, 1240, "@sd/Roms/snes", 0, "show_bottom_storage_games.ppm" },
            { bot, 1240, "@in", 1, "show_bottom_storage_internal.ppm" },
            { bot, 1240, NULL, 0, "show_bottom_storage.ppm" },
            { top, 1920, "@in/Roms/switch", 0, "show_top_storage_switch.ppm" },
        };
        for (size_t k = 0; k < sizeof v / sizeof v[0]; k++)
        {
            cur = v[k].ui;
            ui_open_page(cur, 4);
            if (v[k].path)
            {
                char path[MAXP + 100];
                snprintf(path, sizeof path, "%s%s", v[k].path[1] == 's' ? sd : in, v[k].path + 3);
                pthread_mutex_lock(&E.mu); engine_browse(path, false); pthread_mutex_unlock(&E.mu);
                for (int t = 0; t < 300; t++) { usleep(30000); pthread_mutex_lock(&E.mu); bool d = E.br_valid && !E.br_sizing && t > 3; pthread_mutex_unlock(&E.mu); if (d) { break; } }
                pthread_mutex_lock(&E.mu); ui_debug_open(cur, 8, v[k].sort); pthread_mutex_unlock(&E.mu);
                for (int r = 0; r < 8; r++) { shot(v[k].w, 1080, "/dev/null"); usleep(120000); }   /* covers arrive */
            }
            else { pthread_mutex_lock(&E.mu); engine_refresh(); pthread_mutex_unlock(&E.mu); usleep(200000); wait_idle(); shot(v[k].w, 1080, "/dev/null"); }
            shot(v[k].w, 1080, v[k].out);
        }
        /* 1.9: the Library home (storages and systems) and a system's page, both storages, with box art */
        {
            const char *sysv[3] = { "gba", "switch", "snes" };
            UiState *uis[3] = { top, top, bot };
            const char *outs[3] = { "show_top_system_gba.ppm", "show_top_system_switch.ppm", "show_bottom_system_snes.ppm" };
            pthread_mutex_lock(&E.mu); engine_scan_library(); pthread_mutex_unlock(&E.mu); usleep(200000); wait_idle();
            cur = top; ui_open_page(cur, 1); shot(1920, 1080, "/dev/null"); usleep(100000); shot(1920, 1080, "show_top_library_home.ppm");
            cur = bot; ui_open_page(cur, 1); shot(1240, 1080, "/dev/null"); usleep(100000); shot(1240, 1080, "show_bottom_library_home.ppm");
            for (int k = 0; k < 3; k++)
            {
                cur = uis[k];
                ui_open_page(cur, 1);
                pthread_mutex_lock(&E.mu); engine_list_folder(sysv[k]); pthread_mutex_unlock(&E.mu);
                usleep(200000); wait_idle();
                pthread_mutex_lock(&E.mu); ui_debug_open(cur, 4, 0); pthread_mutex_unlock(&E.mu);
                int w = cur == top ? 1920 : 1240;
                for (int r = 0; r < 8; r++) { shot(w, 1080, "/dev/null"); usleep(120000); }
                shot(w, 1080, outs[k]);
            }
            /* the game menu on a system's page: Move on the left, Delete on the right */
            cur = top; ui_open_page(cur, 1);
            pthread_mutex_lock(&E.mu); engine_list_folder("gba"); pthread_mutex_unlock(&E.mu);
            usleep(200000); wait_idle();
            pthread_mutex_lock(&E.mu); ui_debug_open(cur, 4, 0); ui_debug_open(cur, 11, 1); pthread_mutex_unlock(&E.mu);
            shot(1920, 1080, "/dev/null"); shot(1920, 1080, "show_top_game_menu.ppm");
            cur = bot; ui_open_page(cur, 1);
            pthread_mutex_lock(&E.mu); ui_debug_open(cur, 4, 0); ui_debug_open(cur, 11, 1); pthread_mutex_unlock(&E.mu);
            shot(1240, 1080, "/dev/null"); shot(1240, 1080, "show_bottom_game_menu.ppm");
        }
        /* Delete on a game (top screen, Game Boy Advance) */
        cur = top;
        {
            char path[MAXP + 100];
            snprintf(path, sizeof path, "%s/Roms/gba", sd);
            pthread_mutex_lock(&E.mu); engine_browse(path, false); pthread_mutex_unlock(&E.mu);
            for (int t = 0; t < 300; t++) { usleep(30000); pthread_mutex_lock(&E.mu); bool d = E.br_valid && !E.br_sizing && t > 3; pthread_mutex_unlock(&E.mu); if (d) { break; } }
            pthread_mutex_lock(&E.mu); ui_debug_open(top, 8, 0); pthread_mutex_unlock(&E.mu);
            shot(1920, 1080, "/dev/null"); usleep(300000); shot(1920, 1080, "/dev/null");
            pthread_mutex_lock(&E.mu); ui_debug_open(top, 9, 6); pthread_mutex_unlock(&E.mu);
            shot(1920, 1080, "show_top_storage_delete.ppm");
            ui_key(top, K_B); shot(1920, 1080, "/dev/null");
        }
        cur = bot;
        ui_open_page(bot, 2); shot(1240, 1080, "show_bottom_activity_deleted.ppm");
        cur = top;
        ui_open_page(top, 2); shot(1920, 1080, "show_top_activity_deleted.ppm");
        pthread_mutex_lock(&E.mu); ui_debug_open(top, 10, 0); pthread_mutex_unlock(&E.mu); shot(1920, 1080, "show_top_deleted.ppm");
        ui_key(top, K_B); shot(1920, 1080, "/dev/null");
        /* Settings scrolled to the bottom: Game art */
        ui_open_page(top, 3);
        for (int r = 0; r < 6; r++)
        {
            ui_pointer(top, P_DOWN, 1300 * SC, 1000 * SC); shot(1920, 1080, "/dev/null");
            for (int k = 1; k <= 24; k++) { ui_pointer(top, P_MOVE, 1300 * SC, (1000 - k * 30) * SC); }
            ui_pointer(top, P_UP, 1300 * SC, 280 * SC);
        }
        shot(1920, 1080, "show_top_settings_art.ppm");
        return 0;
    }
    if (!strcmp(mode, "shots3"))
    {
        if (getenv("ROMTOOLS_FAKE_NET"))
        {
            for (int i = 0; i < 200; i++) { pthread_mutex_lock(&E.mu); bool st = g_art.started; pthread_mutex_unlock(&E.mu); if (st) { break; } usleep(20000); }
            pthread_mutex_lock(&E.mu); E.cfg.art = true; if (g_art.state != ART_READY) { art_get_list(); } pthread_mutex_unlock(&E.mu);
            art_wait_ready();
        }
        /* the 1.8 Storage page on both screens: overview, the ROMs folder, a console folder, Delete, Activity */
        const int W[2] = { 1920, 1240 }; const char *nm[2] = { "top", "bottom" };
        char roms[MAXP], gba[MAXP];
        pthread_mutex_lock(&E.mu);
        snprintf(roms, sizeof roms, "%s", argc > 3 ? argv[3] : E.cfg.int_roms);
        snprintf(gba, sizeof gba, "%s", argc > 4 ? argv[4] : E.cfg.int_roms);
        pthread_mutex_unlock(&E.mu);
        for (int sidx = 0; sidx < 2; sidx++)
        {
            UiState *ui = cur = ui_new();
            ui_set_screens(ui, 2, sidx, true);
            char f[256];
            ui_open_page(ui, 4); snprintf(f, sizeof f, "%s_storage.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            const char *paths[2] = { roms, gba };
            for (int k = 0; k < 2; k++)
            {
                pthread_mutex_lock(&E.mu); engine_browse(paths[k], false); pthread_mutex_unlock(&E.mu);
                for (int t = 0; t < 200; t++) { usleep(30000); pthread_mutex_lock(&E.mu); bool d = E.br_valid && !E.br_sizing && t > 3; pthread_mutex_unlock(&E.mu); if (d) { break; } }
                pthread_mutex_lock(&E.mu); ui_debug_open(ui, 8, k == 0); pthread_mutex_unlock(&E.mu);
                if (k) { for (int r = 0; r < 6; r++) { shot(W[sidx], 1080, "/dev/null"); usleep(150000); } }   /* covers arrive */
                snprintf(f, sizeof f, "%s_storage_%s.ppm", nm[sidx], k ? "games" : "roms"); shot(W[sidx], 1080, f);
            }
            pthread_mutex_lock(&E.mu); ui_debug_open(ui, 9, 0); pthread_mutex_unlock(&E.mu);
            snprintf(f, sizeof f, "%s_storage_delete.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null");
            ui_open_page(ui, 2); snprintf(f, sizeof f, "%s_activity_deleted.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            pthread_mutex_lock(&E.mu); ui_debug_open(ui, 10, 0); pthread_mutex_unlock(&E.mu);
            snprintf(f, sizeof f, "%s_deleted.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null");
        }
        return 0;
    }
    if (!strcmp(mode, "shots2"))
    {
        /* the new 1.6 screens: sort preview and undo, on both screens */
        const int W[2] = { 1920, 1240 }; const char *nm[2] = { "top", "bottom" };
        for (int sidx = 0; sidx < 2; sidx++)
        {
            UiState *ui = cur = ui_new();
            ui_set_screens(ui, 2, sidx, true);
            char f[256];
            ui_open_page(ui, 0); shot(W[sidx], 1080, "/dev/null");
            pthread_mutex_lock(&E.mu); ui_debug_open(ui, 6, 0); pthread_mutex_unlock(&E.mu);
            snprintf(f, sizeof f, "%s_preview.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null");
            snprintf(f, sizeof f, "%s_sortlist.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            ui_open_page(ui, 2); snprintf(f, sizeof f, "%s_activity_undo.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            pthread_mutex_lock(&E.mu); ui_debug_open(ui, 7, 0); pthread_mutex_unlock(&E.mu);
            snprintf(f, sizeof f, "%s_undo.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null");
            ui_open_page(ui, 3); ui_pointer(ui, P_DOWN, W[sidx] * 0.7f * SC, 950 * SC); shot(W[sidx], 1080, "/dev/null");
            for (int k = 1; k <= 12; k++) { ui_pointer(ui, P_MOVE, W[sidx] * 0.7f * SC, (950 - k * 32) * SC); }
            ui_pointer(ui, P_UP, W[sidx] * 0.7f * SC, 566 * SC);
            snprintf(f, sizeof f, "%s_settings_sorting.ppm", nm[sidx]); shot(W[sidx], 1080, f);
            /* further down: Look (Style, Appearance) */
            for (int r = 0; r < 3; r++)
            {
                ui_pointer(ui, P_DOWN, W[sidx] * 0.7f * SC, 1000 * SC); shot(W[sidx], 1080, "/dev/null");
                for (int k = 1; k <= 24; k++) { ui_pointer(ui, P_MOVE, W[sidx] * 0.7f * SC, (1000 - k * 30) * SC); }
                ui_pointer(ui, P_UP, W[sidx] * 0.7f * SC, 280 * SC);
            }
            snprintf(f, sizeof f, "%s_settings_look.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        }
        return 0;
    }
    if (!strcmp(mode, "sort"))
    {
        pthread_mutex_lock(&E.mu); engine_sort_all(); pthread_mutex_unlock(&E.mu);
        usleep(300000); wait_idle();
        pthread_mutex_lock(&E.mu); engine_fix_folder("gba"); pthread_mutex_unlock(&E.mu);
        usleep(300000); wait_idle();
        pthread_mutex_lock(&E.mu);
        for (int i = 0; i < E.log_count; i++) { printf("%s\n", log_line(i)); }
        pthread_mutex_unlock(&E.mu);
        return 0;
    }
    pthread_mutex_lock(&E.mu); engine_log("Auto-sort on"); engine_log("Pokemon - Emerald Version (USA, Europe).gba  ->  SD card / gba"); engine_log("Sorted 1 file."); pthread_mutex_unlock(&E.mu);
    const int W[2] = { 1920, 1240 }; const char *nm[2] = { "top", "bottom" };
    for (int sidx = 0; sidx < 2; sidx++)
    {
        UiState *ui = cur = ui_new();
        ui_set_screens(ui, 2, sidx, true);
        char f[256];
        ui_open_page(ui, 0); snprintf(f, sizeof f, "%s_sort.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_open_page(ui, 1); snprintf(f, sizeof f, "%s_library.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_open_page(ui, 2); snprintf(f, sizeof f, "%s_activity.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_open_page(ui, 3); snprintf(f, sizeof f, "%s_settings.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_pointer(ui, P_DOWN, W[sidx] * 0.7f * SC, 950 * SC); shot(W[sidx], 1080, "/dev/null");
        for (int k = 1; k <= 20; k++) { ui_pointer(ui, P_MOVE, W[sidx] * 0.7f * SC, (950 - k * 32) * SC); }
        ui_pointer(ui, P_UP, W[sidx] * 0.7f * SC, 310 * SC);
        snprintf(f, sizeof f, "%s_settings2.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_open_page(ui, 0); pthread_mutex_lock(&E.mu); ui_debug_open(ui, 1, 2); pthread_mutex_unlock(&E.mu); snprintf(f, sizeof f, "%s_item.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        pthread_mutex_lock(&E.mu); ui_debug_open(ui, 2, 0); pthread_mutex_unlock(&E.mu); snprintf(f, sizeof f, "%s_picksys.ppm", nm[sidx]); shot(W[sidx], 1080, f);
        ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null"); ui_key(ui, K_B); shot(W[sidx], 1080, "/dev/null");
        ui_set_screens(ui, 2, sidx, false);
        pthread_mutex_lock(&E.mu); ui_debug_open(ui, 5, 0); pthread_mutex_unlock(&E.mu); snprintf(f, sizeof f, "%s_screens.ppm", nm[sidx]); shot(W[sidx], 1080, f);
    }
    return 0;
}
