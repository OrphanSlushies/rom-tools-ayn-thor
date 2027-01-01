/* ui.c: the ROM Tools screens, drawn in the Glass UI kit style. Immediate mode: every frame draws
   everything and the widgets read the input as they are drawn. Layout follows the window size:
   a sidebar on wide screens (Thor top screen, 1920x1080) and a tab bar on near-square ones (bottom
   screen, 1240x1080). Touch and the Thor's buttons both work (D-pad moves, A selects, B goes back,
   L1/R1 change tabs). */
#include "ui.h"
#include "art.h"
#include "backup.h"
#include "engine.h"
#include "romui.h"
#include "glass.h"

bool g_has_access = true;
const char *g_crash_report;

/* ------------------------------------------------------------------ theme (Clean UI Kit)
   Colours and sizes come from romui (app/romui.c, Clean UI Kit v1.0.0): romui_theme_make() for light or
   dark, romui_metrics_touch() for the sizes. Big surfaces (background, cards, rows) are drawn with the fast
   gfx primitives in the kit's colours; controls (buttons, switches, segmented tabs, pills, progress bars)
   are drawn by romui itself. 1 dp = 2 px at 1080 lines, which keeps the kit's touch sizes. */
typedef struct {
    uint32_t base, fg, mut, acc, acc2, deep, line, hair, glass, glass2, hover, field, box, good, warn, bad, shadow, raised;
} Theme;
bool g_sys_dark = true;          /* Android's dark mode, set by the platform layer */
static Theme g_theme;
static const Theme *T = &g_theme;
static bool g_dark = true;
static romui_theme g_rt;
static romui_metrics g_rm;
static int g_theme_key = -1;
/* Settings > Look > Style: the Clean UI Kit (flat cards) or the Glass UI Kit (translucent glass over a
   colour field). Layout, sizes and behaviour are the same; only how surfaces and controls are drawn changes. */
static bool g_glass;
static GlassTheme GT;

static void theme_use(bool dark, bool glass)
{
    int key = (int)dark | (glass ? 2 : 0);
    if (g_theme_key == key) { return; }
    g_theme_key = key; g_dark = dark; g_glass = glass;
    g_rt = romui_theme_make(dark, 0);
    g_rm = romui_metrics_touch();
    GT = glass_theme(dark, 1);
    if (glass)
    {
        /* the Clean kit's colours that are still read directly (status dots, maker tints, tracks) */
        g_rt.fg = GT.fg; g_rt.mut = GT.mut; g_rt.acc = GT.acc; g_rt.acc2 = GT.acc2; g_rt.acc_deep = GT.acc;
        g_rt.good = GT.good; g_rt.warn = GT.warn; g_rt.bad = GT.bad; g_rt.track = GT.track;
        g_rt.line = GT.line; g_rt.card = GT.glass; g_rt.card_edge = GT.line; g_rt.hover = GT.hover;
    }
    Theme *t = &g_theme;
    t->base = g_rt.bg2; t->fg = g_rt.fg; t->mut = g_rt.mut;
    t->acc = g_rt.acc; t->acc2 = g_rt.acc2; t->deep = g_rt.acc_deep;
    t->line = g_rt.line; t->hair = g_rt.card_edge; t->glass = g_rt.card; t->hover = g_rt.hover;
    t->glass2 = dark ? 0x22ffffff : 0x10000000;            /* a step up from a card: tracks, pressed rows */
    t->raised = dark ? 0xff2c2c30 : 0xfffbfbfc;            /* opaque surface for dialogs */
    t->field = g_rt.field; t->box = romui_alpha(g_rt.mut, dark ? 90 : 70);
    t->good = g_rt.good; t->warn = g_rt.warn; t->bad = g_rt.bad; t->shadow = 0xff000000;
    if (glass)
    {
        t->base = dark ? 0xff0c0e15 : 0xffe8ebf4;
        t->line = GT.line; t->hair = GT.line; t->glass = GT.glass; t->glass2 = GT.glass2; t->hover = GT.hover;
        t->raised = GT.dialog; t->field = GT.glass; t->box = 0x597f7f7f;   /* scroll thumbs: rgba(127,127,127,.35) */
    }
}

/* ------------------------------------------------------------------ input + focus state */
typedef struct { float off, vel, content, view_h; Rect view; bool follow_end; } Scroll;
typedef struct { uint32_t id; Rect r; Scroll *sc; Rect clip; } Focusable;

struct UiState {
    int w, h; float u; bool wide;
    /* pointer */
    bool down, dragging, tap; float px, py, sx, sy, tx, ty; Scroll *drag_sc; float drag_last;
    double move_t[4]; float move_y[4]; int nmove;
    /* buttons */
    int nav; bool activate, back, l1, r1, x, y;
    bool focus_visible; uint32_t focus;
    Focusable foc[400]; int nfoc;
    bool input;              /* false while a modal is open (for widgets underneath it) */
    Rect clip;               /* current clip, for hit tests */
    Scroll *cur_sc;
    bool again; double last_t; bool anim;
    /* pages */
    int page;                /* 0 sort, 1 library, 2 activity, 3 settings */
    char folder[128]; bool in_folder;
    char br_path[MAXP]; bool br_open; int br_sort;    /* folder browser: the open folder; sort 0 name, 1 biggest first */
    char br_base[MAXP];      /* where the browser was opened from in the Library: Back there closes it */
    char br_ret[MAXP], br_ret_base[MAXP];   /* a system's page opened from the browser: Back returns there */
    bool m_lib;              /* the delete confirmation is for something on a system's page (the Library's own delete) */
    char m_path[MAXP]; int m_files; bool m_sized, m_games;
    int modal;               /* see M_* */
    char m_name[256]; int m_storage, m_kind, m_sys, m_nparts; long long m_size, m_unpacked; bool m_dir, m_failed; char m_note[300]; char m_dext[8]; bool pick_all;
    int picker_target;       /* 0 downloads, 1 internal, 2 sd */
    char picker_path[MAXP]; char (*picker_dirs)[256]; int picker_n; char picker_loaded[MAXP];
    int log_seen;
    /* per window: scroll positions, background cache, screens */
    Scroll sc_dl, sc_lib, sc_dir, sc_log, sc_set, sc_pick, sc_sys, sc_prev, sc_undo, sc_br, sc_del, sc_bk;
    char bk_pkg[128]; long bk_older;          /* Backups page: the app a dialog is about, and which backup (0 newest) */
    uint32_t *bg; int bgw, bgh; const void *bgt; Rect shadow_r[2]; float shadow_rad[2];
    int screens, here; bool other_open; int action;
};
static UiState *Up;
#define U (*Up)
#define sc_dl (U.sc_dl)
#define sc_lib (U.sc_lib)
#define sc_dir (U.sc_dir)
#define sc_log (U.sc_log)
#define sc_set (U.sc_set)
#define sc_pick (U.sc_pick)
#define sc_sys (U.sc_sys)
#define sc_prev (U.sc_prev)
#define sc_undo (U.sc_undo)
#define sc_br (U.sc_br)
#define sc_del (U.sc_del)
#define sc_bk (U.sc_bk)
#define g_bg (U.bg)
#define g_bgw (U.bgw)
#define g_bgh (U.bgh)
#define g_bgt (U.bgt)
#define g_shadow_r (U.shadow_r)
#define g_shadow_rad (U.shadow_rad)

enum { M_NONE, M_DL_ITEM, M_PICK_SYS_DL, M_ENTRY, M_PICK_SYS_ENTRY, M_CONFIRM_DELETE, M_CONFIRM_FIX, M_FOLDER, M_SCREENS, M_PREVIEW, M_UNDO, M_BR_ENTRY, M_BR_CONFIRM, M_DELETED, M_BK_APP, M_BK_RESTORE, M_BK_FORGET, M_BK_ALL };


#define S(v) ((v) * U.u)

static uint32_t hash_id(const char *s, int i)
{
    uint32_t h = 2166136261u;
    while (*s) { h = (h ^ (unsigned char)*s++) * 16777619u; }
    h = (h ^ (uint32_t)i) * 16777619u;
    return h ? h : 1;
}

static bool rect_overlap(Rect a, Rect b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

static void reg_focus(uint32_t id, Rect r)
{
    if (!U.input || U.nfoc >= 400) { return; }
    Focusable *f = &U.foc[U.nfoc++];
    f->id = id; f->r = r; f->sc = U.cur_sc; f->clip = U.clip;
}

/* true when the widget with this id and rect was tapped or selected with A this frame */
static bool hit(uint32_t id, Rect r, bool enabled)
{
    reg_focus(id, r);
    if (!U.input || !enabled) { return false; }
    if (U.tap && in_rect(r, U.tx, U.ty) && in_rect(U.clip, U.tx, U.ty)) { U.tap = false; U.focus = id; U.again = true; return true; }
    if (U.activate && U.focus_visible && U.focus == id) { U.activate = false; U.again = true; return true; }
    return false;
}

static bool focused(uint32_t id) { return U.focus_visible && U.focus == id && U.input; }

static void focus_ring(Canvas *c, Rect r, float rad)
{
    /* the kit's focus ring: a soft accent outline just outside the control */
    gfx_rrect_stroke(c, rect(r.x - S(6), r.y - S(6), r.w + S(12), r.h + S(12)), rad + S(6), S(5), argb_a(T->acc, 150));
}

static void set_clip(Canvas *c, Rect r) { gfx_noclip(c); gfx_clip(c, r); U.clip = r; }
static void no_clip(Canvas *c) { gfx_noclip(c); U.clip = rect(0, 0, (float)U.w, (float)U.h); }

/* ------------------------------------------------------------------ romui bridge
   The kit works in dp and draws text through two callbacks; these hand its text to the app's own
   Inter fonts (gfx), at the closest baked size. */
static romui_canvas RC;
static float DPX;                                  /* pixels per dp */
#define D(v) ((v) * DPX)                           /* dp to pixels */
static romui_rect RR(Rect r) { romui_rect o = { r.x / DPX, r.y / DPX, r.w / DPX, r.h / DPX }; return o; }

static float k_measure(void *u, const char *s, float size, int weight, int mono)
{
    (void)u; (void)mono;
    return gfx_text_w(gfx_style_px(size, weight >= 600), s);
}
static void k_draw(void *u, romui_canvas *cv, const char *s, float size, int weight, int mono, float x, float cy, float max_w, romui_color col)
{
    (void)u; (void)mono;
    Canvas c = { cv->px, cv->w, cv->h, cv->stride, cv->clip_x0, cv->clip_y0, cv->clip_x1, cv->clip_y1 };
    int st = gfx_style_px(size, weight >= 600);
    char buf[400];
    const char *t = max_w > 0 ? gfx_fit(st, s, max_w, false, buf, sizeof buf) : s;
    gfx_text(&c, st, x, cy - gfx_line_h(st) / 2, t, col);
}
static const romui_text_api k_text = { k_measure, k_draw, 0 };

/* romui's rounded rects, drawn by the gfx span renderer (see the note in romui.c); pixels, kit clip */
void romui_external_rrect(romui_canvas *cv, float x, float y, float w, float h, float r, float stroke, romui_color col)
{
    Canvas c = { cv->px, cv->w, cv->h, cv->stride, cv->clip_x0, cv->clip_y0, cv->clip_x1, cv->clip_y1 };
    if (stroke > 0) { gfx_rrect_stroke(&c, rect(x, y, w, h), r, stroke, col); }
    else { gfx_rrect(&c, rect(x, y, w, h), r, col, col); }
}

/* the romui canvas for this frame, clipped like the gfx canvas */
static romui_canvas *R(Canvas *c)
{
    RC.px = c->px; RC.w = c->w; RC.h = c->h; RC.stride = c->stride; RC.scale = DPX;
    RC.t = &g_rt; RC.m = &g_rm; RC.text = &k_text;
    RC.clip_x0 = c->cx0; RC.clip_y0 = c->cy0; RC.clip_x1 = c->cx1; RC.clip_y1 = c->cy1;
    return &RC;
}

/* ------------------------------------------------------------------ background */
static void panel_shadow(Canvas *c, Rect r, float rad);

/* the kit's two-tone background, with the cards' soft shadows baked in (drawn once per size and theme) */
static void make_bg(void)
{
    intptr_t key = (g_dark ? 2 : 1) | (g_glass ? 4 : 0);
    if (g_bg && g_bgw == U.w && g_bgh == U.h && g_bgt == (const void *)key) { return; }
    free(g_bg);
    g_bg = malloc(sizeof(uint32_t) * (size_t)U.w * (size_t)U.h);
    g_bgw = U.w; g_bgh = U.h; g_bgt = (const void *)key;
    Canvas c = { g_bg, U.w, U.h, U.w, 0, 0, U.w, U.h };
    if (g_glass)
    {
        glass_background(&c, &GT);   /* dithered itself */
        for (int i = 0; i < 2; i++) { if (g_shadow_r[i].w > 0) { panel_shadow(&c, g_shadow_r[i], g_shadow_rad[i]); } }
        return;
    }
    romui_background(R(&c));
    /* soft dither so the gradient doesn't band on the AMOLED */
    uint32_t seed = 12345;
    for (size_t i = 0; i < (size_t)U.w * U.h; i++)
    {
        seed = seed * 1103515245u + 12345u;
        int n = (int)((seed >> 16) % 3) - 1;
        uint32_t v = g_bg[i];
        int r = (int)(v & 255) + n, g = (int)((v >> 8) & 255) + n, bl = (int)((v >> 16) & 255) + n;
        r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; bl = bl < 0 ? 0 : bl > 255 ? 255 : bl;
        g_bg[i] = 0xff000000u | ((uint32_t)bl << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    }
    for (int i = 0; i < 2; i++) { if (g_shadow_r[i].w > 0) { panel_shadow(&c, g_shadow_r[i], g_shadow_rad[i]); } }
}

/* ------------------------------------------------------------------ drawing helpers */
static void panel_shadow(Canvas *c, Rect r, float rad)
{
    if (g_glass) { gfx_shadow(c, r, rad, D(22), D(8), g_dark ? 0x66000000 : 0x3a000000); return; }   /* 0 30px 80px, softened */
    gfx_shadow(c, r, rad, D(5), D(1), g_dark ? 0x3c000000 : 0x16000000);
}

/* a kit card (the big content card; its shadow is in the cached background) */
static void panel(Canvas *c, Rect r, float rad)
{
    if (g_glass) { glass_panel(c, &GT, r, rad); return; }
    gfx_rrect(c, r, rad, T->glass, T->glass);
    gfx_rrect_stroke(c, r, rad, D(0.75f), T->hair);
}

/* a card inside a card: rows, settings items */
static void card(Canvas *c, Rect r, float rad, bool hot)
{
    if (g_glass) { if (rad > D(16)) { rad = D(16); } glass_card(c, &GT, r, rad, hot); return; }
    if (rad > D(12)) { rad = D(12); }
    gfx_rrect(c, r, rad, hot ? T->glass2 : T->glass, hot ? T->glass2 : T->glass);
    gfx_rrect_stroke(c, r, rad, D(0.75f), T->hair);
}

static float text(Canvas *c, int st, float x, float y, const char *s, uint32_t col) { return gfx_text(c, st, x, y, s, col); }

static void text_fit(Canvas *c, int st, float x, float y, float maxw, const char *s, uint32_t col, bool middle)
{
    char buf[600];
    if (maxw <= 0) { return; }
    gfx_text(c, st, x, y, gfx_fit(st, s, maxw, middle, buf, sizeof buf), col);
}

static void text_center(Canvas *c, int st, Rect r, const char *s, uint32_t col)
{
    char buf[400];
    const char *t = gfx_fit(st, s, r.w - S(16), false, buf, sizeof buf);
    float w = gfx_text_w(st, t), h = gfx_line_h(st);
    gfx_text(c, st, r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, t, col);
}

/* word-wrapped text; returns the height used */
static float text_wrap(Canvas *c, int st, float x, float y, float maxw, const char *s, uint32_t col, bool draw)
{
    float lh = gfx_line_h(st) * 1.18f, yy = y;
    char line[600];
    const char *p = s;
    while (*p)
    {
        size_t best = 0, i = 0;
        while (p[i] && p[i] != '\n')
        {
            size_t j = i;
            while (p[j] && p[j] != ' ' && p[j] != '\n') { j++; }
            if (j >= sizeof line) { break; }
            memcpy(line, p, j); line[j] = 0;
            if (gfx_text_w(st, line) > maxw && best) { break; }
            best = j;
            i = j;
            if (p[i] == ' ') { i++; }
        }
        if (!best) { best = i ? i : 1; }
        memcpy(line, p, best); line[best] = 0;
        if (draw) { gfx_text(c, st, x, yy, line, col); }
        yy += lh;
        p += best;
        while (*p == ' ') { p++; }
        if (*p == '\n') { p++; }
    }
    return yy - y;
}

enum { IC_SORT, IC_LIB, IC_LOG, IC_GEAR, IC_CHEV_R, IC_CHEV_L, IC_SD, IC_CHIP, IC_FOLDER, IC_CHECK, IC_CLOCK, IC_WARN, IC_BOX, IC_FILE, IC_UP, IC_REFRESH, IC_SCREENS, IC_SCREENS_T, IC_SCREENS_B, IC_UNDO, IC_TRASH };

static void icon(Canvas *c, int k, float cx, float cy, float s, uint32_t col)
{
    float w = s * 0.09f;
    switch (k)
    {
    case IC_SORT:
        gfx_line(c, cx, cy - s * 0.38f, cx, cy + s * 0.08f, w, col);
        gfx_line(c, cx - s * 0.18f, cy - s * 0.10f, cx, cy + s * 0.08f, w, col);
        gfx_line(c, cx + s * 0.18f, cy - s * 0.10f, cx, cy + s * 0.08f, w, col);
        gfx_line(c, cx - s * 0.36f, cy + s * 0.12f, cx - s * 0.36f, cy + s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.36f, cy + s * 0.34f, cx + s * 0.36f, cy + s * 0.34f, w, col);
        gfx_line(c, cx + s * 0.36f, cy + s * 0.34f, cx + s * 0.36f, cy + s * 0.12f, w, col);
        break;
    case IC_LIB:
        for (int i = 0; i < 3; i++)
        {
            float y = cy - s * 0.30f + i * s * 0.22f;
            gfx_rrect_stroke(c, rect(cx - s * 0.36f + i * s * 0.04f, y, s * 0.72f - i * s * 0.08f, s * 0.16f), s * 0.05f, w * 0.9f, col);
        }
        break;
    case IC_LOG:
        for (int i = 0; i < 3; i++)
        {
            float y = cy - s * 0.24f + i * s * 0.24f;
            gfx_circle(c, cx - s * 0.30f, y, s * 0.055f, col);
            gfx_line(c, cx - s * 0.14f, y, cx + s * 0.36f, y, w, col);
        }
        break;
    case IC_GEAR:
        gfx_rrect_stroke(c, rect(cx - s * 0.22f, cy - s * 0.22f, s * 0.44f, s * 0.44f), s * 0.22f, w, col);
        for (int i = 0; i < 8; i++)
        {
            static const float d[8][2] = { { 1, 0 }, { .7071f, .7071f }, { 0, 1 }, { -.7071f, .7071f }, { -1, 0 }, { -.7071f, -.7071f }, { 0, -1 }, { .7071f, -.7071f } };
            gfx_line(c, cx + d[i][0] * s * 0.27f, cy + d[i][1] * s * 0.27f, cx + d[i][0] * s * 0.38f, cy + d[i][1] * s * 0.38f, w * 1.3f, col);
        }
        gfx_circle(c, cx, cy, s * 0.07f, col);
        break;
    case IC_CHEV_R:
        gfx_line(c, cx - s * 0.10f, cy - s * 0.22f, cx + s * 0.12f, cy, w, col);
        gfx_line(c, cx + s * 0.12f, cy, cx - s * 0.10f, cy + s * 0.22f, w, col);
        break;
    case IC_CHEV_L:
        gfx_line(c, cx + s * 0.10f, cy - s * 0.22f, cx - s * 0.12f, cy, w, col);
        gfx_line(c, cx - s * 0.12f, cy, cx + s * 0.10f, cy + s * 0.22f, w, col);
        break;
    case IC_UP:
        gfx_line(c, cx - s * 0.22f, cy + s * 0.10f, cx, cy - s * 0.12f, w, col);
        gfx_line(c, cx, cy - s * 0.12f, cx + s * 0.22f, cy + s * 0.10f, w, col);
        break;
    case IC_SD:
        gfx_line(c, cx - s * 0.26f, cy - s * 0.18f, cx - s * 0.12f, cy - s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.12f, cy - s * 0.34f, cx + s * 0.26f, cy - s * 0.34f, w, col);
        gfx_line(c, cx + s * 0.26f, cy - s * 0.34f, cx + s * 0.26f, cy + s * 0.34f, w, col);
        gfx_line(c, cx + s * 0.26f, cy + s * 0.34f, cx - s * 0.26f, cy + s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.26f, cy + s * 0.34f, cx - s * 0.26f, cy - s * 0.18f, w, col);
        for (int i = 0; i < 3; i++) { gfx_line(c, cx - s * 0.06f + i * s * 0.11f, cy - s * 0.22f, cx - s * 0.06f + i * s * 0.11f, cy - s * 0.10f, w * 0.8f, col); }
        break;
    case IC_CHIP:
        gfx_rrect_stroke(c, rect(cx - s * 0.30f, cy - s * 0.30f, s * 0.60f, s * 0.60f), s * 0.08f, w, col);
        gfx_rrect(c, rect(cx - s * 0.12f, cy - s * 0.12f, s * 0.24f, s * 0.24f), s * 0.03f, col, col);
        break;
    case IC_FOLDER:
        gfx_rrect_stroke(c, rect(cx - s * 0.34f, cy - s * 0.18f, s * 0.68f, s * 0.48f), s * 0.06f, w, col);
        gfx_line(c, cx - s * 0.30f, cy - s * 0.18f, cx - s * 0.24f, cy - s * 0.30f, w, col);
        gfx_line(c, cx - s * 0.24f, cy - s * 0.30f, cx - s * 0.04f, cy - s * 0.30f, w, col);
        gfx_line(c, cx - s * 0.04f, cy - s * 0.30f, cx + s * 0.02f, cy - s * 0.18f, w, col);
        break;
    case IC_FILE:
        gfx_rrect_stroke(c, rect(cx - s * 0.24f, cy - s * 0.32f, s * 0.48f, s * 0.64f), s * 0.06f, w, col);
        gfx_line(c, cx - s * 0.12f, cy - s * 0.06f, cx + s * 0.12f, cy - s * 0.06f, w * 0.8f, col);
        gfx_line(c, cx - s * 0.12f, cy + s * 0.08f, cx + s * 0.12f, cy + s * 0.08f, w * 0.8f, col);
        break;
    case IC_CHECK:
        gfx_line(c, cx - s * 0.22f, cy + s * 0.02f, cx - s * 0.06f, cy + s * 0.18f, w * 1.2f, col);
        gfx_line(c, cx - s * 0.06f, cy + s * 0.18f, cx + s * 0.24f, cy - s * 0.16f, w * 1.2f, col);
        break;
    case IC_CLOCK:
        gfx_rrect_stroke(c, rect(cx - s * 0.30f, cy - s * 0.30f, s * 0.60f, s * 0.60f), s * 0.30f, w, col);
        gfx_line(c, cx, cy, cx, cy - s * 0.18f, w, col);
        gfx_line(c, cx, cy, cx + s * 0.13f, cy + s * 0.07f, w, col);
        break;
    case IC_WARN:
        gfx_line(c, cx, cy - s * 0.18f, cx, cy + s * 0.06f, w * 1.2f, col);
        gfx_circle(c, cx, cy + s * 0.20f, s * 0.06f, col);
        break;
    case IC_BOX:
        gfx_rrect_stroke(c, rect(cx - s * 0.30f, cy - s * 0.20f, s * 0.60f, s * 0.48f), s * 0.05f, w, col);
        gfx_line(c, cx - s * 0.34f, cy - s * 0.20f, cx + s * 0.34f, cy - s * 0.20f, w, col);
        gfx_line(c, cx - s * 0.10f, cy - s * 0.04f, cx + s * 0.10f, cy - s * 0.04f, w, col);
        break;
    case IC_SCREENS: case IC_SCREENS_T: case IC_SCREENS_B:
    {
        Rect t = rect(cx - s * 0.36f, cy - s * 0.38f, s * 0.72f, s * 0.36f), b = rect(cx - s * 0.27f, cy + s * 0.06f, s * 0.54f, s * 0.32f);
        if (k == IC_SCREENS_T) { gfx_rrect(c, t, s * 0.05f, col, col); } else { gfx_rrect_stroke(c, t, s * 0.05f, w, col); }
        if (k == IC_SCREENS_B) { gfx_rrect(c, b, s * 0.05f, col, col); } else { gfx_rrect_stroke(c, b, s * 0.05f, w, col); }
        break;
    }
    case IC_REFRESH:
    {
        /* an open circle (gap at the top right) with the arrowhead on its end */
        float r = s * 0.28f, pi = 3.14159265f;
        float a0 = -0.15f * pi, a1 = a0 + 1.6f * pi;
        int n = 28;
        float px = cx + r * cosf(a0), py = cy + r * sinf(a0);
        for (int i = 1; i <= n; i++)
        {
            float a = a0 + (a1 - a0) * i / n;
            float nx = cx + r * cosf(a), ny = cy + r * sinf(a);
            gfx_line(c, px, py, nx, ny, w, col);
            px = nx; py = ny;
        }
        /* arrowhead pointing along the arc's direction at its end */
        float dx = -sinf(a1), dy = cosf(a1), L = s * 0.17f;
        float ca = 0.7071f;
        float b1x = -(dx * ca - dy * ca), b1y = -(dx * ca + dy * ca);
        float b2x = -(dx * ca + dy * ca), b2y = -(-dx * ca + dy * ca);
        gfx_line(c, px, py, px + b1x * L, py + b1y * L, w, col);
        gfx_line(c, px, py, px + b2x * L, py + b2y * L, w, col);
        break;
    }
    case IC_UNDO:
    {
        /* a hooked arrow pointing back: arrowhead on the left, a line to the right, a half turn down and back */
        float top = cy - s * 0.16f, r = s * 0.2f, ax = cx - s * 0.32f, rx = cx + s * 0.1f;
        gfx_line(c, ax, top, rx, top, w, col);
        gfx_line(c, ax, top, ax + s * 0.14f, top - s * 0.14f, w, col);
        gfx_line(c, ax, top, ax + s * 0.14f, top + s * 0.14f, w, col);
        float pi = 3.14159265f, px = rx, py = top;
        for (int i = 1; i <= 16; i++)
        {
            float a = -pi / 2 + pi * i / 16;
            float nx = rx + r * cosf(a), ny = top + r + r * sinf(a);
            gfx_line(c, px, py, nx, ny, w, col);
            px = nx; py = ny;
        }
        gfx_line(c, px, py, cx - s * 0.14f, py, w, col);
        break;
    }
    case IC_TRASH:
        /* a bin: lid with a handle, body narrowing to the bottom, two ribs */
        gfx_line(c, cx - s * 0.32f, cy - s * 0.24f, cx + s * 0.32f, cy - s * 0.24f, w, col);
        gfx_line(c, cx - s * 0.10f, cy - s * 0.24f, cx - s * 0.08f, cy - s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.08f, cy - s * 0.34f, cx + s * 0.08f, cy - s * 0.34f, w, col);
        gfx_line(c, cx + s * 0.08f, cy - s * 0.34f, cx + s * 0.10f, cy - s * 0.24f, w, col);
        gfx_line(c, cx - s * 0.24f, cy - s * 0.16f, cx - s * 0.19f, cy + s * 0.34f, w, col);
        gfx_line(c, cx + s * 0.24f, cy - s * 0.16f, cx + s * 0.19f, cy + s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.19f, cy + s * 0.34f, cx + s * 0.19f, cy + s * 0.34f, w, col);
        gfx_line(c, cx - s * 0.07f, cy - s * 0.06f, cx - s * 0.06f, cy + s * 0.22f, w * 0.8f, col);
        gfx_line(c, cx + s * 0.07f, cy - s * 0.06f, cx + s * 0.06f, cy + s * 0.22f, w * 0.8f, col);
        break;
    }
}

/* ------------------------------------------------------------------ widgets */
enum { B_NORMAL, B_PRIMARY, B_DANGER, B_QUIET };

static bool button(Canvas *c, const char *id, int idx, Rect r, const char *label, int kind, bool enabled, int ic)
{
    uint32_t hid = hash_id(id, idx);
    bool clicked = hit(hid, r, enabled);
    bool pressed = U.down && U.input && !U.dragging && in_rect(r, U.px, U.py) && enabled;
    romui_state st = !enabled ? ROMUI_STATE_DISABLED : pressed ? ROMUI_STATE_PRESSED : ROMUI_STATE_NORMAL;
    uint32_t fg;
    if (kind == B_QUIET)
    {
        /* the kit's link button: accent text, a light wash while pressed or focused */
        if (pressed || focused(hid)) { gfx_rrect(c, r, D(g_rm.radius_ctrl), T->hover, T->hover); }
        fg = enabled ? T->acc : T->mut;
    }
    else if (g_glass)
    {
        int gk = kind == B_PRIMARY ? GL_PRIMARY : kind == B_DANGER ? GL_DANGER : GL_NORMAL;
        int gs = !enabled ? GL_ST_DISABLED : pressed ? GL_ST_PRESSED : GL_ST_NORMAL;
        glass_button(c, &GT, r, gk, gs);
        fg = glass_button_ink(&GT, gk, gs);
    }
    else
    {
        romui_button(R(c), RR(r), "", kind == B_PRIMARY ? ROMUI_BTN_PRIMARY : kind == B_DANGER ? ROMUI_BTN_DANGER : ROMUI_BTN_NORMAL, st);
        fg = (kind == B_PRIMARY || kind == B_DANGER) ? (enabled ? 0xffffffff : 0xaaffffff) : (enabled ? T->fg : argb_a(T->mut, 130));
    }
    int ts = r.h < S(70) ? T_SMALL : T_BODY;
    float tw = gfx_text_w(ts, label), isz = r.h * 0.5f;
    /* the gap between icon and label only when there is a label: an icon-only button
       (the Library's Delete) has its icon dead centre */
    float gap = (ic >= 0 && label[0]) ? S(10) : 0;
    float total = tw + (ic >= 0 ? isz + gap : 0);
    float x = r.x + (r.w - total) / 2;
    if (ic >= 0) { icon(c, ic, x + isz / 2, r.y + r.h / 2, isz, fg); x += isz + gap; }
    text(c, ts, x, r.y + (r.h - gfx_line_h(ts)) / 2, label, fg);
    if (focused(hid)) { focus_ring(c, r, g_glass && kind != B_QUIET ? r.h / 2 : D(g_rm.radius_ctrl)); }
    return clicked;
}

static float button_w(const char *label, float h, bool ic)
{
    int ts = h < S(70) ? T_SMALL : T_BODY;
    return gfx_text_w(ts, label) + S(64) + (ic ? h * 0.5f + S(10) : 0);
}

/* a settings row with the kit's switch on the right; the whole row toggles it */
static bool toggle(Canvas *c, const char *id, Rect row, const char *label, const char *caption, bool *v)
{
    uint32_t hid = hash_id(id, 0);
    bool clicked = hit(hid, row, true);
    if (clicked) { *v = !*v; }
    bool pressed = U.down && U.input && !U.dragging && in_rect(row, U.px, U.py);
    float sw = D(g_rm.check * 1.3f * 1.7f);
    Rect sr = rect(row.x + S(24), row.y, row.w - S(48), row.h);
    float tx = row.x + S(28), maxw = row.w - sw - S(84);
    if (caption)
    {
        text_fit(c, T_BODY, tx, row.y + row.h / 2 - gfx_line_h(T_BODY) + S(2), maxw, label, T->fg, false);
        text_fit(c, T_SMALL, tx, row.y + row.h / 2 + S(6), maxw, caption, T->mut, false);
    }
    else { text_fit(c, T_BODY, tx, row.y + (row.h - gfx_line_h(T_BODY)) / 2, maxw, label, T->fg, false); }
    if (g_glass)
    {
        float h = D(g_rm.check * 1.3f), w = h * 1.7f;
        glass_switch(c, &GT, rect(sr.x + sr.w - w, sr.y + (sr.h - h) / 2, w, h), *v, pressed);
    }
    else { romui_switch(R(c), RR(sr), NULL, *v, pressed ? ROMUI_STATE_PRESSED : ROMUI_STATE_NORMAL); }
    if (focused(hid)) { focus_ring(c, row, D(12)); }
    return clicked;
}

/* the kit's pill; good/warn/bad get a status dot */
static romui_tone tone_of(uint32_t col)
{
    if (col == T->good) { return ROMUI_TONE_GOOD; }
    if (col == T->warn) { return ROMUI_TONE_WARN; }
    if (col == T->bad) { return ROMUI_TONE_BAD; }
    return ROMUI_TONE_NORMAL;
}
static int gl_tone(romui_tone t) { return t == ROMUI_TONE_GOOD ? GL_TONE_GOOD : t == ROMUI_TONE_WARN ? GL_TONE_WARN : t == ROMUI_TONE_BAD ? GL_TONE_BAD : t == ROMUI_TONE_ACCENT ? GL_TONE_ACCENT : GL_TONE_NORMAL; }
static float pill_w(const char *label, romui_tone tone)
{
    if (g_glass) { return glass_pill_w(label, gl_tone(tone)); }
    float fs = g_rm.font[ROMUI_TEXT_SMALL];
    bool dot = tone == ROMUI_TONE_GOOD || tone == ROMUI_TONE_WARN || tone == ROMUI_TONE_BAD;
    return k_measure(0, label, fs * DPX, 400, 0) + D(fs * 1.75f + (dot ? fs : 0));
}
static void chip(Canvas *c, float x, float cy, const char *label, uint32_t col, bool right_align)
{
    romui_tone tone = tone_of(col);
    float w = pill_w(label, tone), h = D(g_rm.font[ROMUI_TEXT_SMALL] * 2.1f);
    if (right_align) { x -= w; }
    if (g_glass) { glass_pill(c, &GT, x, cy, label, gl_tone(tone)); return; }
    romui_pill(R(c), x / DPX, (cy - h / 2) / DPX, label, tone, NULL);
}

static float chip_w(const char *label) { return pill_w(label, ROMUI_TONE_GOOD); }

/* the kit's progress track */
static void bar(Canvas *c, Rect r, double frac, uint32_t col)
{
    if (frac < 0) { frac = 0; }
    if (frac > 1) { frac = 1; }
    if (g_glass) { glass_bar(c, &GT, r, frac, col == T->warn || col == T->bad, false, 0.35f); return; }
    gfx_rrect(c, r, r.h / 2, g_rt.track, g_rt.track);
    if (frac > 0) { gfx_rrect(c, rect(r.x, r.y, (float)(r.w * frac) < r.h ? r.h : (float)(r.w * frac), r.h), r.h / 2, col, col); }
}

/* scroll view: call begin, draw rows with y offset -off, then end */
static void scroll_begin(Canvas *c, Scroll *s, Rect view)
{
    s->view = view; s->view_h = view.h;
    if (U.down && !U.drag_sc && U.input && in_rect(view, U.sx, U.sy) && !U.dragging) { U.drag_sc = s; }
    set_clip(c, view);
    U.cur_sc = s;
}

static void scroll_end(Canvas *c, Scroll *s, float content)
{
    s->content = content;
    float maxo = content - s->view_h;
    if (maxo < 0) { maxo = 0; }
    if (s->follow_end) { s->off = maxo; }
    if (s->off > maxo) { s->off = maxo; s->vel = 0; }
    if (s->off < 0) { s->off = 0; s->vel = 0; }
    U.cur_sc = NULL;
    no_clip(c);
    if (content > s->view_h + 1)
    {
        float th = s->view_h * s->view_h / content;
        if (th < S(60)) { th = S(60); }
        float ty = s->view.y + (s->view_h - th) * (s->off / maxo);
        /* in the gutter just right of the view, never over the rows' right edges */
        gfx_rrect(c, rect(s->view.x + s->view.w + S(6), ty, D(4), th), D(2), T->box, T->box);
    }
}

static void row_bg(Canvas *c, Rect r, uint32_t id)
{
    bool pressed = U.down && U.input && !U.dragging && in_rect(r, U.px, U.py) && in_rect(U.clip, U.px, U.py);
    card(c, r, D(g_rm.radius_row + 2), pressed);
    if (focused(id)) { focus_ring(c, r, D(g_rm.radius_row + 2)); }
}

/* ------------------------------------------------------------------ layout pieces */
#define NPAGES 5
enum { PG_SORT, PG_LIB, PG_ACT, PG_SET, PG_BK };
/* the tabs, left to right. The Library holds the storage overview, the systems, each system's games
   and the folder browser (Storage was a tab of its own in 1.8). */
static const int k_order[NPAGES] = { PG_SORT, PG_LIB, PG_BK, PG_ACT, PG_SET };
static const char *k_pages[NPAGES] = { "Sort", "Library", "Backups", "Activity", "Settings" };
static int tab_of(int page) { for (int i = 0; i < NPAGES; i++) { if (k_order[i] == page) { return i; } } return 0; }

static void go_page(int p)
{
    if (p < 0 || p >= NPAGES) { p = PG_SORT; }
    U.page = p; U.in_folder = false; U.br_open = false; U.modal = M_NONE;
    if (p == PG_SORT || p == PG_LIB) { engine_refresh(); }
    if (p == PG_LIB && !E.prog.busy) { engine_scan_library(); }   /* read afresh each visit: no Rescan button needed */
    if (p == 2) { sc_log.follow_end = true; }
    U.again = true;
}

UiState *ui_new(void) { UiState *s = calloc(1, sizeof(UiState)); s->here = -1; return s; }
void ui_set_screens(UiState *s, int screens, int here, bool other_open) { s->screens = screens; s->here = here; s->other_open = other_open; }
int ui_take_action(UiState *s) { int a = s->action; s->action = 0; return a; }
/* 4 was the Storage tab: it is the Library now */
void ui_open_page(UiState *s, int p) { Up = s; U.page = p == 4 ? PG_LIB : p == 5 ? PG_BK : p; if (p == 4 || p == PG_LIB) { U.br_open = false; U.in_folder = false; } }

static const char *auto_state(uint32_t *col)
{
    if (!E.cfg.auto_sort) { *col = T->mut; return "Auto-sort off"; }
    if (E.prog.busy) { *col = T->acc; return "Working"; }
    *col = T->good;
    return "Watching Downloads";
}

/* the kit's header: "ROM Tools", version badge and status on the left; the Screens button and the
   segmented page tabs on the right. The same layout on both screens; the narrow one drops the badge
   and shortens the status to its dot. */
static void header(Canvas *c, Rect r)
{
    float x = r.x + S(8), cy = r.y + r.h / 2;
    float scr_w = U.screens >= 2 ? D(g_rm.icon_btn_w) + S(20) : 0;
    /* tabs: as wide as the longest label needs, right aligned; narrower (and a smaller title) when tight */
    float tw = 0;
    for (int i = 0; i < NPAGES; i++) { float w = gfx_text_w(T_STRONG, k_pages[i]); if (w > tw) { tw = w; } }
    tw += S(64);
    int ts = T_TITLE;
    float room = r.w - S(8) - scr_w - S(20) - S(40);
    if (gfx_text_w(ts, "ROM Tools") + tw * NPAGES > room) { tw = (tw - S(64)) + S(36); }
    if (gfx_text_w(ts, "ROM Tools") + tw * NPAGES > room) { ts = T_SECTION; }
    text(c, ts, x, cy - gfx_line_h(ts) / 2, "ROM Tools", T->fg);
    x += gfx_text_w(ts, "ROM Tools") + S(22);
    uint32_t col;
    const char *st = auto_state(&col);
    romui_tone tone = col == T->good ? ROMUI_TONE_GOOD : col == T->acc ? ROMUI_TONE_ACCENT : ROMUI_TONE_MUTED;
    float sh = D(g_rm.seg_h) + S(8);
    Rect seg = rect(r.x + r.w - tw * NPAGES - D(4), cy - sh / 2, tw * NPAGES + D(4), sh);
    float right = seg.x - S(20);
    if (U.screens >= 2)
    {
        float bw = D(g_rm.icon_btn_w), bh = sh;
        Rect b = rect(right - bw, cy - bh / 2, bw, bh);
        uint32_t id = hash_id("screens", 0);
        if (hit(id, b, true)) { U.modal = M_SCREENS; U.again = true; }
        bool pressed = U.down && U.input && !U.dragging && in_rect(b, U.px, U.py);
        if (g_glass) { glass_button(c, &GT, b, GL_NORMAL, pressed ? GL_ST_PRESSED : GL_ST_NORMAL); }
        else { romui_button(R(c), RR(b), "", ROMUI_BTN_NORMAL, pressed ? ROMUI_STATE_PRESSED : ROMUI_STATE_NORMAL); }
        icon(c, U.here == 0 ? IC_SCREENS_T : U.here == 1 ? IC_SCREENS_B : IC_SCREENS, b.x + b.w / 2, b.y + b.h / 2, S(42), U.other_open ? T->acc : T->fg);
        if (focused(id)) { focus_ring(c, b, g_glass ? b.h / 2 : D(g_rm.radius_ctrl)); }
        right = b.x - S(20);
    }
    /* version badge and status, when there's room */
    char ver[24];
    snprintf(ver, sizeof ver, "v%s", APP_VERSION);
    float fs = g_rm.font[ROMUI_TEXT_TINY];
    float bw = g_glass ? glass_badge_w(ver) : k_measure(0, ver, fs * DPX, 600, 0) + D(fs * 1.45f), bh = D(fs * 1.8f);
    float stw = D(g_rm.font[ROMUI_TEXT_BODY] * 1.6f) + k_measure(0, st, D(g_rm.font[ROMUI_TEXT_BODY]), 400, 0);
    if (x + bw + S(24) + stw < right)
    {
        if (g_glass) { glass_badge(c, &GT, x, cy, ver); } else { romui_badge(R(c), x / DPX, (cy - bh / 2) / DPX, ver, NULL); }
        x += bw + S(28);
        romui_status(R(c), RR(rect(x, cy - S(30), right - x, S(60))), st, tone);
    }
    else if (x + S(30) < right)
    {
        float d = D(g_rm.font[ROMUI_TEXT_BODY] * 0.92f);
        romui_fill_circle(R(c), (x + d / 2) / DPX, cy / DPX, d / 2 / DPX, romui_alpha(romui_tone_color(&g_rt, tone), 45));
        romui_fill_circle(R(c), (x + d / 2) / DPX, cy / DPX, d * 0.29f / DPX, romui_tone_color(&g_rt, tone));
    }
    /* the tabs, one tap target per segment */
    if (g_glass) { glass_segment(c, &GT, seg, (const char *const *)k_pages, NPAGES, tab_of(U.page)); }
    else { romui_segment(R(c), RR(seg), (const char *const *)k_pages, NPAGES, tab_of(U.page)); }
    float in = g_glass ? D(3) : D(2), cw = (seg.w - in * 2) / NPAGES;
    for (int i = 0; i < NPAGES; i++)
    {
        Rect b = rect(seg.x + in + cw * i, seg.y + in, cw, seg.h - in * 2);
        uint32_t id = hash_id("nav", i);
        if (hit(id, b, true)) { go_page(k_order[i]); }
        if (focused(id)) { focus_ring(c, b, g_glass ? b.h / 2 : D(g_rm.radius_ctrl - 1)); }
    }
}

/* header of a page: title, optional subtitle; returns the y below it */
static float page_header(Canvas *c, Rect cr, const char *title, const char *sub, float right_reserve)
{
    float x = cr.x + S(40), y = cr.y + S(34);
    text_fit(c, T_SECTION, x, y, cr.w - S(80) - right_reserve, title, T->fg, false);
    y += gfx_line_h(T_SECTION) + S(4);
    if (sub) { text_fit(c, T_SMALL, x, y, cr.w - S(80) - right_reserve, sub, T->mut, true); y += gfx_line_h(T_SMALL); }
    return y + S(22);
}

/* progress card for the running job; returns its height (0 when idle) */
static float progress_card(Canvas *c, float x, float y, float w, int area)
{
    Progress *p = &E.prog;
    if (!p->busy || (area >= 0 && p->area != area)) { return 0; }
    float pad = D(g_rm.pad);
    float ph = D(g_rm.font[ROMUI_TEXT_STRONG] * 1.4f + g_rm.font[ROMUI_TEXT_SMALL] * 1.4f + 10 + g_rm.bar_h);
    float h = ph + pad * 2;
    Rect r = rect(x, y, w, h);
    card(c, r, D(g_rm.radius_card), false);
    float bh = D(g_rm.ctrl_h) - S(16), bw = button_w("Stop", bh, false);
    if (button(c, "stop", 0, rect(r.x + r.w - pad - bw, r.y + (h - bh) / 2, bw, bh), "Stop", B_NORMAL, true, -1)) { engine_stop(); engine_log("Stopping…"); }
    /* label (with what it's working on) and a numbers line, the kit's percentage and bar */
    char label[300], line[200] = "";
    if (p->detail[0]) { snprintf(label, sizeof label, "%s  ·  %s", p->label, p->detail); } else { snprintf(label, sizeof label, "%s", p->label); }
    double frac = 0;
    if (!p->indeterminate)
    {
        frac = p->total > 0 ? (double)p->done / (double)p->total : (p->files_total ? (double)p->files_done / p->files_total : 0);
        char a[32], b[32], sp[32], eta[32];
        double el = now_s() - p->t0;
        double speed = el > 0.5 ? p->done / el : 0;
        fmt_size(a, sizeof a, (double)p->done); fmt_size(b, sizeof b, (double)p->total);
        fmt_size(sp, sizeof sp, speed);
        fmt_span(eta, sizeof eta, speed > 0 ? (p->total - p->done) / speed : 0);
        if (p->total > 0) { snprintf(line, sizeof line, "%d of %d files  ·  %s of %s  ·  %s/s  ·  %s left", p->files_done, p->files_total, a, b, sp, eta); }
        else
        {
            /* file count only (deleting): time left from files per second */
            double fps = el > 0.5 ? p->files_done / el : 0;
            fmt_span(eta, sizeof eta, fps > 0 ? (p->files_total - p->files_done) / fps : 0);
            snprintf(line, sizeof line, "%d of %d files  ·  %s left", p->files_done, p->files_total, fps > 0 ? eta : "…");
        }
    }
    else { snprintf(line, sizeof line, "Working…"); U.anim = true; }
    double t = now_s();
    /* the kit's progress block, beside the Stop button */
    Rect pr = rect(r.x + pad, r.y + pad, r.w - pad * 2 - bw - S(32), ph);
    if (g_glass) { glass_progress(c, &GT, pr, D(g_rm.bar_h), label, line, (float)frac, p->indeterminate, (float)(t - (long)t), false); }
    else { romui_progress(R(c), RR(pr), label, line, (float)frac, p->indeterminate, (float)(t - (long)t), 0); }
    return h + S(20);
}

/* ------------------------------------------------------------------ Sort page */
static bool sortable(const DlItem *it) { return it->kind == DK_ROM || it->kind == DK_EXTRACT || it->kind == DK_UNSORTED || it->kind == DK_UNPACK; }

/* Sort now: shows the preview first (Settings > Preview before sorting), or sorts straight away */
static void sort_now(void)
{
    if (E.prog.busy) { return; }
    if (E.cfg.preview) { U.modal = M_PREVIEW; sc_prev.off = 0; U.again = true; }
    else { engine_sort_all(); }
}
static const char *dl_status(const DlItem *it, char *buf, size_t n, uint32_t *col, int *ic)
{
    const char *where = it->storage == ST_SD ? "SD" : "Internal";
    if (it->nofit && sortable(it)) { *col = T->warn; *ic = IC_WARN; return "Not enough space"; }
    if (it->held && sortable(it)) { *col = T->mut; *ic = IC_UNDO; return "Put back"; }
    switch (it->kind)
    {
    case DK_WAIT: *col = T->warn; *ic = IC_CLOCK; return "Downloading";
    case DK_ARCHIVE: *col = T->bad; *ic = IC_WARN; return it->failed ? "Unpack failed" : "Can't unpack";
    case DK_PARTS: *col = T->warn; *ic = IC_CLOCK; return "Waiting for parts";
    case DK_SKIP: *col = T->mut; *ic = IC_FILE; return "Left in place";
    case DK_UNPACK: *col = T->good; *ic = IC_BOX; if (it->sys < 0) { snprintf(buf, n, "%s · _Unsorted (unpack)", where); } else { snprintf(buf, n, "%s · %s (unpack)", where, g_systems[it->sys].folder); } return buf;
    case DK_UNSORTED: *col = T->mut; *ic = IC_WARN; snprintf(buf, n, "%s · _Unsorted", where); return buf;
    case DK_EXTRACT: *col = T->good; *ic = IC_BOX; snprintf(buf, n, "%s · %s (unzip)", where, g_systems[it->sys].folder); return buf;
    default: *col = T->good; *ic = IC_CHECK; snprintf(buf, n, "%s · %s", where, g_systems[it->sys].folder); return buf;
    }
}

static void page_sort(Canvas *c, Rect cr)
{
    float right = cr.x + cr.w - S(40);
    /* auto-sort switch in the header */
    bool v = E.cfg.auto_sort;
    float tw = S(380);
    if (cr.w < S(1100)) { tw = S(330); }
    Rect tr = rect(right - tw, cr.y + S(28), tw, S(92));
    card(c, tr, S(46), false);
    if (toggle(c, "autosort", tr, "Auto-sort", NULL, &v)) { E.cfg.auto_sort = v; engine_save(); engine_log(v ? "Auto-sort on" : "Auto-sort off"); }
    float y = page_header(c, cr, "Sort downloads", E.cfg.downloads, tw + S(20));

    int ready = 0, waiting = 0, other = 0, skipped = 0, nospace = 0;
    long long ready_b = 0;
    for (int i = 0; i < E.ndl; i++)
    {
        const DlItem *it = &E.dl[i];
        if (sortable(it) && it->nofit) { nospace++; }
        else if (sortable(it)) { ready++; ready_b += it->size; }
        else if (it->kind == DK_WAIT || it->kind == DK_PARTS) { waiting++; }
        else if (it->kind == DK_SKIP) { skipped++; }
        else { other++; }
    }
    float x = cr.x + S(40), w = cr.w - S(80);
    float bh = S(80);
    float b1 = button_w("Sort now", bh, true);
    if (button(c, "sortnow", 0, rect(x, y, b1, bh), "Sort now", B_PRIMARY, ready > 0 && !E.prog.busy, IC_SORT)) { sort_now(); }
    float b2 = button_w("Refresh", bh, true);
    if (button(c, "refresh", 0, rect(x + b1 + S(16), y, b2, bh), "Refresh", B_NORMAL, true, IC_REFRESH)) { engine_refresh(); engine_log("Refreshed"); }
    char sum[160], sz[32];
    fmt_size(sz, sizeof sz, (double)ready_b);
    if (ready) { snprintf(sum, sizeof sum, "%d ready (%s)%s", ready, sz, waiting ? "" : ""); } else { snprintf(sum, sizeof sum, "Nothing to sort"); }
    float sx = x + b1 + b2 + S(44);
    text_fit(c, T_STRONG, sx, y + S(6), right - sx, sum, T->fg, false);
    char sub[120];
    {
        size_t k = (size_t)snprintf(sub, sizeof sub, "%d downloading", waiting);
        if (nospace && k < sizeof sub) { k += (size_t)snprintf(sub + k, sizeof sub - k, "  ·  %d won't fit", nospace); }
        if (other && k < sizeof sub) { k += (size_t)snprintf(sub + k, sizeof sub - k, "  ·  %d can't unpack", other); }
        if (skipped && k < sizeof sub) { snprintf(sub + k, sizeof sub - k, "  ·  %d skipped", skipped); }
    }
    text_fit(c, T_SMALL, sx, y + S(6) + gfx_line_h(T_STRONG), right - sx, sub, T->mut, false);
    y += bh + S(26);
    y += progress_card(c, x, y, w, PA_SORT);

    text(c, T_TINY, x + S(4), y, "IN YOUR DOWNLOADS FOLDER", T->mut);
    y += gfx_line_h(T_TINY) + S(12);
    Rect view = rect(x - S(8), y, w + S(16), cr.y + cr.h - S(24) - y);
    if (!E.dl_valid || E.ndl == 0)
    {
        Rect er = rect(x, y, w, S(200));
        card(c, er, S(24), false);
        icon(c, IC_CHECK, er.x + S(70), er.y + S(100), S(60), T->good);
        const char *msg = !E.dl_valid ? "The Downloads folder could not be opened. Check it in Settings."
                                      : "All clear. New ROMs that land in Downloads are sorted automatically while ROM Tools is open.";
        text_wrap(c, T_BODY, er.x + S(130), er.y + S(54), er.w - S(170), msg, T->fg, true);
        return;
    }
    scroll_begin(c, &sc_dl, view);
    float rh = S(112), gap = S(12);
    for (int i = 0; i < E.ndl; i++)
    {
        float ry = y + i * (rh + gap) - sc_dl.off;
        if (ry + rh < view.y - rh - gap || ry > view.y + view.h + rh + gap) { continue; }
        const DlItem *it = &E.dl[i];
        Rect r = rect(x, ry, w, rh);
        uint32_t id = hash_id("dl", i);
        row_bg(c, r, id);
        if (hit(id, r, true))
        {
            U.modal = M_DL_ITEM;
            size_t k = strlen(it->name); if (k > 255) { k = 255; } memcpy(U.m_name, it->name, k); U.m_name[k] = 0;
            U.m_kind = it->kind; U.m_sys = it->sys; U.m_size = it->size; U.m_storage = it->storage;
            U.m_unpacked = it->unpacked; U.m_nparts = it->nparts; U.m_failed = it->failed; snprintf(U.m_note, sizeof U.m_note, "%s", it->note); snprintf(U.m_dext, sizeof U.m_dext, "%s", it->dext);
        }
        char buf[120], s[32];
        uint32_t col; int ic;
        const char *st = dl_status(it, buf, sizeof buf, &col, &ic);
        gfx_circle(c, r.x + S(56), r.y + rh / 2, S(32), argb_a(col, 40));
        icon(c, ic, r.x + S(56), r.y + rh / 2, S(44), col);
        float cw = chip_w(st);
        chip(c, r.x + r.w - S(24), r.y + rh / 2, st, col, true);
        float tx = r.x + S(108), maxw = r.w - S(108) - cw - S(48);
        text_fit(c, T_BODY, tx, r.y + S(18), maxw, it->name, T->fg, true);
        fmt_size(s, sizeof s, (double)it->size);
        char meta[200];
        if (it->nofit && sortable(it))
        {
            char ns[32];
            fmt_size(ns, sizeof ns, (double)it->need);
            snprintf(meta, sizeof meta, "%s  ·  needs %s free on %s", s, ns, it->storage == ST_SD ? "the SD card" : "internal storage");
        }
        else if (it->held && sortable(it)) { snprintf(meta, sizeof meta, "%s  ·  put back by Undo, so auto-sort leaves it (Sort now still sorts it)", s); }
        else if (it->kind == DK_ARCHIVE || it->kind == DK_PARTS || it->kind == DK_SKIP) { snprintf(meta, sizeof meta, "%s  ·  %s", s, it->note); }
        else if (it->kind == DK_WAIT) { snprintf(meta, sizeof meta, "%s  ·  waiting for the download to finish", s); }
        else if (it->kind == DK_UNPACK)
        {
            char us[32];
            fmt_size(us, sizeof us, (double)it->unpacked);
            snprintf(meta, sizeof meta, "%s%s  ·  %s  ·  unpacks to %s", s, it->nparts > 1 ? " in parts" : "", it->sys >= 0 ? sys_title(it->sys) : "no system found", us);
        }
        else { snprintf(meta, sizeof meta, "%s  ·  %s", s, sys_title(it->sys)); }
        text_fit(c, T_SMALL, tx, r.y + S(18) + gfx_line_h(T_BODY) + S(4), maxw, meta, T->mut, false);
    }
    scroll_end(c, &sc_dl, E.ndl * (rh + gap));
}

/* ------------------------------------------------------------------ Library page */
static void page_folder(Canvas *c, Rect cr);
static void page_storage(Canvas *c, Rect cr);
static void br_open(const char *path, bool fresh);
static void storage_card(Canvas *c, Rect r, int st);
static void sys_look(int s, const char **tag, int *maker);
static uint32_t maker_col(int m);

static void page_library(Canvas *c, Rect cr)
{
    if (U.br_open) { page_storage(c, cr); return; }
    if (U.in_folder) { page_folder(c, cr); return; }
    /* empty system folders stay hidden until a ROM lands in them */
    static int *vis; static int vis_cap;
    if (vis_cap < E.nlib) { int *nv = realloc(vis, sizeof(int) * (size_t)E.nlib); if (nv) { vis = nv; vis_cap = E.nlib; } }
    int nvis = 0, total_games = 0; long long total_b = 0;
    for (int i = 0; i < E.nlib && i < vis_cap; i++)
    {
        int f = E.lib[i].files[0] + E.lib[i].files[1];
        if (f > 0) { vis[nvis++] = i; }
        if (E.lib[i].sys >= 0) { total_games += E.lib[i].games[0] + E.lib[i].games[1]; }
        total_b += E.lib[i].bytes[0] + E.lib[i].bytes[1];
    }
    char sub[160], sz[32];
    fmt_size(sz, sizeof sz, (double)total_b);
    snprintf(sub, sizeof sub, "%d system%s  ·  %d game%s  ·  %s", nvis, nvis == 1 ? "" : "s", total_games, total_games == 1 ? "" : "s", sz);
    float y = page_header(c, cr, "Library", E.lib_valid ? sub : "Reading…", 0);
    float x = cr.x + S(40), w = cr.w - S(80);

    /* both storages: used, free, and tap one to look through its folders */
    float ch = S(226), gapc = S(20);   /* room for the bar below the icon and the used line */
    storage_card(c, rect(x, y, (w - gapc) / 2, ch), ST_INT);
    storage_card(c, rect(x + (w + gapc) / 2, y, (w - gapc) / 2, ch), ST_SD);
    y += ch + S(20);
    if (!E.cfg.use_sd && E.sd_ok)
    {
        /* the SD card is switched off in Settings: say so, with a one-tap way back */
        const char *msg = "\"Use the SD card\" is off, so new ROMs go to internal storage. Games already on the card stay where they are.";
        float bw = button_w("Turn on", S(72), false);
        float th = text_wrap(c, T_SMALL, 0, 0, w - bw - S(96), msg, T->fg, false);
        Rect nr = rect(x, y, w, th + S(44) > S(96) ? th + S(44) : S(96));
        card(c, nr, S(24), false);
        text_wrap(c, T_SMALL, nr.x + S(28), nr.y + (nr.h - th) / 2, w - bw - S(96), msg, T->fg, true);
        if (button(c, "sd_on", 0, rect(nr.x + nr.w - bw - S(24), nr.y + (nr.h - S(72)) / 2, bw, S(72)), "Turn on", B_PRIMARY, true, -1))
        {
            E.cfg.use_sd = true; engine_save(); engine_refresh(); E.lib_valid = false;
        }
        y += nr.h + S(20);
    }
    y += progress_card(c, x, y, w, PA_LIB);
    y += progress_card(c, x, y, w, PA_STORE);
    text(c, T_TINY, x + S(4), y, "SYSTEMS", T->mut);
    y += gfx_line_h(T_TINY) + S(12);
    Rect view = rect(x - S(8), y, w + S(16), cr.y + cr.h - S(24) - y);
    if (E.lib_valid && nvis == 0)
    {
        Rect er = rect(x, y, w, S(160));
        card(c, er, S(24), false);
        text_wrap(c, T_BODY, er.x + S(40), er.y + S(40), er.w - S(80), "No ROMs yet. Sorted ROMs will show up here, grouped by system.", T->fg, true);
        return;
    }
    scroll_begin(c, &sc_lib, view);
    float rh = S(112), gap = S(12);
    for (int v = 0; v < nvis; v++)
    {
        int i = vis[v];
        float ry = y + v * (rh + gap) - sc_lib.off;
        if (ry + rh < view.y - rh - gap || ry > view.y + view.h + rh + gap) { continue; }
        LibSys *l = &E.lib[i];
        Rect r = rect(x, ry, w, rh);
        uint32_t id = hash_id("lib", i);
        int want = storage_for(&E.cfg, E.sd_ok, l->folder);
        /* only flag misplaced systems while the SD card is in use: turning it off changes where new ROMs
           go, it doesn't mean everything already on the card should come back to internal storage */
        bool wrong = E.cfg.use_sd && E.sd_ok && l->sys >= 0 && l->present[1 - want] && l->files[1 - want] > 0;
        /* "Move" button on the right when the folder is on the wrong storage */
        float mbw = 0;
        if (wrong)
        {
            mbw = button_w("Fix", S(62), false);
            Rect mb = rect(r.x + r.w - mbw - S(20), r.y + (rh - S(62)) / 2, mbw, S(62));
            row_bg(c, r, id);
            if (button(c, "fix", i, mb, "Fix", B_PRIMARY, !E.prog.busy, -1))
            {
                U.modal = M_CONFIRM_FIX;
                snprintf(U.m_name, sizeof U.m_name, "%s", l->folder);
                U.m_storage = want;
            }
        }
        else { row_bg(c, r, id); }
        if (hit(id, rect(r.x, r.y, r.w - mbw - S(30), r.h), true))
        {
            snprintf(U.folder, sizeof U.folder, "%s", l->folder);
            U.in_folder = true; sc_dir.off = 0; U.br_sort = 0; U.br_ret[0] = 0;
            E.dir_valid = false;
            engine_list_folder(U.folder);
        }
        /* pills from the right first, so the name and details fit the space that's left */
        float cx = r.x + r.w - S(24) - (wrong ? mbw + S(16) : 0);
        if (!wrong) { icon(c, IC_CHEV_R, cx - S(12), r.y + rh / 2, S(40), T->mut); cx -= S(40); }
        if (wrong)
        {
            char wb[64];
            snprintf(wb, sizeof wb, "Belongs on %s", want == ST_SD ? "SD card" : "Internal");
            chip(c, cx, r.y + rh / 2, wb, T->warn, true);
            cx -= chip_w(wb) + S(10);
        }
        /* where it is now; on the narrow screen the warning says enough */
        if (!wrong || U.wide)
        {
            if (l->present[1] && l->files[1]) { chip(c, cx, r.y + rh / 2, "SD card", T->acc, true); cx -= chip_w("SD card") + S(10); }
            if (l->present[0] && l->files[0]) { chip(c, cx, r.y + rh / 2, "Internal", T->acc2, true); cx -= chip_w("Internal") + S(10); }
        }
        float lx = r.x + S(126);
        if (l->sys >= 0)
        {
            const char *tag; int maker;
            sys_look(l->sys, &tag, &maker);
            Rect tr = rect(r.x + S(16), r.y + (rh - S(64)) / 2, S(92), S(64));
            gfx_rrect(c, tr, S(14), argb_a(maker_col(maker), 46), argb_a(maker_col(maker), 46));
            text_center(c, T_TINY, tr, tag, maker_col(maker));
        }
        else { icon(c, IC_FOLDER, r.x + S(62), r.y + rh / 2, S(44), T->mut); }
        float tw = cx - S(16) - lx;
        const char *title = l->sys >= 0 ? sys_title(l->sys) : l->folder;
        text_fit(c, T_BODY, lx, r.y + S(18), tw, title, T->fg, false);
        char meta[200], a[32];
        int files = l->files[0] + l->files[1];
        fmt_size(a, sizeof a, (double)(l->bytes[0] + l->bytes[1]));
        int games = l->games[0] + l->games[1];
        if (l->sys >= 0) { snprintf(meta, sizeof meta, "%d game%s  ·  %s", games, games == 1 ? "" : "s", a); }
        else { snprintf(meta, sizeof meta, "Folder  ·  %d file%s  ·  %s", files, files == 1 ? "" : "s", a); }
        text_fit(c, T_SMALL, lx, r.y + S(18) + gfx_line_h(T_BODY) + S(4), tw, meta, T->mut, false);
    }
    scroll_end(c, &sc_lib, nvis * (rh + gap));
}

static void games_grid(Canvas *c, float x, float y, float w, float bottom, int sys, bool lib, const int *ord, int n);
static int *g_dir_ord; static int g_dir_cap;
static bool g_grid_both;   /* the system's page has games on both storages: each tile says which */
static int cmp_dir_size(const void *a, const void *b)
{
    const DirEntry *x = &E.dir[*(const int *)a], *y = &E.dir[*(const int *)b];
    if (x->bytes != y->bytes) { return x->bytes > y->bytes ? -1 : 1; }
    return strcasecmp(x->name, y->name);
}

/* a system's page: its games from both storages, with box art; a tap offers Move and Delete */
static void page_folder(Canvas *c, Rect cr)
{
    float x = cr.x + S(40), w = cr.w - S(80);
    float bw = button_w("Back", S(76), true);
    if (button(c, "back", 0, rect(x, cr.y + S(34), bw, S(76)), "Back", B_NORMAL, true, IC_CHEV_L) || (U.back && U.modal == M_NONE))
    {
        U.back = false; U.in_folder = false; U.again = true;
        if (U.br_ret[0])
        {
            /* opened from the folder browser: back to that folder */
            char ret[MAXP]; snprintf(ret, sizeof ret, "%s", U.br_ret); U.br_ret[0] = 0;
            snprintf(U.br_base, sizeof U.br_base, "%s", U.br_ret_base);
            br_open(ret, false);
            return;
        }
        if (!E.lib_valid) { engine_scan_library(); }
        return;
    }
    int s = sys_by_folder(U.folder);
    const char *sortl = U.br_sort ? "Sort: Biggest first" : "Sort: A to Z";
    float sw = s >= 0 ? button_w(sortl, S(76), false) : 0;
    if (s >= 0 && button(c, "dirsort", 0, rect(cr.x + cr.w - S(40) - sw, cr.y + S(34), sw, S(76)), sortl, B_NORMAL, true, -1)) { U.br_sort = !U.br_sort; sc_dir.off = 0; }
    char sub[200];
    int files = 0, games = 0; long long b = 0, on[2] = { 0, 0 };
    for (int i = 0; i < E.ndir; i++)
    {
        files += E.dir[i].files; b += E.dir[i].bytes; on[E.dir[i].storage == ST_SD] += E.dir[i].bytes + 1;
        if (!E.dir[i].dir || folder_kind(E.dir[i].name) == FK_GAME) { games++; }
    }
    char sz[32];
    fmt_size(sz, sizeof sz, (double)b);
    const char *where = on[0] && on[1] ? "Internal and SD card" : on[1] ? "SD card" : "Internal storage";
    if (!E.dir_valid || strcmp(E.dir_folder, U.folder)) { snprintf(sub, sizeof sub, "%s  ·  reading…", U.folder); }
    else if (s >= 0) { snprintf(sub, sizeof sub, "%s  ·  %d game%s  ·  %s", where, games, games == 1 ? "" : "s", sz); }
    else { snprintf(sub, sizeof sub, "%s  ·  %d item%s  ·  %d file%s  ·  %s", U.folder, E.ndir, E.ndir == 1 ? "" : "s", files, files == 1 ? "" : "s", sz); }
    Rect hc = rect(cr.x + bw + S(20), cr.y, cr.w - bw - S(20) - (sw > 0 ? sw + S(20) : 0), cr.h);
    float y = page_header(c, hc, s >= 0 ? sys_title(s) : U.folder, sub, 0);
    y += progress_card(c, x, y, w, PA_LIB);
    y += progress_card(c, x, y, w, PA_STORE);
    Rect view = rect(x - S(8), y, w + S(16), cr.y + cr.h - S(24) - y);
    if (!E.dir_valid || strcmp(E.dir_folder, U.folder)) { return; }
    if (E.ndir == 0) { text(c, T_BODY, x, y + S(20), "This folder is empty.", T->mut); return; }
    if (s >= 0)
    {
        if (g_dir_cap < E.ndir) { int *nn = realloc(g_dir_ord, sizeof(int) * (size_t)E.ndir); if (!nn) { return; } g_dir_ord = nn; g_dir_cap = E.ndir; }
        for (int i = 0; i < E.ndir; i++) { g_dir_ord[i] = i; }
        if (U.br_sort) { qsort(g_dir_ord, (size_t)E.ndir, sizeof(int), cmp_dir_size); }
        /* games first; Updates, DLC, mods and game data folders after them */
        static int *tmp; static int tmp_cap;
        if (tmp_cap < E.ndir) { int *nn = realloc(tmp, sizeof(int) * (size_t)E.ndir); if (!nn) { return; } tmp = nn; tmp_cap = E.ndir; }
        int k = 0;
        for (int pass = 0; pass < 2; pass++)
        {
            for (int v = 0; v < E.ndir; v++)
            {
                int i = g_dir_ord[v];
                bool extra = E.dir[i].dir && folder_kind(E.dir[i].name) != FK_GAME;
                if (extra == (pass == 1)) { tmp[k++] = i; }
            }
        }
        memcpy(g_dir_ord, tmp, sizeof(int) * (size_t)E.ndir);
        g_grid_both = on[0] && on[1];
        games_grid(c, x, y, w, cr.y + cr.h - S(24), s, true, g_dir_ord, E.ndir);
        return;
    }
    scroll_begin(c, &sc_dir, view);
    float rh = S(104), gap = S(10);
    for (int i = 0; i < E.ndir; i++)
    {
        float ry = y + i * (rh + gap) - sc_dir.off;
        if (ry + rh < view.y - rh - gap || ry > view.y + view.h + rh + gap) { continue; }
        DirEntry *d = &E.dir[i];
        Rect r = rect(x, ry, w, rh);
        uint32_t id = hash_id("ent", i);
        row_bg(c, r, id);
        if (hit(id, r, !E.prog.busy))
        {
            U.modal = M_ENTRY;
            snprintf(U.m_name, sizeof U.m_name, "%s", d->name);
            snprintf(U.m_path, sizeof U.m_path, "%s/%s/%s", storage_base(&E.cfg, d->storage), U.folder, d->name);
            U.m_storage = d->storage; U.m_size = d->bytes; U.m_dir = d->dir; U.m_files = d->files; U.m_sized = true;
        }
        icon(c, d->dir ? IC_FOLDER : IC_FILE, r.x + S(50), r.y + rh / 2, S(48), T->mut);
        const char *stn = d->storage == ST_SD ? "SD card" : "Internal";
        float cw = chip_w(stn);
        chip(c, r.x + r.w - S(24), r.y + rh / 2, stn, d->storage == ST_SD ? T->acc : T->acc2, true);
        float tx = r.x + S(96), maxw = r.w - S(96) - cw - S(48);
        char game[300];
        if (s >= 0 && !d->dir) { game_name(game, sizeof game, d->name); } else { snprintf(game, sizeof game, "%s", d->name); }
        text_fit(c, T_BODY, tx, r.y + S(16), maxw, game, T->fg, true);
        char meta[400], a[32];
        fmt_size(a, sizeof a, (double)d->bytes);
        if (d->dir) { snprintf(meta, sizeof meta, "Folder  ·  %d file%s  ·  %s", d->files, d->files == 1 ? "" : "s", a); }
        else if (s >= 0) { snprintf(meta, sizeof meta, "%s  ·  %s", a, d->name); }
        else { snprintf(meta, sizeof meta, "%s", a); }
        text_fit(c, T_SMALL, tx, r.y + S(16) + gfx_line_h(T_BODY) + S(4), maxw, meta, T->mut, false);
    }
    scroll_end(c, &sc_dir, E.ndir * (rh + gap));
}

/* ------------------------------------------------------------------ folder browser (part of the Library)
   The overview shows both storages (size, used, free) and quick ways into the ROM and Download folders.
   Opening one browses its folders: every file and folder with its size (folders are measured one by one
   after the list appears), console folders by their system name, games by their name. Anything the app
   may delete (see deletable_path) has a Delete button, which always asks first. */
static void br_open(const char *path, bool fresh)
{
    /* a console's folder in a ROM folder opens that system's page instead (both storages, Move) */
    const char *nm = strrchr(path, '/');
    if (nm && sys_by_folder(nm + 1) >= 0 && strlen(nm + 1) < sizeof U.folder)
    {
        char parent[MAXP];
        snprintf(parent, sizeof parent, "%.*s", (int)(nm - path), path);
        if ((E.cfg.int_roms[0] && !strcmp(parent, E.cfg.int_roms)) || (E.cfg.sd_roms[0] && !strcmp(parent, E.cfg.sd_roms)))
        {
            if (U.br_open) { snprintf(U.br_ret, sizeof U.br_ret, "%s", U.br_path); snprintf(U.br_ret_base, sizeof U.br_ret_base, "%s", U.br_base); }
            else { U.br_ret[0] = 0; }
            U.br_open = false;
            snprintf(U.folder, sizeof U.folder, "%s", nm + 1);
            U.in_folder = true; sc_dir.off = 0; U.br_sort = 0; U.again = true;
            E.dir_valid = false;
            engine_list_folder(U.folder);
            return;
        }
    }
    snprintf(U.br_path, sizeof U.br_path, "%s", path);
    U.br_open = true; sc_br.off = 0; U.again = true;
    engine_browse(path, fresh);
}

/* opens the browser from the Library (a storage card, or a folder on a system's page): Back at this
   folder goes back to where it was opened from */
static void br_start(const char *path, bool fresh)
{
    snprintf(U.br_base, sizeof U.br_base, "%s", path);
    U.br_sort = 0;
    br_open(path, fresh);
}

static bool br_here(void) { return E.br_valid && !strcmp(E.br_path, U.br_path); }

/* the folder that holds U.br_path; false at the top of a storage */
static bool br_up(void)
{
    for (int st = 0; st < 2; st++)
    {
        const char *root = storage_root(st);
        if (root[0] && !strcmp(U.br_path, root)) { return false; }
    }
    char *sl = strrchr(U.br_path, '/');
    if (!sl || sl == U.br_path) { return false; }
    *sl = 0;
    return true;
}

static void storage_card(Canvas *c, Rect r, int st)
{
    const char *root = storage_root(st);
    bool ok = (st == ST_SD ? E.sd_ok : E.int_ok) && root[0] && E.total_b[st] > 0;
    uint32_t id = hash_id("stc", st);
    row_bg(c, r, id);
    if (hit(id, r, ok)) { br_start(root, true); }
    float pad = S(32);
    gfx_circle(c, r.x + pad + S(36), r.y + pad + S(36), S(36), argb_a(T->acc, 36));
    icon(c, st == ST_SD ? IC_SD : IC_CHIP, r.x + pad + S(36), r.y + pad + S(36), S(44), T->acc);
    float tx = r.x + pad + S(96), tw = r.w - pad * 2 - S(96) - S(40);
    text_fit(c, T_STRONG, tx, r.y + pad, tw, st == ST_SD ? "SD card" : "Internal storage", T->fg, false);
    if (!ok)
    {
        text_fit(c, T_SMALL, tx, r.y + pad + gfx_line_h(T_STRONG) + S(6), tw, st == ST_SD ? "No SD card found" : "Not available", T->mut, false);
        return;
    }
    icon(c, IC_CHEV_R, r.x + r.w - S(40), r.y + pad + S(36), S(40), T->mut);
    char a[32], b[32], f[32], line[160];
    long long used = E.total_b[st] - E.free_b[st];
    fmt_size(f, sizeof f, (double)E.free_b[st]);
    /* whole gigabytes, so it fits the bottom screen: "418 GB of 477 GB used" */
    double gb = 1024.0 * 1024.0 * 1024.0;
    if (E.total_b[st] >= 10 * gb) { snprintf(a, sizeof a, "%.0f GB", used / gb); snprintf(b, sizeof b, "%.0f GB", E.total_b[st] / gb); }
    else { fmt_size(a, sizeof a, (double)used); fmt_size(b, sizeof b, (double)E.total_b[st]); }
    snprintf(line, sizeof line, "%s of %s used", a, b);
    text_fit(c, T_SMALL, tx, r.y + pad + gfx_line_h(T_STRONG) + S(6), tw, line, T->mut, false);
    double frac = (double)used / (double)E.total_b[st];
    float by = r.y + r.h - pad - S(14) - gfx_line_h(T_SMALL) - S(14);
    bar(c, rect(r.x + pad, by, r.w - pad * 2, S(14)), frac, frac > 0.92 ? T->warn : T->acc);
    snprintf(line, sizeof line, "%s free", f);
    float lw = gfx_text_w(T_SMALL, line);
    text(c, T_SMALL, r.x + r.w - pad - lw, by + S(26), line, frac > 0.92 ? T->warn : T->fg);
    text_fit(c, T_SMALL, r.x + pad, by + S(26), r.w - pad * 2 - lw - S(24), "Tap to look inside", T->mut, false);
}

/* display order of the folder: by name (as the engine sorts it) or biggest first */
static int *g_br_ord; static int g_br_cap;
static int cmp_br_size(const void *a, const void *b)
{
    const BrEntry *x = &E.br[*(const int *)a], *y = &E.br[*(const int *)b];
    if (x->bytes != y->bytes) { return x->bytes > y->bytes ? -1 : 1; }
    return strcasecmp(x->name, y->name);
}

/* a picture (canvas pixels) drawn into dst, scaled, inside the clip */
static void blit(Canvas *c, const ArtImg *im, Rect dst)
{
    int x0 = (int)dst.x, y0 = (int)dst.y, x1 = (int)(dst.x + dst.w), y1 = (int)(dst.y + dst.h);
    int cx0 = c->cx0 > 0 ? c->cx0 : 0, cy0 = c->cy0 > 0 ? c->cy0 : 0, cx1 = c->cx1 < c->w ? c->cx1 : c->w, cy1 = c->cy1 < c->h ? c->cy1 : c->h;
    if (x1 <= x0 || y1 <= y0) { return; }
    float sx = (float)im->w / (float)(x1 - x0), sy = (float)im->h / (float)(y1 - y0);
    for (int y = y0 > cy0 ? y0 : cy0; y < y1 && y < cy1; y++)
    {
        int iy = (int)((y - y0 + 0.5f) * sy);
        if (iy >= im->h) { iy = im->h - 1; }
        const uint32_t *row = im->px + (size_t)iy * im->w;
        uint32_t *out = c->px + (size_t)y * c->stride;
        for (int x = x0 > cx0 ? x0 : cx0; x < x1 && x < cx1; x++)
        {
            int ix = (int)((x - x0 + 0.5f) * sx);
            if (ix >= im->w) { ix = im->w - 1; }
            out[x] = row[ix] | 0xff000000u;
        }
    }
}

/* "Show box art" card above the games: offers the download, or shows it running or why it failed.
   Returns its height (0 when there's nothing to say). */
static float art_banner(Canvas *c, float x, float y, float w)
{
    bool show = (!E.cfg.art && g_art.state != ART_READY) || g_art.state == ART_GETTING || g_art.state == ART_FAILED;
    if (!show) { return 0; }
    float h = S(132);
    Rect r = rect(x, y, w, h);
    card(c, r, D(g_rm.radius_card), false);
    gfx_circle(c, r.x + S(58), r.y + h / 2, S(32), argb_a(T->acc, 40));
    icon(c, IC_FILE, r.x + S(58), r.y + h / 2, S(40), T->acc);
    float tx = r.x + S(110), bw = 0;
    const char *l1 = "Show box art for your games", *l2 = "From the LaunchBox Games Database: its game list is downloaded once (about 100 MB), then each cover as you scroll";
    if (g_art.state == ART_GETTING)
    {
        char line[200], a[32], b[32];
        l1 = g_art.msg;
        if (g_art.total > 0) { fmt_size(a, sizeof a, (double)g_art.done); fmt_size(b, sizeof b, (double)g_art.total); snprintf(line, sizeof line, "%s of %s", a, b); }
        else if (g_art.done > 0) { fmt_size(a, sizeof a, (double)g_art.done); snprintf(line, sizeof line, "%s so far", a); }
        else { snprintf(line, sizeof line, "Connecting…"); }
        text_fit(c, T_BODY, tx, r.y + S(22), r.w - S(140), l1, T->fg, false);
        text_fit(c, T_SMALL, tx, r.y + S(22) + gfx_line_h(T_BODY) + S(4), r.w - S(140), line, T->mut, false);
        double f = g_art.total > 0 ? (double)g_art.done / (double)g_art.total : 0;
        bar(c, rect(tx, r.y + h - S(30), r.w - S(140), S(10)), f, T->acc);
        return h + S(16);
    }
    const char *bl = g_art.state == ART_FAILED ? "Try again" : "Get box art";
    if (g_art.state == ART_FAILED) { l1 = "Box art couldn't be set up"; l2 = g_art.msg; }
    float bh = S(76);
    bw = button_w(bl, bh, false);
    float wh = text_wrap(c, T_SMALL, 0, 0, r.w - S(110) - bw - S(48), l2, 0, false);
    if (S(22) + gfx_line_h(T_BODY) + S(4) + wh + S(22) > h)
    {
        /* a long message: the card grows to fit it */
        h = S(22) + gfx_line_h(T_BODY) + S(4) + wh + S(22);
        r.h = h;
        card(c, r, D(g_rm.radius_card), false);
        gfx_circle(c, r.x + S(58), r.y + h / 2, S(32), argb_a(T->acc, 40));
        icon(c, IC_FILE, r.x + S(58), r.y + h / 2, S(40), T->acc);
    }
    if (button(c, "artget", 0, rect(r.x + r.w - bw - S(24), r.y + (h - bh) / 2, bw, bh), bl, B_PRIMARY, true, -1)) { E.cfg.art = true; engine_save(); art_get_list(); }
    float tw = r.w - S(110) - bw - S(48);
    text_fit(c, T_BODY, tx, r.y + S(22), tw, l1, T->fg, false);
    text_wrap(c, T_SMALL, tx, r.y + S(22) + gfx_line_h(T_BODY) + S(4), tw, l2, T->mut, true);
    return h + S(16);
}

/* a console folder: every game as a tile, its box art above its name, size and a Delete button */
/* one tile of a games grid: an entry of the folder browser (one folder) or of a system's page (its
   folders on both storages) */
typedef struct { const char *name; bool dir, sized; long long bytes; int files, storage; char full[MAXP]; } GridItem;
static void grid_item(bool lib, int i, GridItem *g)
{
    if (lib)
    {
        DirEntry *d = &E.dir[i];
        g->name = d->name; g->dir = d->dir; g->sized = true; g->bytes = d->bytes; g->files = d->files; g->storage = d->storage;
        snprintf(g->full, sizeof g->full, "%s/%s/%s", storage_base(&E.cfg, d->storage), U.folder, d->name);
    }
    else
    {
        BrEntry *d = &E.br[i];
        g->name = d->name; g->dir = d->dir; g->sized = d->sized; g->bytes = d->bytes; g->files = d->files; g->storage = -1;
        snprintf(g->full, sizeof g->full, "%s/%s", U.br_path, d->name);
    }
}

/* fills the delete confirmation for a tile */
static void confirm_delete(const GridItem *g, bool lib)
{
    U.modal = M_BR_CONFIRM;
    snprintf(U.m_path, sizeof U.m_path, "%s", g->full);
    snprintf(U.m_name, sizeof U.m_name, "%s", g->name);
    U.m_dir = g->dir; U.m_size = g->bytes; U.m_files = g->files; U.m_sized = g->sized; U.m_games = true;
    U.m_lib = lib;
    if (lib) { U.m_storage = g->storage; }
}

/* games as tiles: the box art (or the console's tag) above the name, the size and a Delete button.
   lib: a system's page (E.dir, both storages; a tap offers Move and Delete), else the browser (E.br). */
static void games_grid(Canvas *c, float x, float y, float w, float bottom, int sys, bool lib, const int *ord, int n)
{
    Scroll *sc = lib ? &sc_dir : &sc_br;
    y += art_banner(c, x, y, w);
    Rect view = rect(x - S(8), y, w + S(16), bottom - y);
    int cols = (int)((w + S(16)) / S(300));
    if (cols < 2) { cols = 2; }
    float gap = S(16), tw = (w - gap * (cols - 1)) / cols;
    float pad = S(14), coverh = tw - pad * 2;
    float th = pad + coverh + S(12) + gfx_line_h(T_BODY) + S(4) + S(64) + pad;
    int rows = (n + cols - 1) / cols;
    const char *tag = "?"; int maker = 4;
    sys_look(sys, &tag, &maker);
    scroll_begin(c, sc, view);
    for (int v = 0; v < n; v++)
    {
        float ty = y + (v / cols) * (th + gap) - sc->off;
        if (ty + th < view.y - th || ty > view.y + view.h + th) { continue; }
        int i = ord[v];
        GridItem g;
        grid_item(lib, i, &g);
        Rect r = rect(x + (v % cols) * (tw + gap), ty, tw, th);
        char why[160], game[300];
        if (g.dir) { snprintf(game, sizeof game, "%s", g.name); } else { game_name(game, sizeof game, g.name); }
        int kind = g.dir ? folder_kind(g.name) : FK_GAME;
        uint32_t id = hash_id(lib ? "ltile" : "gtile", i);
        row_bg(c, r, id);
        bool can = deletable_path(g.full, why, sizeof why);
        float db = S(64);
        Rect dbr = rect(r.x + r.w - pad - db, r.y + r.h - pad - db, db, db);
        if (can && button(c, lib ? "ldel" : "gdel", i, dbr, "", B_NORMAL, !E.prog.busy, IC_TRASH)) { confirm_delete(&g, lib); }
        if (hit(id, rect(r.x, r.y, r.w, r.h - db - pad), true) || (!can && hit(hash_id(lib ? "ltile2" : "gtile2", i), rect(r.x, r.y + r.h - db - pad, r.w, db + pad), true)))
        {
            if (g.dir && (kind != FK_GAME || !lib)) { if (lib) { br_start(g.full, false); } else { br_open(g.full, false); } }
            else if (lib)
            {
                U.modal = M_ENTRY;
                snprintf(U.m_name, sizeof U.m_name, "%s", g.name);
                snprintf(U.m_path, sizeof U.m_path, "%s", g.full);
                U.m_storage = g.storage; U.m_size = g.bytes; U.m_dir = g.dir; U.m_files = g.files; U.m_sized = true;
            }
            else
            {
                U.modal = M_BR_ENTRY;
                snprintf(U.m_path, sizeof U.m_path, "%s", g.full);
                snprintf(U.m_name, sizeof U.m_name, "%s", g.name);
                U.m_dir = false; U.m_size = g.bytes; U.m_files = 1; U.m_sized = true; U.m_games = true; U.m_lib = false;
            }
        }
        /* the cover, fitted into the square above the name; a placeholder with the console's tag until then */
        Rect cv = rect(r.x + pad, r.y + pad, coverh, coverh);
        const ArtImg *im = kind == FK_GAME ? art_cover(sys, g.name) : NULL;
        if (kind != FK_GAME)
        {
            /* Updates, DLC, mods or a title-ID folder: a folder, not a game, so no box art */
            gfx_rrect(c, cv, S(18), argb_a(T->acc, 22), argb_a(T->acc, 10));
            icon(c, IC_FOLDER, cv.x + cv.w / 2, cv.y + cv.h * 0.42f, S(96), T->acc);
            text_center(c, T_TINY, rect(cv.x, cv.y + cv.h * 0.62f, cv.w, cv.h * 0.2f), kind == FK_TITLE_ID ? "Game data folder" : "Folder", T->mut);
        }
        else if (im && im->w > 0 && im->h > 0)
        {
            float k = cv.w / im->w < cv.h / im->h ? cv.w / im->w : cv.h / im->h;
            float iw = im->w * k, ih = im->h * k;
            Rect dst = rect(cv.x + (cv.w - iw) / 2, cv.y + (cv.h - ih) / 2, iw, ih);
            gfx_shadow(c, dst, S(6), S(14), S(4), 0x40000000);
            blit(c, im, dst);
        }
        else
        {
            uint32_t mc = maker_col(maker);
            gfx_rrect(c, cv, S(18), argb_a(mc, 34), argb_a(mc, 14));
            text_center(c, T_SECTION, rect(cv.x, cv.y, cv.w, cv.h * 0.8f), tag, argb_a(mc, 200));
            const char *st = !E.cfg.art || g_art.state != ART_READY ? "" : art_missing(sys, g.name) ? "" : "Getting box art…";
            if (st[0]) { text_center(c, T_TINY, rect(cv.x, cv.y + cv.h * 0.62f, cv.w, cv.h * 0.2f), st, T->mut); }
        }
        float ny = cv.y + cv.h + S(12);
        text_fit(c, T_BODY, r.x + pad, ny, r.w - pad * 2, game, T->fg, false);
        /* size, and on a system's page which storage it's on (a system can be on both) */
        char a[32], meta[120];
        fmt_size(a, sizeof a, (double)g.bytes);
        const char *stn = !lib || !g_grid_both ? "" : g.storage == ST_SD ? "  ·  SD card" : "  ·  Internal";
        if (g.dir && lib) { snprintf(meta, sizeof meta, "%s%s", a, stn); }
        else if (g.dir) { snprintf(meta, sizeof meta, "%s  ·  %d file%s%s", g.sized ? a : "…", g.files, g.files == 1 ? "" : "s", stn); }
        else { snprintf(meta, sizeof meta, "%s%s", a, stn); }
        text_fit(c, T_SMALL, r.x + pad, dbr.y + (db - gfx_line_h(T_SMALL)) / 2, r.w - pad * 2 - (can ? db + S(8) : 0), meta, T->mut, false);
    }
    scroll_end(c, sc, rows * (th + gap));
}

static void page_storage(Canvas *c, Rect cr)
{
    float x = cr.x + S(40), w = cr.w - S(80);
    float bw = button_w("Back", S(76), true);
    if (button(c, "brback", 0, rect(x, cr.y + S(34), bw, S(76)), "Back", B_NORMAL, true, IC_CHEV_L) || (U.back && U.modal == M_NONE))
    {
        U.back = false; U.again = true;
        if (strcmp(U.br_path, U.br_base) && br_up()) { br_open(U.br_path, false); }
        else
        {
            U.br_open = false;
            if (U.in_folder) { E.dir_valid = false; engine_list_folder(U.folder); }   /* sizes may have changed */
            else if (!E.lib_valid) { engine_scan_library(); }
        }
        return;
    }
    const char *sortl = U.br_sort ? "Sort: Biggest first" : "Sort: A to Z";
    float sw = button_w(sortl, S(76), false);
    if (button(c, "brsort", 0, rect(cr.x + cr.w - S(40) - sw, cr.y + S(34), sw, S(76)), sortl, B_NORMAL, true, -1)) { U.br_sort = !U.br_sort; sc_br.off = 0; }
    /* title: the folder's name (or the storage's), its system's name for a console folder */
    const char *nm = strrchr(U.br_path, '/');
    nm = nm ? nm + 1 : U.br_path;
    char title[300];
    int sys = sys_by_folder(nm);
    bool top = !strcmp(U.br_path, storage_root(ST_INT)) || (E.sd_root[0] && !strcmp(U.br_path, E.sd_root));
    if (top) { snprintf(title, sizeof title, "%s", !strcmp(U.br_path, storage_root(ST_INT)) ? "Internal storage" : "SD card"); }
    else if (br_here() && E.br_games && sys >= 0) { snprintf(title, sizeof title, "%s", sys_title(sys)); }
    else { snprintf(title, sizeof title, "%s", nm); }
    char where[MAXP], sub[MAXP + 120];
    pretty_path(where, sizeof where, U.br_path);
    long long tb = 0;
    int ng = 0;
    if (br_here()) { for (int i = 0; i < E.nbr; i++) { tb += E.br[i].bytes; if (!E.br[i].dir || folder_kind(E.br[i].name) == FK_GAME) { ng++; } } }
    char sz[32];
    fmt_size(sz, sizeof sz, (double)tb);
    if (!br_here()) { snprintf(sub, sizeof sub, "%s  ·  reading…", where); }
    else if (E.br_games) { snprintf(sub, sizeof sub, "%s  ·  %d game%s  ·  %s%s", where, ng, ng == 1 ? "" : "s", E.br_sizing ? "at least " : "", sz); }
    else { snprintf(sub, sizeof sub, "%s  ·  %d item%s  ·  %s%s", where, E.nbr, E.nbr == 1 ? "" : "s", E.br_sizing ? "at least " : "", sz); }
    Rect hc = rect(cr.x + bw + S(20), cr.y, cr.w - bw - sw - S(40), cr.h);
    float y = page_header(c, hc, title, sub, 0);
    y += progress_card(c, x, y, w, PA_STORE);
    Rect view = rect(x - S(8), y, w + S(16), cr.y + cr.h - S(24) - y);
    if (!br_here()) { return; }
    if (E.nbr == 0) { text(c, T_BODY, x, y + S(20), "This folder is empty.", T->mut); return; }
    if (g_br_cap < E.nbr) { int *n = realloc(g_br_ord, sizeof(int) * (size_t)E.nbr); if (!n) { return; } g_br_ord = n; g_br_cap = E.nbr; }
    for (int i = 0; i < E.nbr; i++) { g_br_ord[i] = i; }
    if (U.br_sort) { qsort(g_br_ord, (size_t)E.nbr, sizeof(int), cmp_br_size); }
    if (E.br_games && sys >= 0) { games_grid(c, x, y, w, cr.y + cr.h - S(24), sys, false, g_br_ord, E.nbr); return; }
    long long biggest = 1;
    for (int i = 0; i < E.nbr; i++) { if (E.br[i].bytes > biggest) { biggest = E.br[i].bytes; } }
    scroll_begin(c, &sc_br, view);
    float rh = S(120), gap = S(10);
    for (int v = 0; v < E.nbr; v++)
    {
        float ry = y + v * (rh + gap) - sc_br.off;
        if (ry + rh < view.y - rh - gap || ry > view.y + view.h + rh + gap) { continue; }
        int i = g_br_ord[v];
        BrEntry *d = &E.br[i];
        char full[MAXP], why[160];
        snprintf(full, sizeof full, "%s/%s", U.br_path, d->name);
        bool can_del = !E.prog.busy && deletable_path(full, why, sizeof why);
        Rect r = rect(x, ry, w, rh);
        uint32_t id = hash_id("bre", i);
        float dbw = S(84);
        row_bg(c, r, id);
        /* Delete button on the right of anything that may be deleted */
        if (deletable_path(full, why, sizeof why))
        {
            Rect db = rect(r.x + r.w - dbw - S(16), r.y + (rh - S(76)) / 2, dbw, S(76));
            if (button(c, "brdel", i, db, "", B_NORMAL, can_del, IC_TRASH))
            {
                U.modal = M_BR_CONFIRM;
                snprintf(U.m_path, sizeof U.m_path, "%s", full);
                snprintf(U.m_name, sizeof U.m_name, "%s", d->name);
                U.m_dir = d->dir; U.m_size = d->bytes; U.m_files = d->files; U.m_sized = d->sized; U.m_games = E.br_games; U.m_lib = false;
            }
        }
        else { dbw = 0; }
        if (hit(id, rect(r.x, r.y, r.w - dbw - S(24), r.h), true))
        {
            if (d->dir) { br_open(full, false); }
            else
            {
                U.modal = M_BR_ENTRY;
                snprintf(U.m_path, sizeof U.m_path, "%s", full);
                snprintf(U.m_name, sizeof U.m_name, "%s", d->name);
                U.m_dir = false; U.m_size = d->bytes; U.m_files = 1; U.m_sized = true; U.m_games = E.br_games; U.m_lib = false;
            }
        }
        /* left: icon (the console's tag on a system folder); then the name, details and a size bar */
        if (d->sys >= 0)
        {
            const char *tag; int maker;
            sys_look(d->sys, &tag, &maker);
            Rect tr = rect(r.x + S(16), r.y + (rh - S(64)) / 2, S(76), S(64));
            gfx_rrect(c, tr, S(14), argb_a(maker_col(maker), 46), argb_a(maker_col(maker), 46));
            text_center(c, T_TINY, tr, tag, maker_col(maker));
        }
        else { icon(c, d->dir ? IC_FOLDER : IC_FILE, r.x + S(52), r.y + rh / 2, S(48), d->dir ? T->acc : T->mut); }
        char a[32], meta[400];
        fmt_size(a, sizeof a, (double)d->bytes);
        const char *size_txt = d->sized ? a : "…";
        float sizew = gfx_text_w(T_STRONG, "000.00 GB");
        float tx = r.x + S(104), maxw = r.w - S(104) - dbw - S(40) - sizew - S(24);
        char shown[300];
        if (d->sys >= 0) { snprintf(shown, sizeof shown, "%s", sys_title(d->sys)); }
        else if (!d->dir && E.br_games) { game_name(shown, sizeof shown, d->name); }
        else { snprintf(shown, sizeof shown, "%s", d->name); }
        text_fit(c, T_BODY, tx, r.y + S(18), maxw, shown, T->fg, true);
        if (d->dir && !d->sized) { snprintf(meta, sizeof meta, "%s  ·  measuring…", d->sys >= 0 ? d->name : "Folder"); }
        else if (d->sys >= 0) { snprintf(meta, sizeof meta, "%s  ·  %d file%s", d->name, d->files, d->files == 1 ? "" : "s"); }
        else if (d->dir) { snprintf(meta, sizeof meta, "Folder  ·  %d file%s", d->files, d->files == 1 ? "" : "s"); }
        else
        {
            const char *dot = strrchr(d->name, '.');
            char ext[16] = "File";
            if (dot && dot[1] && strlen(dot + 1) < 8) { int k = 0; for (const char *p = dot + 1; *p && k < 14; p++) { ext[k++] = (char)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p); } ext[k] = 0; }
            if (E.br_games) { snprintf(meta, sizeof meta, "%s  ·  %s", ext, d->name); } else { snprintf(meta, sizeof meta, "%s file", ext); }
        }
        text_fit(c, T_SMALL, tx, r.y + S(18) + gfx_line_h(T_BODY) + S(4), maxw, meta, T->mut, true);
        /* size on the right, with a bar showing its share next to the biggest item here */
        float sx = r.x + r.w - dbw - S(40) - sizew;
        float stw = gfx_text_w(T_STRONG, size_txt);
        text(c, T_STRONG, sx + sizew - stw, r.y + S(22), size_txt, d->sized ? T->fg : T->mut);
        if (d->sized && d->bytes > 0)
        {
            double f = (double)d->bytes / (double)biggest;
            bar(c, rect(sx, r.y + rh - S(36), sizew, S(8)), f < 0.03 ? 0.03 : f, T->acc);
        }
    }
    scroll_end(c, &sc_br, E.nbr * (rh + gap));
}

/* ------------------------------------------------------------------ Activity page */
static void when_text(char *out, size_t n, long when)
{
    time_t t = (time_t)when, now = time(NULL);
    struct tm a, b;
    localtime_r(&t, &a); localtime_r(&now, &b);
    static const char *mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) { snprintf(out, n, "today at %02d:%02d", a.tm_hour, a.tm_min); }
    else { snprintf(out, n, "%d %s at %02d:%02d", a.tm_mday, mon[a.tm_mon % 12], a.tm_hour, a.tm_min); }
}

/* "Last sort ... Undo" card; returns its height (0 when there's nothing to undo) */
static float undo_card(Canvas *c, float x, float y, float w)
{
    if (!E.undo.avail) { return 0; }
    float h = S(124);
    Rect r = rect(x, y, w, h);
    card(c, r, D(g_rm.radius_card), false);
    float bh = S(72), bw = button_w("Undo…", bh, true);
    bool can = E.undo.nok > 0 && !E.prog.busy;
    if (button(c, "undo", 0, rect(r.x + r.w - bw - S(24), r.y + (h - bh) / 2, bw, bh), "Undo…", B_NORMAL, can, IC_UNDO)) { U.modal = M_UNDO; sc_undo.off = 0; U.again = true; }
    gfx_circle(c, r.x + S(58), r.y + h / 2, S(32), argb_a(T->acc, 40));
    icon(c, IC_UNDO, r.x + S(58), r.y + h / 2, S(40), T->acc);
    char wt[48], l1[160], l2[200];
    when_text(wt, sizeof wt, E.undo.when);
    snprintf(l1, sizeof l1, "Last sort: %s, %s", E.undo.label, wt);
    if (E.undo.nok == E.undo.nitems) { snprintf(l2, sizeof l2, "%d download%s (%d file%s) can go back to Downloads", E.undo.nitems, E.undo.nitems == 1 ? "" : "s", E.undo.nfiles, E.undo.nfiles == 1 ? "" : "s"); }
    else if (E.undo.nok) { snprintf(l2, sizeof l2, "%d of %d downloads can go back to Downloads", E.undo.nok, E.undo.nitems); }
    else { snprintf(l2, sizeof l2, "Can't be undone any more: the files have changed since"); }
    float tx = r.x + S(110), tw = r.w - S(110) - bw - S(48);
    text_fit(c, T_BODY, tx, r.y + S(22), tw, l1, T->fg, false);
    text_fit(c, T_SMALL, tx, r.y + S(22) + gfx_line_h(T_BODY) + S(6), tw, l2, E.undo.nok ? T->mut : T->warn, false);
    return h + S(20);
}

/* "Deleted files ... View" card; returns its height (0 when nothing was deleted) */
static float deleted_card(Canvas *c, float x, float y, float w)
{
    if (E.ndels <= 0) { return 0; }
    float h = S(124);
    Rect r = rect(x, y, w, h);
    card(c, r, D(g_rm.radius_card), false);
    float bh = S(72), bw = button_w("View all", bh, false);
    if (button(c, "dels", 0, rect(r.x + r.w - bw - S(24), r.y + (h - bh) / 2, bw, bh), "View all", B_NORMAL, true, -1)) { U.modal = M_DELETED; sc_del.off = 0; U.again = true; }
    gfx_circle(c, r.x + S(58), r.y + h / 2, S(32), argb_a(T->bad, 36));
    icon(c, IC_TRASH, r.x + S(58), r.y + h / 2, S(40), T->bad);
    long long tot = 0;
    for (int i = 0; i < E.ndels; i++) { tot += E.dels[i].bytes; }
    DelRec *last = &E.dels[E.ndels - 1];
    const char *nm = strrchr(last->path, '/');
    char a[32], b[32], wt[48], l1[160], l2[400];
    fmt_size(a, sizeof a, (double)tot); fmt_size(b, sizeof b, (double)last->bytes);
    when_text(wt, sizeof wt, last->when);
    snprintf(l1, sizeof l1, "Deleted: %d item%s, %s freed", E.ndels, E.ndels == 1 ? "" : "s", a);
    snprintf(l2, sizeof l2, "Last: %s (%s), %s", nm ? nm + 1 : last->path, b, wt);
    float tx = r.x + S(110), tw = r.w - S(110) - bw - S(48);
    text_fit(c, T_BODY, tx, r.y + S(22), tw, l1, T->fg, false);
    text_fit(c, T_SMALL, tx, r.y + S(22) + gfx_line_h(T_BODY) + S(6), tw, l2, T->mut, true);
    return h + S(20);
}

static void page_activity(Canvas *c, Rect cr)
{
    float right = cr.x + cr.w - S(40);
    float bw = button_w("Clear", S(76), false);
    if (button(c, "clear", 0, rect(right - bw, cr.y + S(34), bw, S(76)), "Clear", B_NORMAL, E.log_count > 0, -1)) { E.log_count = 0; E.log_head = 0; }
    char sub[80];
    snprintf(sub, sizeof sub, "%d files sorted this session", E.sorted_count);
    float y = page_header(c, cr, "Activity", sub, bw + S(20));
    float x = cr.x + S(40), w = cr.w - S(80);
    y += progress_card(c, x, y, w, -1);
    y += undo_card(c, x, y, w);
    y += deleted_card(c, x, y, w);
    Rect view = rect(x, y, w, cr.y + cr.h - S(24) - y);
    card(c, view, S(24), false);
    Rect inner = inset(view, S(20));
    if (E.log_count != U.log_seen)
    {
        float maxo = sc_log.content - sc_log.view_h;
        if (sc_log.off >= maxo - S(8)) { sc_log.follow_end = true; }
        U.log_seen = E.log_count;
    }
    scroll_begin(c, &sc_log, inner);
    float lh = gfx_line_h(T_SMALL) * 1.35f, yy = inner.y - sc_log.off;
    for (int i = 0; i < E.log_count; i++)
    {
        if (yy + lh >= inner.y && yy <= inner.y + inner.h)
        {
            const char *l = log_line(i);
            char ts[12];
            memcpy(ts, l, 8); ts[8] = 0;
            text(c, T_SMALL, inner.x + S(8), yy, ts, T->mut);
            text_fit(c, T_SMALL, inner.x + S(150), yy, inner.w - S(170), l + 10, T->fg, false);
        }
        yy += lh;
    }
    float content = E.log_count * lh;
    if (sc_log.follow_end && !U.dragging) { sc_log.off = content - inner.h; }
    sc_log.follow_end = false;
    scroll_end(c, &sc_log, content);
}

/* ------------------------------------------------------------------ Settings page */
static void open_picker(int target)
{
    U.modal = M_FOLDER;
    U.picker_target = target;
    const char *cur = target == 0 ? E.cfg.downloads : target == 1 ? E.cfg.int_roms : E.cfg.sd_roms;
    snprintf(U.picker_path, sizeof U.picker_path, "%s", cur[0] ? cur : "/storage/emulated/0");
    while (strlen(U.picker_path) > 1 && !is_dir(U.picker_path))
    {
        char *s = strrchr(U.picker_path, '/');
        if (!s || s == U.picker_path) { snprintf(U.picker_path, sizeof U.picker_path, "/storage/emulated/0"); break; }
        *s = 0;
    }
    U.picker_loaded[0] = 0;
    sc_pick.off = 0;
}

static float folder_row(Canvas *c, int idx, float x, float y, float w, const char *label, const char *value, bool ok)
{
    float rh = S(118);
    Rect r = rect(x, y, w, rh);
    uint32_t id = hash_id("frow", idx);
    row_bg(c, r, id);
    float bw = button_w("Change", S(64), false);
    bool click = hit(id, r, true);
    text(c, T_BODY, r.x + S(24), r.y + S(18), label, T->fg);
    text_fit(c, T_SMALL, r.x + S(24), r.y + S(18) + gfx_line_h(T_BODY) + S(6), r.w - bw - S(80), value[0] ? value : "Not set", ok ? T->mut : T->warn, true);
    Rect br = rect(r.x + r.w - bw - S(20), r.y + (rh - S(64)) / 2, bw, S(64));
    gfx_rrect(c, br, br.h / 2, T->glass2, T->glass);
    gfx_rrect_stroke(c, br, br.h / 2, S(1.3f), T->line);
    text_center(c, T_SMALL, br, "Change", T->fg);
    if (click) { open_picker(idx); }
    return rh + S(14);
}

/* the kit's segmented control with a tap target (and gamepad focus) per segment; returns the one picked or -1 */
static int segmented(Canvas *c, const char *id, Rect r, const char *const *labels, int n, int sel)
{
    if (g_glass) { glass_segment(c, &GT, r, labels, n, sel); }
    else { romui_segment(R(c), RR(r), labels, n, sel); }
    float in = g_glass ? D(3) : D(2), cw = (r.w - in * 2) / n;
    int res = -1;
    for (int i = 0; i < n; i++)
    {
        Rect b = rect(r.x + in + cw * i, r.y + in, cw, r.h - in * 2);
        uint32_t hid = hash_id(id, i);
        if (hit(hid, b, true)) { res = i; }
        if (focused(hid)) { focus_ring(c, b, g_glass ? b.h / 2 : D(g_rm.radius_ctrl - 1)); }
    }
    return res;
}

static void page_settings(Canvas *c, Rect cr)
{
    float y0 = page_header(c, cr, "Settings", "Saved on this device", 0);
    float x = cr.x + S(40), w = cr.w - S(80);
    Rect view = rect(x - S(8), y0, w + S(16), cr.y + cr.h - S(24) - y0);
    scroll_begin(c, &sc_set, view);
    float y = y0 - sc_set.off;
    text(c, T_TINY, x + S(4), y, "FOLDERS", T->mut); y += gfx_line_h(T_TINY) + S(12);
    y += folder_row(c, 0, x, y, w, "Downloads folder (watched)", E.cfg.downloads, is_dir(E.cfg.downloads));
    y += folder_row(c, 1, x, y, w, "ROMs folder on internal storage", E.cfg.int_roms, true);
    y += folder_row(c, 2, x, y, w, "ROMs folder on the SD card", E.sd_ok ? E.cfg.sd_roms : (E.cfg.sd_roms[0] ? "SD card not found" : "No SD card found"), E.sd_ok);
    y += S(20);
    text(c, T_TINY, x + S(4), y, "SORTING", T->mut); y += gfx_line_h(T_TINY) + S(12);
    float th = S(118);
    bool v;
    v = E.cfg.auto_sort;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_auto", rect(x, y, w, th), "Auto-sort", "Sort new downloads automatically while ROM Tools is open", &v)) { E.cfg.auto_sort = v; engine_save(); }
    y += th + S(14);
    v = E.cfg.use_sd;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_sd", rect(x, y, w, th), "Use the SD card", "Switch and Switch 2 stay on internal storage; every other system goes to the SD card", &v)) { E.cfg.use_sd = v; engine_save(); engine_refresh(); E.lib_valid = false; }
    y += th + S(14);
    v = E.cfg.extract_zips;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_zip", rect(x, y, w, th), "Unzip .zip ROMs", "Most emulators read zipped ROMs directly. Arcade and Neo Geo zips are never unzipped", &v)) { E.cfg.extract_zips = v; engine_save(); engine_refresh(); }
    y += th + S(14);
    v = E.cfg.preview;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_preview", rect(x, y, w, th), "Preview before sorting", "Sort now first shows where each file goes and the space it needs", &v)) { E.cfg.preview = v; engine_save(); }
    y += th + S(14);
    v = E.cfg.delete_archives;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_delarc", rect(x, y, w, th), "Delete .rar/.7z files after unpacking", "When off, they're kept in Roms/_Processed Archives on internal storage", &v)) { E.cfg.delete_archives = v; engine_save(); }
    y += th + S(14);
    v = E.cfg.move_unknown;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_unknown", rect(x, y, w, th), "Move unrecognized files to _Unsorted", "Off: they stay in Downloads. Photos, videos, music and documents are never moved", &v)) { E.cfg.move_unknown = v; engine_save(); engine_refresh(); }
    y += th + S(14);
    v = E.cfg.sort_apks;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_apk", rect(x, y, w, th), "Sort .apk files into Roms/android", "For Android games you launch from ES-DE. Off: APKs stay in Downloads to install", &v)) { E.cfg.sort_apks = v; engine_save(); engine_refresh(); }
    y += th + S(34);
    text(c, T_TINY, x + S(4), y, "SCREENS", T->mut); y += gfx_line_h(T_TINY) + S(12);
    {
        Rect row = rect(x, y, w, S(196));
        card(c, row, S(22), false);
        text(c, T_BODY, row.x + S(24), row.y + S(20), "Open ROM Tools on", T->fg);
        text_fit(c, T_SMALL, row.x + S(24), row.y + S(20) + gfx_line_h(T_BODY) + S(2), row.w - S(48), "Used when you start the app. Select, or the Screens menu, moves it any time", T->mut, false);
        static const char *const opts[4] = { "Where I open it", "Top screen", "Bottom screen", "Both screens" };
        int k = segmented(c, "startscr", rect(row.x + S(24), row.y + S(108), row.w - S(48), D(g_rm.seg_h) + S(4)), opts, 4, E.cfg.start_screen);
        if (k >= 0) { E.cfg.start_screen = k; engine_save(); }
        y += row.h + S(34);
    }
    text(c, T_TINY, x + S(4), y, "LOOK", T->mut); y += gfx_line_h(T_TINY) + S(12);
    {
        /* Style: the Clean UI Kit or the Glass UI Kit, switched live */
        Rect row = rect(x, y, w, th);
        card(c, row, S(22), false);
        float segw = w * 0.46f;
        if (segw > S(560)) { segw = S(560); }
        float maxw = w - segw - S(84);
        text_fit(c, T_BODY, row.x + S(28), row.y + row.h / 2 - gfx_line_h(T_BODY) + S(2), maxw, "Style", T->fg, false);
        text_fit(c, T_SMALL, row.x + S(28), row.y + row.h / 2 + S(6), maxw, "Flat cards, or frosted glass over colour", T->mut, false);
        static const char *const styles[2] = { "Clean", "Glass" };
        float sh = D(g_rm.seg_h) + S(4);
        int k = segmented(c, "style", rect(row.x + row.w - S(24) - segw, row.y + (row.h - sh) / 2, segw, sh), styles, 2, E.cfg.style == 1);
        if (k >= 0 && k != E.cfg.style) { E.cfg.style = k; engine_save(); engine_log(k ? "Style: Glass" : "Style: Clean"); U.again = true; }
        y += th + S(14);
    }
    {
        /* Appearance: Light / System / Dark (System follows Android's dark mode) */
        Rect row = rect(x, y, w, th);
        card(c, row, S(22), false);
        float segw = w * 0.46f;
        if (segw > S(560)) { segw = S(560); }
        float maxw = w - segw - S(84);
        text_fit(c, T_BODY, row.x + S(28), row.y + row.h / 2 - gfx_line_h(T_BODY) + S(2), maxw, "Appearance", T->fg, false);
        text_fit(c, T_SMALL, row.x + S(28), row.y + row.h / 2 + S(6), maxw, "System follows Android's dark mode", T->mut, false);
        static const char *const looks[3] = { "Light", "System", "Dark" };
        static const int look_val[3] = { 1, 0, 2 };
        int cur = E.cfg.theme == 1 ? 0 : E.cfg.theme == 2 ? 2 : 1;
        float sh = D(g_rm.seg_h) + S(4);
        int k = segmented(c, "look", rect(row.x + row.w - S(24) - segw, row.y + (row.h - sh) / 2, segw, sh), looks, 3, cur);
        if (k >= 0) { E.cfg.theme = look_val[k]; engine_save(); U.again = true; }
        y += th + S(14);
    }
    v = E.cfg.hz120;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "t_hz", rect(x, y, w, th), "Smooth scrolling (120 Hz)", "Off: ROM Tools runs at 60 Hz to save battery. It only redraws when something changes", &v)) { E.cfg.hz120 = v; engine_save(); }
    y += th + S(34);
    text(c, T_TINY, x + S(4), y, "GAME ART", T->mut); y += gfx_line_h(T_TINY) + S(12);
    {
        v = E.cfg.art;
        char cap[260];
        if (g_art.state == ART_READY) { char a[32]; fmt_size(a, sizeof a, (double)g_art.cache_bytes); snprintf(cap, sizeof cap, "Box art for %d games from the LaunchBox Games Database  ·  %s of covers saved", g_art.games, a); }
        else if (g_art.state == ART_GETTING || g_art.state == ART_FAILED) { snprintf(cap, sizeof cap, "%s", g_art.msg); }
        else { snprintf(cap, sizeof cap, "Covers in the Library, from the LaunchBox Games Database (downloads its game list once, about 100 MB)"); }
        card(c, rect(x, y, w, th), S(22), false);
        if (toggle(c, "t_art", rect(x, y, w, th), "Show box art", cap, &v))
        {
            E.cfg.art = v; engine_save();
            if (v && g_art.state != ART_READY && g_art.state != ART_GETTING) { art_get_list(); }
        }
        y += th + S(14);
        if (g_art.state == ART_READY || g_art.state == ART_FAILED)
        {
            float bh = S(76);
            float b1 = button_w("Download the game list again", bh, false), b2 = button_w("Delete saved box art", bh, false);
            if (button(c, "art_again", 0, rect(x, y, b1, bh), "Download the game list again", B_NORMAL, g_art.state != ART_GETTING, -1)) { E.cfg.art = true; engine_save(); art_get_list(); }
            if (button(c, "art_del", 0, rect(x + b1 + S(14), y, b2, bh), "Delete saved box art", B_NORMAL, true, -1)) { E.cfg.art = false; engine_save(); art_forget(); }
            y += bh + S(14);
        }
        y += S(20);
    }
    text(c, T_TINY, x + S(4), y, "ABOUT", T->mut); y += gfx_line_h(T_TINY) + S(12);
    const char *about = "ROM Tools " APP_VERSION " for Android. Uses the same folders and rules as the PC version: files are never overwritten, and a move only removes the original once the copy is confirmed.\n.rar (RAR4 and RAR5) and .7z archives are unpacked here, including multi-part sets; every file's checksum is checked. Password-protected archives can't be unpacked.\nEvery sort is written to a move journal, so the last one can be undone from Activity.";
    float ah = text_wrap(c, T_SMALL, 0, 0, w - S(48), about, 0, false) + S(48);
    card(c, rect(x, y, w, ah), S(22), false);
    text_wrap(c, T_SMALL, x + S(24), y + S(24), w - S(48), about, T->mut, true);
    y += ah + S(20);
    scroll_end(c, &sc_set, y + sc_set.off - y0);
}

/* ------------------------------------------------------------------ modals */
static Rect modal_frame(Canvas *c, float w, float h)
{
    gfx_fill(c, rect(0, 0, (float)U.w, (float)U.h), g_glass ? (g_dark ? 0x73000000 : 0x40000000) : (g_dark ? 0x99000000 : 0x47000000));
    if (w > U.w - S(60)) { w = U.w - S(60); }
    if (h > U.h - S(60)) { h = U.h - S(60); }
    Rect r = rect((U.w - w) / 2, (U.h - h) / 2, w, h);
    float rad = D(g_rm.radius_card);
    if (g_glass) { glass_dialog(c, &GT, r, D(22)); return r; }
    gfx_shadow(c, r, rad, D(24), D(8), g_dark ? 0x80000000 : 0x30000000);
    gfx_rrect(c, r, rad, T->raised, T->raised);
    gfx_rrect_stroke(c, r, rad, D(0.75f), T->hair);
    return r;
}

static void close_modal(void) { U.modal = M_NONE; U.again = true; }

/* row of buttons at the bottom of a modal, right aligned; returns the index clicked or -1 */
/* the dialog's buttons along the bottom, right-aligned. The first nleft of them go on the far left
   instead, away from the others (so Move never sits next to Delete). Too wide: one per row. */
static int modal_buttons_split(Canvas *c, Rect r, const char *id, const char **labels, const int *kinds, const bool *enabled, int n, int nleft)
{
    float bh = S(80), x = r.x + r.w - S(40), y = r.y + r.h - bh - S(32);
    int res = -1;
    float total = nleft > 0 ? S(60) : 0;
    for (int i = 0; i < n; i++) { total += button_w(labels[i], bh, false) + S(14); }
    bool stack = total > r.w - S(80);
    if (stack) { bh = S(74); y = r.y + r.h - S(32) - n * (bh + S(12)) + S(12); }
    for (int i = n - 1; i >= nleft; i--)
    {
        float bw = stack ? r.w - S(80) : button_w(labels[i], bh, false);
        Rect b = stack ? rect(r.x + S(40), y + i * (bh + S(12)), bw, bh) : rect(x - bw, y, bw, bh);
        if (button(c, id, i, b, labels[i], kinds[i], enabled ? enabled[i] : true, -1)) { res = i; }
        if (!stack) { x -= bw + S(14); }
    }
    float lx = r.x + S(40);
    for (int i = 0; i < nleft; i++)
    {
        float bw = stack ? r.w - S(80) : button_w(labels[i], bh, false);
        Rect b = stack ? rect(r.x + S(40), y + i * (bh + S(12)), bw, bh) : rect(lx, y, bw, bh);
        if (button(c, id, i, b, labels[i], kinds[i], enabled ? enabled[i] : true, -1)) { res = i; }
        if (!stack) { lx += bw + S(14); }
    }
    return res;
}

static int modal_buttons(Canvas *c, Rect r, const char *id, const char **labels, const int *kinds, const bool *enabled, int n)
{
    return modal_buttons_split(c, r, id, labels, kinds, enabled, n, 0);
}

static float modal_buttons_split_h(Rect r, const char **labels, int n, int nleft)
{
    float total = nleft > 0 ? S(60) : 0;
    for (int i = 0; i < n; i++) { total += button_w(labels[i], S(80), false) + S(14); }
    if (total > r.w - S(80)) { return n * S(86) + S(32); }
    return S(80) + S(32);
}

static float modal_buttons_h(Rect r, const char **labels, int n)
{
    float total = 0;
    for (int i = 0; i < n; i++) { total += button_w(labels[i], S(80), false) + S(14); }
    if (total > r.w - S(80)) { return n * S(86) + S(32); }
    return S(80) + S(32);
}

/* system picker look: maker groups, a short tag per console */
static const char *const k_makers[5] = { "NINTENDO", "SEGA", "SONY", "MICROSOFT", "OTHER" };
static const struct { const char *key, *tag; int maker; } k_sys_look[] = {
    { "nes", "NES", 0 }, { "snes", "SNES", 0 }, { "gb", "GB", 0 }, { "gbc", "GBC", 0 }, { "gba", "GBA", 0 }, { "nds", "DS", 0 },
    { "n3ds", "3DS", 0 }, { "n64", "N64", 0 }, { "gc", "GC", 0 }, { "wii", "Wii", 0 }, { "wiiu", "WiiU", 0 }, { "switch", "NSW", 0 },
    { "switch2", "NS2", 0 }, { "virtualboy", "VB", 0 },
    { "genesis", "MD", 1 }, { "sega32x", "32X", 1 }, { "mastersystem", "SMS", 1 }, { "gamegear", "GG", 1 }, { "saturn", "SAT", 1 },
    { "dreamcast", "DC", 1 },
    { "psx", "PS1", 2 }, { "ps2", "PS2", 2 }, { "psp", "PSP", 2 },
    { "segacd", "SCD", 1 }, { "ps3", "PS3", 2 }, { "xbox", "XBOX", 3 }, { "xbox360", "360", 3 },
    { "pcengine", "TG16", 4 }, { "pcenginecd", "TGCD", 4 }, { "neogeo", "NEO", 4 }, { "ngp", "NGP", 4 }, { "wonderswan", "WS", 4 },
    { "atarilynx", "LYNX", 4 }, { "atari2600", "2600", 4 }, { "atari5200", "5200", 4 }, { "atari7800", "7800", 4 },
    { "atarijaguar", "JAG", 4 }, { "atarijaguarcd", "JGCD", 4 }, { "3do", "3DO", 4 }, { "cdimono1", "CD-i", 4 },
    { "arcade", "ARC", 4 }, { "android", "APK", 4 },
};
static void sys_look(int s, const char **tag, int *maker)
{
    *tag = "?"; *maker = 4;
    if (s < 0) { return; }
    for (unsigned i = 0; i < sizeof k_sys_look / sizeof k_sys_look[0]; i++)
    {
        if (!strcmp(k_sys_look[i].key, g_systems[s].key)) { *tag = k_sys_look[i].tag; *maker = k_sys_look[i].maker; return; }
    }
}
static uint32_t maker_col(int m)
{
    switch (m) { case 0: return g_rt.bad; case 1: return g_rt.acc; case 2: return g_dark ? 0xff8e8cff : 0xff5856d6; case 3: return g_rt.good; }
    return g_rt.mut;
}

/* lays the tiles out under maker headings; fills pos[] (tile rects relative to the list top) and
   head_y[] (-1 = no heading); returns the list height */
#define PICK_TILE_H S(108)
#define PICK_GAP S(16)
static float pick_layout(const int *tiles, int nt, float w, int cols, Rect *pos, float *head_y)
{
    float cw = (w - PICK_GAP * (cols - 1)) / cols, y = 0;
    for (int g = 0; g < 5; g++)
    {
        int col = 0;
        head_y[g] = -1;
        for (int i = 0; i < nt; i++)
        {
            const char *tag; int m;
            sys_look(tiles[i], &tag, &m);
            if (m != g) { continue; }
            if (head_y[g] < 0) { head_y[g] = y; y += gfx_line_h(T_TINY) + S(12); }
            pos[i] = rect(col * (cw + PICK_GAP), y, cw, PICK_TILE_H);
            if (++col == cols) { col = 0; y += PICK_TILE_H + PICK_GAP; }
        }
        if (head_y[g] >= 0) { if (col) { y += PICK_TILE_H + PICK_GAP; } y += S(14); }
    }
    return y;
}

/* ext: disc image type of the item; when set, only the systems that use it are offered first */
static int pick_system(Canvas *c, const char *id, const char *title, const char *sub, const char *ext)
{
    /* the tiles: system ids, -1 = _Unsorted */
    static int tiles[256];
    static Rect pos[256];
    float head_y[5];
    int nt = 0, only = 0;
    if (ext && ext[0] && !U.pick_all) { only = disc_systems(ext, tiles, 64); }
    char head[200];
    if (only > 0) { nt = only; snprintf(head, sizeof head, "%s  ·  systems that use .%s files", sub, ext); }
    else { for (int i = 0; i < g_nsystems && nt < 250; i++) { tiles[nt++] = i; } snprintf(head, sizeof head, "%s", sub); }
    tiles[nt++] = -1;
    const char *labels[2] = { "Show all systems", "Cancel" };
    int kinds[2] = { B_QUIET, B_NORMAL };
    int nb = only > 0 ? 2 : 1;
    const char **bl = only > 0 ? labels : labels + 1;
    int *bk = only > 0 ? kinds : kinds + 1;
    /* wide tiles: three across on the top screen, two on the bottom; the dialog fits a short list */
    float mw = U.w * 0.86f;
    if (mw > U.w - S(60)) { mw = U.w - S(60); }
    float w = mw - S(80);
    int cols = (int)(w / S(440));
    if (cols < 2) { cols = 2; }
    if (cols > 4) { cols = 4; }
    if (only > 0 && cols > 2)
    {
        /* a short list: two columns in a narrower dialog */
        cols = 2; w = S(2 * 440) + PICK_GAP; mw = w + S(80);
    }
    float list_h = pick_layout(tiles, nt, w, cols, pos, head_y);
    float top = S(36) + gfx_line_h(T_SECTION) + S(6) + gfx_line_h(T_SMALL) + S(26);
    float mh = top + list_h + S(8) + S(80) + S(72);
    if (mh > U.h * 0.9f) { mh = U.h * 0.9f; }
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36);
    w = r.w - S(80);
    text(c, T_SECTION, x, y, title, T->fg);
    y += gfx_line_h(T_SECTION) + S(6);
    text_fit(c, T_SMALL, x, y, w, head, T->mut, true);
    y += gfx_line_h(T_SMALL) + S(26);
    float bh = modal_buttons_h(r, bl, nb);
    Rect view = rect(x - S(10), y, w + S(20), r.y + r.h - bh - y - S(8));
    int result = -3;
    scroll_begin(c, &sc_sys, view);
    for (int g = 0; g < 5; g++)
    {
        if (head_y[g] < 0) { continue; }
        float hy = y + head_y[g] - sc_sys.off;
        if (hy > view.y - S(60) && hy < view.y + view.h) { text(c, T_TINY, x + S(4), hy, k_makers[g], T->mut); }
    }
    for (int i = 0; i < nt; i++)
    {
        int s = tiles[i];
        Rect b = rect(x + pos[i].x, y + pos[i].y - sc_sys.off, pos[i].w, pos[i].h);
        if (b.y + b.h < view.y - b.h || b.y > view.y + view.h + b.h) { continue; }
        uint32_t hid = hash_id(id, s < 0 ? 9998 : s);
        row_bg(c, b, hid);
        if (hit(hid, b, true)) { result = s; }
        const char *tag; int m;
        sys_look(s, &tag, &m);
        /* a tinted badge with the console's short name, then its name and folder */
        uint32_t mc = s < 0 ? g_rt.mut : maker_col(m);
        float bs = b.h - S(40);
        Rect badge = rect(b.x + S(20), b.y + S(20), S(104), bs);
        gfx_rrect(c, badge, D(g_rm.radius_ctrl), argb_a(mc, g_dark ? 60 : 36), argb_a(mc, g_dark ? 60 : 36));
        int ts = gfx_text_w(T_STRONG, tag) > badge.w - S(16) ? T_TINY : T_STRONG;
        text_center(c, ts, badge, tag, mc);
        float tx = badge.x + badge.w + S(20), tw = b.x + b.w - S(20) - tx;
        const char *t1 = s >= 0 ? g_systems[s].title : "Unsorted";
        const char *t2 = s >= 0 ? g_systems[s].folder : "Roms/_Unsorted";
        float ty = b.y + (b.h - gfx_line_h(T_BODY) - gfx_line_h(T_SMALL) - S(2)) / 2;
        text_fit(c, T_BODY, tx, ty, tw, t1, T->fg, false);
        text_fit(c, T_SMALL, tx, ty + gfx_line_h(T_BODY) + S(2), tw, t2, T->mut, false);
    }
    scroll_end(c, &sc_sys, list_h);
    int k = modal_buttons(c, r, "pscancel", bl, bk, NULL, nb);
    if (nb == 2 && k == 0) { U.pick_all = true; sc_sys.off = 0; U.again = true; }
    else if (k == nb - 1 || U.back) { U.back = false; return -4; }
    return result;
}

static void modal_dl_item(Canvas *c)
{
    char what[700] = "";
    switch (U.m_kind)
    {
    case DK_WAIT: snprintf(what, sizeof what, "Still downloading. It is sorted once it stops changing."); break;
    case DK_PARTS: snprintf(what, sizeof what, "%s. The archive is unpacked as soon as every part has finished downloading.", U.m_note); break;
    case DK_ARCHIVE:
        snprintf(what, sizeof what, "%s.%s You can still file it under a system as it is, without unpacking.", U.m_note,
                 U.m_failed ? " Nothing was moved or deleted." : "");
        break;
    case DK_UNSORTED: snprintf(what, sizeof what, "No system could be worked out from the name or contents. It goes to _Unsorted unless you pick a system."); break;
    case DK_SKIP:
    {
        /* the reason, when the sorter recorded one: "... left in Downloads (reason)" */
        const char *det = strstr(U.m_note, "Downloads (");
        char reason[300] = "";
        if (det) { snprintf(reason, sizeof reason, "%s", det + 11); size_t L = strlen(reason); if (L && reason[L - 1] == ')') { reason[L - 1] = 0; } }
        snprintf(what, sizeof what, "ROM Tools couldn't tell which system this is for, so it's staying in Downloads. If it is a ROM, choose its system and it will be filed there%s.%s%s", U.m_unpacked ? " (unpacked)" : "", reason[0] ? " Details: " : "", reason);
        break;
    }
    case DK_UNPACK: if (U.m_sys < 0) { snprintf(what, sizeof what, "No system could be worked out from what's inside. ROM files still go to their own system folders; anything else goes to _Unsorted unless you pick a system."); } break;
    }
    bool known = U.m_sys >= 0 && (U.m_kind == DK_ROM || U.m_kind == DK_EXTRACT || U.m_kind == DK_UNPACK);
    bool arch_fail = U.m_kind == DK_ARCHIVE;
    const char *labels[3] = { "Cancel", "Choose system…", U.m_kind == DK_UNPACK ? "Unpack now" : (arch_fail ? "Try again" : "Sort now") };
    int nb = (U.m_kind == DK_WAIT || U.m_kind == DK_PARTS) ? 1 : ((arch_fail && !U.m_failed) || U.m_kind == DK_SKIP ? 2 : 3);
    float mw = S(1100) > U.w - S(60) ? U.w - S(60) : S(1100);
    float body = (known ? gfx_line_h(T_SMALL) + S(8) : 0) + (what[0] ? text_wrap(c, T_SMALL, 0, 0, mw - S(80), what, 0, false) : 0);
    float mh = S(36) + gfx_line_h(T_SECTION) + S(18) + gfx_line_h(T_BODY) + S(10) + body + S(40) + modal_buttons_h(rect(0, 0, mw, 0), labels, nb);
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text_fit(c, T_SECTION, x, y, w, U.m_name, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(18);
    char sz[32], line[300];
    fmt_size(sz, sizeof sz, (double)U.m_size);
    if (U.m_nparts > 1) { snprintf(line, sizeof line, "%s in %d parts", sz, U.m_nparts); } else { snprintf(line, sizeof line, "%s", sz); }
    if (known)
    {
        size_t k = strlen(line);
        snprintf(line + k, sizeof line - k, "  ·  %s", sys_title(U.m_sys));
    }
    text(c, T_BODY, x, y, line, T->fg); y += gfx_line_h(T_BODY) + S(10);
    if (known)
    {
        int st = storage_for(&E.cfg, E.sd_ok, g_systems[U.m_sys].folder);
        char dest[MAXP + 96], us[32];
        fmt_size(us, sizeof us, (double)U.m_unpacked);
        if (U.m_kind == DK_UNPACK) { snprintf(dest, sizeof dest, "Unpacks into %s/%s  (%s)", storage_base(&E.cfg, st), g_systems[U.m_sys].folder, us); }
        else { snprintf(dest, sizeof dest, "Goes to %s/%s%s", storage_base(&E.cfg, st), g_systems[U.m_sys].folder, U.m_kind == DK_EXTRACT ? "  (unzipped)" : ""); }
        text_fit(c, T_SMALL, x, y, w, dest, T->mut, true); y += gfx_line_h(T_SMALL) + S(8);
    }
    if (what[0]) { text_wrap(c, T_SMALL, x, y, w, what, T->mut, true); }
    bool can = U.m_kind != DK_WAIT && U.m_kind != DK_PARTS && !E.prog.busy;
    int kinds[3] = { B_QUIET, B_NORMAL, B_PRIMARY };
    bool en[3] = { true, can, can };
    int k = modal_buttons(c, r, "dlm", labels, kinds, en, nb);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
    if (k == 1) { U.modal = M_PICK_SYS_DL; U.pick_all = false; sc_sys.off = 0; U.again = true; }
    if (k == 2)
    {
        if (arch_fail) { engine_retry(U.m_name); engine_log("Trying %s again", U.m_name); }
        else { engine_sort_one(U.m_name, -2); }
        close_modal();
    }
}

static void modal_entry(Canvas *c)
{
    int other0 = 1 - U.m_storage;
    /* Delete alone on the far left; Cancel and the moves on the right, so Cancel is never next to Delete */
    const char *labels[4] = { "Delete…", "Cancel", "Another system…", other0 == ST_SD ? "Move to SD card" : "Move to internal" };
    float mw = S(1200) > U.w - S(60) ? U.w - S(60) : S(1200);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(14) + gfx_line_h(T_BODY) + S(8) + gfx_line_h(T_SMALL) + S(40) + modal_buttons_split_h(rect(0, 0, mw, 0), labels, 4, 1));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    char shown[300];
    if (!U.m_dir && sys_by_folder(U.folder) >= 0) { game_name(shown, sizeof shown, U.m_name); } else { snprintf(shown, sizeof shown, "%s", U.m_name); }
    text_fit(c, T_SECTION, x, y, w, shown, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(14);
    char sz[32], line[200];
    fmt_size(sz, sizeof sz, (double)U.m_size);
    snprintf(line, sizeof line, "%s  ·  %s", U.m_dir ? "Folder" : "File", sz);
    text(c, T_BODY, x, y, line, T->fg);
    y += gfx_line_h(T_BODY) + S(8);
    char where[MAXP], parent[MAXP];
    snprintf(parent, sizeof parent, "%s", U.m_path);
    char *sl = strrchr(parent, '/'); if (sl) { *sl = 0; }
    pretty_path(where, sizeof where, parent);
    text_fit(c, T_SMALL, x, y, w, U.m_path[0] ? where : U.folder, T->mut, false);
    int other = 1 - U.m_storage;
    bool other_ok = other == ST_INT || E.sd_ok;
    int kinds[4] = { B_DANGER, B_QUIET, B_NORMAL, B_NORMAL };
    bool en[4] = { true, true, true, other_ok };
    int k = modal_buttons_split(c, r, "entm", labels, kinds, en, 4, 1);
    if (k == 1 || U.back) { U.back = false; close_modal(); }
    if (k == 0) { U.modal = M_BR_CONFIRM; U.m_lib = true; U.m_games = sys_by_folder(U.folder) >= 0; U.again = true; }
    if (k == 3) { engine_move_entry(U.folder, U.m_storage, U.m_name, U.folder, other); close_modal(); }
    if (k == 2) { U.modal = M_PICK_SYS_ENTRY; U.pick_all = true; sc_sys.off = 0; U.again = true; }
}

static void modal_confirm(Canvas *c, bool del)
{
    char msg[700];
    if (del)
    {
        char sz[32];
        fmt_size(sz, sizeof sz, (double)U.m_size);
        snprintf(msg, sizeof msg, "%s (%s) will be deleted from %s / %s. Deleted files don't go to a bin and can't be brought back.", U.m_name, sz, U.m_storage == ST_SD ? "SD card" : "Internal storage", U.folder);
    }
    else { snprintf(msg, sizeof msg, "Everything in %s will be moved to %s. Files that are already there are kept, and nothing is overwritten.", U.m_name, U.m_storage == ST_SD ? "the SD card" : "internal storage"); }
    const char *labels0[2] = { "Cancel", del ? "Delete" : "Move" };
    float mw = S(1000) > U.w - S(60) ? U.w - S(60) : S(1000);
    float bodyh = text_wrap(c, T_BODY, 0, 0, mw - S(80), msg, 0, false);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(16) + bodyh + S(40) + modal_buttons_h(rect(0, 0, mw, 0), labels0, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text(c, T_SECTION, x, y, del ? "Delete for good?" : "Move this system?", T->fg);
    y += gfx_line_h(T_SECTION) + S(16);
    text_wrap(c, T_BODY, x, y, w, msg, T->mut, true);
    const char *labels[2] = { "Cancel", del ? "Delete" : "Move" };
    int kinds[2] = { B_QUIET, del ? B_DANGER : B_PRIMARY };
    int k = modal_buttons(c, r, "conf", labels, kinds, NULL, 2);
    if (k == 0 || U.back) { U.back = false; U.modal = del ? M_ENTRY : M_NONE; U.again = true; }
    if (k == 1)
    {
        if (del) { engine_delete_entry(U.folder, U.m_storage, U.m_name); }
        else { engine_fix_folder(U.m_name); }
        close_modal();
    }
}

static int cmp_name(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }

static void picker_load(void)
{
    if (!strcmp(U.picker_loaded, U.picker_path)) { return; }
    snprintf(U.picker_loaded, sizeof U.picker_loaded, "%s", U.picker_path);
    free(U.picker_dirs);
    U.picker_dirs = NULL; U.picker_n = 0;
    DIR *d = opendir(U.picker_path);
    if (!d) { return; }
    struct dirent *e;
    int cap = 0;
    char p[MAXP + 260];
    while ((e = readdir(d)))
    {
        if (e->d_name[0] == '.') { continue; }
        snprintf(p, sizeof p, "%s/%s", strcmp(U.picker_path, "/") ? U.picker_path : "", e->d_name);
        if (!is_dir(p)) { continue; }
        if (U.picker_n == cap) { cap = cap ? cap * 2 : 32; U.picker_dirs = realloc(U.picker_dirs, (size_t)cap * 256); }
        snprintf(U.picker_dirs[U.picker_n++], 256, "%s", e->d_name);
    }
    closedir(d);
    if (U.picker_n > 1) { qsort(U.picker_dirs, (size_t)U.picker_n, 256, cmp_name); }
}

static void modal_folder(Canvas *c)
{
    picker_load();
    Rect r = modal_frame(c, U.w * 0.86f, U.h * 0.9f);
    float x = r.x + S(36), y = r.y + S(32), w = r.w - S(72);
    static const char *titles[3] = { "Downloads folder", "ROMs folder on internal storage", "ROMs folder on the SD card" };
    text(c, T_SECTION, x, y, titles[U.picker_target], T->fg);
    y += gfx_line_h(T_SECTION) + S(4);
    text_fit(c, T_SMALL, x, y, w, U.picker_path, T->acc2, true);
    y += gfx_line_h(T_SMALL) + S(18);
    /* quick roots */
    float bh = S(66), bx = x;
    float b0 = button_w("Up", bh, true);
    if (button(c, "pk_up", 0, rect(bx, y, b0, bh), "Up", B_NORMAL, strcmp(U.picker_path, "/storage") && strlen(U.picker_path) > 1, IC_UP) || U.back)
    {
        if (U.back) { U.back = false; close_modal(); return; }
        char *s = strrchr(U.picker_path, '/');
        if (s && s != U.picker_path) { *s = 0; } else { snprintf(U.picker_path, sizeof U.picker_path, "/storage"); }
        sc_pick.off = 0;
    }
    bx += b0 + S(12);
    float b1 = button_w("Internal", bh, true);
    if (button(c, "pk_int", 0, rect(bx, y, b1, bh), "Internal", B_NORMAL, true, IC_CHIP)) { snprintf(U.picker_path, sizeof U.picker_path, "/storage/emulated/0"); sc_pick.off = 0; }
    bx += b1 + S(12);
    char sdroot[MAXP] = "";
    if (E.sd_ok) { snprintf(sdroot, sizeof sdroot, "%s", E.cfg.sd_roms); if (!strncmp(sdroot, "/storage/", 9)) { char *s = strchr(sdroot + 9, '/'); if (s) { *s = 0; } } }
    float b2 = button_w("SD card", bh, true);
    if (button(c, "pk_sd", 0, rect(bx, y, b2, bh), "SD card", B_NORMAL, sdroot[0] != 0, IC_SD)) { snprintf(U.picker_path, sizeof U.picker_path, "%s", sdroot); sc_pick.off = 0; }
    y += bh + S(20);
    const char *labels[2] = { "Cancel", "Use this folder" };
    int kinds[2] = { B_QUIET, B_PRIMARY };
    float mbh = modal_buttons_h(r, labels, 2);
    Rect view = rect(x - S(8), y, w + S(16), r.y + r.h - mbh - y - S(8));
    scroll_begin(c, &sc_pick, view);
    float rh = S(88), gap = S(10);
    int picked = -1;
    for (int i = 0; i < U.picker_n; i++)
    {
        float ry = y + i * (rh + gap) - sc_pick.off;
        if (ry + rh < view.y - rh || ry > view.y + view.h + rh) { continue; }
        Rect b = rect(x, ry, w, rh);
        uint32_t id = hash_id("pkrow", i);
        row_bg(c, b, id);
        if (hit(id, b, true)) { picked = i; }
        icon(c, IC_FOLDER, b.x + S(46), b.y + rh / 2, S(44), T->acc2);
        text_fit(c, T_BODY, b.x + S(90), b.y + (rh - gfx_line_h(T_BODY)) / 2, b.w - S(160), U.picker_dirs[i], T->fg, true);
        icon(c, IC_CHEV_R, b.x + b.w - S(40), b.y + rh / 2, S(36), T->mut);
    }
    if (U.picker_n == 0) { text(c, T_BODY, x, y + S(10), "No folders in here.", T->mut); }
    scroll_end(c, &sc_pick, U.picker_n * (rh + gap));
    if (picked >= 0)
    {
        char np[MAXP];
        snprintf(np, sizeof np, "%s/%s", strcmp(U.picker_path, "/") ? U.picker_path : "", U.picker_dirs[picked]);
        snprintf(U.picker_path, sizeof U.picker_path, "%s", np);
        sc_pick.off = 0;
        U.again = true;
    }
    int k = modal_buttons(c, r, "pkb", labels, kinds, NULL, 2);
    if (k == 0) { close_modal(); }
    if (k == 1)
    {
        char *dst = U.picker_target == 0 ? E.cfg.downloads : U.picker_target == 1 ? E.cfg.int_roms : E.cfg.sd_roms;
        snprintf(dst, MAXP, "%s", U.picker_path);
        engine_save();
        engine_log("%s set to %s", titles[U.picker_target], U.picker_path);
        E.lib_valid = false;
        engine_refresh();
        close_modal();
    }
}

static void modal_screens(Canvas *c)
{
    const char *here = U.here == 0 ? "top" : U.here == 1 ? "bottom" : NULL;
    const char *other = U.here == 0 ? "bottom" : U.here == 1 ? "top" : "other";
    bool two = U.screens >= 2;
    float mw = S(1000) > U.w - S(60) ? U.w - S(60) : S(1000);
    float rh = S(124), gap = S(14);
    float mh = S(36) + gfx_line_h(T_SECTION) + S(8) + gfx_line_h(T_SMALL) + S(28) + 2 * (rh + gap) + gfx_line_h(T_SMALL) + S(8) + S(80) + S(32);
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text(c, T_SECTION, x, y, "Screens", T->fg);
    y += gfx_line_h(T_SECTION) + S(8);
    char sub[160];
    if (!two) { snprintf(sub, sizeof sub, "Only one screen is available right now"); }
    else if (here) { snprintf(sub, sizeof sub, "This window is on the %s screen%s", here, U.other_open ? ", and ROM Tools is open on both" : ""); }
    else { snprintf(sub, sizeof sub, "ROM Tools can run on either screen, or both"); }
    text_fit(c, T_SMALL, x, y, w, sub, T->mut, false);
    y += gfx_line_h(T_SMALL) + S(28);
    char l1[96], c1[120], l2[96];
    snprintf(l1, sizeof l1, "Move to the %s screen", other);
    snprintf(c1, sizeof c1, "Shortcut: press Select");
    const char *c2;
    int a2;
    if (!U.other_open) { snprintf(l2, sizeof l2, "Also open on the %s screen", other); c2 = "Each screen can show a different page"; a2 = SA_OPEN_OTHER; }
    else { snprintf(l2, sizeof l2, "Close this window"); c2 = "ROM Tools keeps running on the other screen"; a2 = SA_CLOSE_THIS; }
    const char *labels[2] = { l1, l2 }, *caps[2] = { c1, c2 };
    int acts[2] = { SA_MOVE, a2 }, ics[2] = { U.here == 0 ? IC_SCREENS_B : IC_SCREENS_T, IC_SCREENS };
    for (int i = 0; i < 2; i++)
    {
        Rect b = rect(x, y, w, rh);
        uint32_t id = hash_id("scr_opt", i);
        row_bg(c, b, id);
        if (hit(id, b, two)) { U.action = acts[i]; close_modal(); }
        icon(c, ics[i], b.x + S(56), b.y + rh / 2, S(56), two ? T->acc : T->mut);
        text_fit(c, T_BODY, b.x + S(110), b.y + S(22), b.w - S(140), labels[i], two ? T->fg : T->mut, false);
        text_fit(c, T_SMALL, b.x + S(110), b.y + S(22) + gfx_line_h(T_BODY) + S(6), b.w - S(140), caps[i], T->mut, false);
        y += rh + gap;
    }
    text_fit(c, T_SMALL, x, y + S(4), w, "Pick where it opens in Settings > Screens", T->mut, false);
    const char *bl[1] = { "Close" };
    int bk[1] = { B_QUIET };
    if (modal_buttons(c, r, "scrb", bl, bk, NULL, 1) == 0 || U.back) { U.back = false; close_modal(); }
}

/* ------------------------------------------------------------------ sort preview
   What Sort now will do: where each download goes and the space it needs on each storage, checked
   against what's free (in list order, the way the sorter runs). Downloads that wouldn't fit are
   marked; the sorter skips them too, so a sort never stops halfway with a full card. */
#define PREVIEW_MARGIN (64ll << 20)
static void preview_space_line(Canvas *c, Rect r, int st, long long need, int n)
{
    card(c, r, S(22), false);
    icon(c, st == ST_SD ? IC_SD : IC_CHIP, r.x + S(44), r.y + r.h / 2, S(40), T->mut);
    const char *name = st == ST_SD ? "SD card" : "Internal storage";
    char a[32], b[32], line[160];
    long long fr = E.free_b[st];
    bool over = fr >= 0 && need > 0 && need + PREVIEW_MARGIN > fr;
    fmt_size(a, sizeof a, (double)need);
    fmt_size(b, sizeof b, (double)(fr > 0 ? fr : 0));
    if (!n) { snprintf(line, sizeof line, "Nothing goes here"); }
    else if (need == 0) { snprintf(line, sizeof line, "%d file%s, no extra space needed  ·  %s free", n, n == 1 ? "" : "s", b); }
    else { snprintf(line, sizeof line, "%d file%s, needs %s  ·  %s free", n, n == 1 ? "" : "s", a, b); }
    float tx = r.x + S(84), tw = r.w - S(108);
    text_fit(c, T_BODY, tx, r.y + S(16), tw, name, T->fg, false);
    text_fit(c, T_SMALL, tx, r.y + S(16) + gfx_line_h(T_BODY) + S(4), tw, line, over ? T->warn : T->mut, false);
    if (E.total_b[st] > 0 && need > 0)
    {
        /* what's used now, and what this sort adds on top */
        Rect br = rect(tx, r.y + r.h - S(28), tw, S(10));   /* clear of the line above it */
        double used = 1.0 - (double)fr / (double)E.total_b[st], add = (double)need / (double)E.total_b[st];
        bar(c, br, used + add, over ? T->warn : T->acc2);
        bar(c, br, used, T->acc);
    }
}

static void modal_preview(Canvas *c)
{
    /* the plan, in the order the sorter goes through the list */
    static int idx[512]; static bool fits[512];
    int n = 0, nfit = 0, cnt[2] = { 0, 0 };
    long long run[2] = { 0, 0 };
    for (int i = 0; i < E.ndl && n < 512; i++)
    {
        const DlItem *it = &E.dl[i];
        if (!sortable(it)) { continue; }
        int st = it->storage;
        long long fr = E.free_b[st];
        bool ok = !(it->need > 0 && fr >= 0 && run[st] + it->need + PREVIEW_MARGIN > fr);
        if (ok) { run[st] += it->need; cnt[st]++; nfit++; }
        idx[n] = i; fits[n] = ok; n++;
    }
    char title[80], go[40];
    snprintf(title, sizeof title, n == 1 ? "Sort 1 download?" : "Sort %d downloads?", n);
    if (nfit == n) { snprintf(go, sizeof go, "Sort %d", nfit); } else { snprintf(go, sizeof go, "Sort the %d that fit", nfit); }
    const char *labels[2] = { "Cancel", go };
    int kinds[2] = { B_QUIET, B_PRIMARY };
    bool en[2] = { true, nfit > 0 && !E.prog.busy };
    float mw = U.w * 0.86f;
    if (mw > S(1500)) { mw = S(1500); }
    const char *sub = nfit == n ? "Where each one goes. Nothing is overwritten, and the sort can be undone from Activity."
                                : "Some won't fit in the space that's free. They stay in Downloads; the rest are sorted.";
    float subh = text_wrap(c, T_SMALL, 0, 0, mw - S(80), sub, 0, false);
    /* space on each storage: side by side on the top screen, stacked on the bottom one */
    float sh = S(138), rh = S(104), gap = S(10);
    bool two = U.wide;
    int sts[2] = { ST_SD, ST_INT }, ns = 0;
    for (int k = 0; k < 2; k++) { if (sts[k] == ST_INT || E.sd_ok) { sts[ns++] = sts[k]; } }
    float cards_h = two ? sh + S(22) : ns * (sh + S(12)) + S(10);
    float mh = S(36) + gfx_line_h(T_SECTION) + S(6) + subh + S(22) + cards_h + (n ? n * (rh + gap) : S(60)) + S(8) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2) + S(8);
    if (mh > U.h * 0.9f) { mh = U.h * 0.9f; }
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text(c, T_SECTION, x, y, title, T->fg);
    y += gfx_line_h(T_SECTION) + S(6);
    text_wrap(c, T_SMALL, x, y, w, sub, nfit == n ? T->mut : T->warn, true);
    y += subh + S(22);
    for (int k = 0; k < ns; k++)
    {
        Rect sr = two ? rect(x + k * (w + S(16)) / ns, y, (w - S(16) * (ns - 1)) / ns, sh) : rect(x, y + k * (sh + S(12)), w, sh);
        preview_space_line(c, sr, sts[k], run[sts[k]], cnt[sts[k]]);
    }
    y += cards_h;
    float bh = modal_buttons_h(r, labels, 2);
    Rect view = rect(x - S(8), y, w + S(16), r.y + r.h - bh - y - S(8));
    scroll_begin(c, &sc_prev, view);
    for (int k = 0; k < n; k++)
    {
        float ry = y + k * (rh + gap) - sc_prev.off;
        if (ry + rh < view.y - rh || ry > view.y + view.h + rh) { continue; }
        const DlItem *it = &E.dl[idx[k]];
        Rect b = rect(x, ry, w, rh);
        row_bg(c, b, hash_id("prev", k));
        char dest[96], meta[220], sz[32], ns2[32];
        const char *where = it->storage == ST_SD ? "SD" : "Internal";
        const char *folder = it->sys >= 0 ? g_systems[it->sys].folder : "_Unsorted";
        snprintf(dest, sizeof dest, "%s · %s", where, folder);
        fmt_size(sz, sizeof sz, (double)(it->kind == DK_UNPACK || it->kind == DK_EXTRACT ? it->unpacked : it->size));
        fmt_size(ns2, sizeof ns2, (double)it->need);
        const char *how = it->kind == DK_UNPACK ? "unpacked" : it->kind == DK_EXTRACT ? "unzipped" : "moved";
        if (!fits[k]) { snprintf(meta, sizeof meta, "Stays in Downloads: needs %s on %s", ns2, it->storage == ST_SD ? "the SD card" : "internal storage"); }
        else if (it->need == 0) { snprintf(meta, sizeof meta, "%s, %s  ·  same storage, no extra space", sys_title(it->sys), how); }
        else { snprintf(meta, sizeof meta, "%s, %s  ·  takes %s", sys_title(it->sys), how, sz); }
        const char *chipl = fits[k] ? dest : "Won't fit";
        uint32_t ccol = fits[k] ? T->good : T->warn;
        float cw = chip_w(chipl);
        chip(c, b.x + b.w - S(24), b.y + rh / 2, chipl, ccol, true);
        icon(c, fits[k] ? (it->kind == DK_UNPACK || it->kind == DK_EXTRACT ? IC_BOX : IC_CHECK) : IC_WARN, b.x + S(50), b.y + rh / 2, S(42), ccol);
        float tx = b.x + S(96), tw = b.w - S(96) - cw - S(48);
        text_fit(c, T_BODY, tx, b.y + S(16), tw, it->name, T->fg, true);
        text_fit(c, T_SMALL, tx, b.y + S(16) + gfx_line_h(T_BODY) + S(4), tw, meta, fits[k] ? T->mut : T->warn, false);
    }
    if (n == 0) { text(c, T_BODY, x, y + S(10), "Nothing is ready to sort right now.", T->mut); }
    scroll_end(c, &sc_prev, n * (rh + gap));
    int k = modal_buttons(c, r, "prevb", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
    if (k == 1) { engine_sort_all(); close_modal(); }
}

/* ------------------------------------------------------------------ undo the last sort */
static void modal_undo(Canvas *c)
{
    UndoInfo *u = &E.undo;
    const char *labels[2] = { "Cancel", "Undo" };
    int kinds[2] = { B_QUIET, B_PRIMARY };
    bool en[2] = { true, u->avail && u->nok > 0 && !E.prog.busy };
    float mw = S(1300) > U.w - S(60) ? U.w - S(60) : S(1300);
    const char *expl = "Each download goes back into Downloads exactly as it was. Files that were unpacked from an archive are removed once the archive itself is back.";
    float eh = text_wrap(c, T_SMALL, 0, 0, mw - S(80), expl, 0, false);
    int shown = u->nitems < UNDO_MAX ? u->nitems : UNDO_MAX;
    float rh = S(104), gap = S(10);
    float top = S(36) + gfx_line_h(T_SECTION) + S(6) + gfx_line_h(T_SMALL) + S(16) + eh + S(22);
    float mh = top + shown * (rh + gap) + S(8) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2) + S(8);
    if (mh > U.h * 0.9f) { mh = U.h * 0.9f; }
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text(c, T_SECTION, x, y, "Undo the last sort?", T->fg);
    y += gfx_line_h(T_SECTION) + S(6);
    char wt[48], sub[200];
    when_text(wt, sizeof wt, u->when);
    snprintf(sub, sizeof sub, "%s, %s  ·  %d of %d download%s can go back", u->label, wt, u->nok, u->nitems, u->nitems == 1 ? "" : "s");
    text_fit(c, T_SMALL, x, y, w, sub, T->mut, false);
    y += gfx_line_h(T_SMALL) + S(16);
    text_wrap(c, T_SMALL, x, y, w, expl, T->fg, true);
    y += eh + S(22);
    float bh = modal_buttons_h(r, labels, 2);
    Rect view = rect(x - S(8), y, w + S(16), r.y + r.h - bh - y - S(8));
    scroll_begin(c, &sc_undo, view);
    for (int k = 0; k < shown; k++)
    {
        float ry = y + k * (rh + gap) - sc_undo.off;
        if (ry + rh < view.y - rh || ry > view.y + view.h + rh) { continue; }
        UndoItem *it = &u->items[k];
        Rect b = rect(x, ry, w, rh);
        row_bg(c, b, hash_id("undoi", k));
        const char *chipl = it->ok ? "Goes back" : "Can't undo";
        uint32_t col = it->ok ? T->good : T->warn;
        float cw = chip_w(chipl);
        chip(c, b.x + b.w - S(24), b.y + rh / 2, chipl, col, true);
        icon(c, it->ok ? IC_UNDO : IC_WARN, b.x + S(50), b.y + rh / 2, S(42), col);
        char meta[160];
        if (it->ok) { snprintf(meta, sizeof meta, "%d file%s put back", it->files, it->files == 1 ? "" : "s"); } else { snprintf(meta, sizeof meta, "%s", it->why); }
        float tx = b.x + S(96), tw = b.w - S(96) - cw - S(48);
        text_fit(c, T_BODY, tx, b.y + S(16), tw, it->name, T->fg, true);
        text_fit(c, T_SMALL, tx, b.y + S(16) + gfx_line_h(T_BODY) + S(4), tw, meta, it->ok ? T->mut : T->warn, false);
    }
    scroll_end(c, &sc_undo, shown * (rh + gap));
    int k = modal_buttons(c, r, "undob", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
    if (k == 1) { engine_undo_last(); engine_log("Undoing the last sort…"); close_modal(); }
}

/* ------------------------------------------------------------------ Storage page dialogs */
/* a file on the Storage page: what it is, where, how big; Delete asks again */
static void modal_br_entry(Canvas *c)
{
    char why[200];
    bool can = deletable_path(U.m_path, why, sizeof why) && !E.prog.busy;
    const char *labels[2] = { "Close", "Delete…" };
    float mw = S(1200) > U.w - S(60) ? U.w - S(60) : S(1200);
    char game[300], sz[32], line[200], where[MAXP], parent[MAXP];
    game_name(game, sizeof game, U.m_name);
    fmt_size(sz, sizeof sz, (double)U.m_size);
    snprintf(parent, sizeof parent, "%s", U.m_path);
    char *sl = strrchr(parent, '/'); if (sl) { *sl = 0; }
    pretty_path(where, sizeof where, parent);
    const char *dot = strrchr(U.m_name, '.');
    snprintf(line, sizeof line, "%s  ·  %s", dot && dot[1] ? dot + 1 : "File", sz);
    float note_h = !can && why[0] ? gfx_line_h(T_SMALL) + S(10) : 0;
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(10) + gfx_line_h(T_SMALL) + S(16) + gfx_line_h(T_BODY) + S(8) + gfx_line_h(T_SMALL) + note_h + S(40) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text_fit(c, T_SECTION, x, y, w, U.m_games ? game : U.m_name, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(10);
    text_fit(c, T_SMALL, x, y, w, U.m_name, T->mut, true);
    y += gfx_line_h(T_SMALL) + S(16);
    text(c, T_BODY, x, y, line, T->fg);
    y += gfx_line_h(T_BODY) + S(8);
    text_fit(c, T_SMALL, x, y, w, where, T->mut, true);
    y += gfx_line_h(T_SMALL) + S(10);
    if (!can && why[0]) { text_fit(c, T_SMALL, x, y, w, why, T->warn, false); }
    int kinds[2] = { B_QUIET, B_DANGER };
    bool en[2] = { true, can };
    int k = modal_buttons(c, r, "bren", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
    if (k == 1) { U.modal = M_BR_CONFIRM; U.again = true; }
}

/* the one place the Storage page deletes: says exactly what goes, how big it is and where it is */
static void modal_br_confirm(Canvas *c)
{
    char sz[32], what[200], where[MAXP], parent[MAXP], game[300];
    fmt_size(sz, sizeof sz, (double)U.m_size);
    if (U.m_dir && !U.m_sized) { snprintf(what, sizeof what, "Folder  ·  still measuring its size"); }
    else if (U.m_dir) { snprintf(what, sizeof what, "Folder  ·  %d file%s  ·  %s", U.m_files, U.m_files == 1 ? "" : "s", sz); }
    else { snprintf(what, sizeof what, "File  ·  %s", sz); }
    snprintf(parent, sizeof parent, "%s", U.m_path);
    char *sl = strrchr(parent, '/'); if (sl) { *sl = 0; }
    pretty_path(where, sizeof where, parent);
    game_name(game, sizeof game, U.m_name);
    const char *warn = U.m_dir ? "Everything inside this folder is deleted too. Deleted files don't go to a bin and can't be brought back."
                               : "Deleted files don't go to a bin and can't be brought back.";
    const char *labels[2] = { "Cancel", "Delete" };
    float mw = S(1100) > U.w - S(60) ? U.w - S(60) : S(1100);
    float warn_h = text_wrap(c, T_SMALL, 0, 0, mw - S(80) - S(56), warn, 0, false);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(24) + gfx_line_h(T_STRONG) + S(8) + gfx_line_h(T_SMALL) * 2 + S(4) + S(24) + warn_h + S(36) + S(28) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text(c, T_SECTION, x, y, U.m_dir ? "Delete this folder for good?" : U.m_games ? "Delete this game for good?" : "Delete this file for good?", T->fg);
    y += gfx_line_h(T_SECTION) + S(24);
    text_fit(c, T_STRONG, x, y, w, U.m_games && !U.m_dir ? game : U.m_name, T->fg, true);
    y += gfx_line_h(T_STRONG) + S(8);
    text_fit(c, T_SMALL, x, y, w, what, T->fg, false);
    y += gfx_line_h(T_SMALL) + S(4);
    text_fit(c, T_SMALL, x, y, w, where, T->mut, true);
    y += gfx_line_h(T_SMALL) + S(24);
    /* the warning, in a tinted box with a warning sign */
    Rect wb = rect(x, y, w, warn_h + S(36));
    gfx_rrect(c, wb, S(16), argb_a(T->bad, 30), argb_a(T->bad, 30));
    icon(c, IC_WARN, wb.x + S(30), wb.y + wb.h / 2, S(36), T->bad);
    text_wrap(c, T_SMALL, wb.x + S(56), wb.y + S(18), wb.w - S(56) - S(20), warn, T->fg, true);
    int kinds[2] = { B_QUIET, B_DANGER };
    int k = modal_buttons(c, r, "brcf", labels, kinds, NULL, 2);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
    if (k == 1)
    {
        /* a system's page lists both storages and re-reads itself after a delete */
        if (U.m_lib) { engine_delete_entry(U.folder, U.m_storage, U.m_name); }
        else { engine_delete_path(U.m_path); }
        close_modal();
    }
}

/* Activity > Deleted: everything deleted from the Library, newest first */
static void modal_deleted(Canvas *c)
{
    const char *labels[1] = { "Close" };
    float mw = S(1500) > U.w - S(60) ? U.w - S(60) : S(1500);
    /* as tall as the list needs (a few deletions no longer leave a screen-high empty sheet) */
    float rh = S(118), gap = S(10);
    float mh = S(36) + gfx_line_h(T_SECTION) + S(6) + gfx_line_h(T_SMALL) + S(20) + E.ndels * (rh + gap) + modal_buttons_h(rect(0, 0, mw, 0), labels, 1);
    if (mh > U.h - S(80)) { mh = U.h - S(80); }
    Rect r = modal_frame(c, mw, mh);
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    long long tot = 0;
    for (int i = 0; i < E.ndels; i++) { tot += E.dels[i].bytes; }
    char sz[32], sub[120];
    fmt_size(sz, sizeof sz, (double)tot);
    text(c, T_SECTION, x, y, "Deleted files", T->fg);
    y += gfx_line_h(T_SECTION) + S(6);
    snprintf(sub, sizeof sub, "%d deletion%s  ·  %s freed  ·  newest first", E.ndels, E.ndels == 1 ? "" : "s", sz);
    text_fit(c, T_SMALL, x, y, w, sub, T->mut, false);
    y += gfx_line_h(T_SMALL) + S(20);
    float bh = modal_buttons_h(rect(0, 0, mw, 0), labels, 1);
    Rect view = rect(x - S(8), y, w + S(16), r.y + r.h - bh - y);
    scroll_begin(c, &sc_del, view);
    for (int v = 0; v < E.ndels; v++)
    {
        float ry = y + v * (rh + gap) - sc_del.off;
        if (ry + rh < view.y - rh || ry > view.y + view.h + rh) { continue; }
        DelRec *d = &E.dels[E.ndels - 1 - v];
        Rect rr = rect(x, ry, w, rh);
        card(c, rr, D(g_rm.radius_row + 2), false);
        const char *nm = strrchr(d->path, '/');
        nm = nm ? nm + 1 : d->path;
        char a[32], when[48], where[MAXP], parent[MAXP], line[MAXP + 100];
        fmt_size(a, sizeof a, (double)d->bytes);
        when_text(when, sizeof when, d->when);
        snprintf(parent, sizeof parent, "%s", d->path);
        char *sl = strrchr(parent, '/'); if (sl) { *sl = 0; }
        pretty_path(where, sizeof where, parent);
        icon(c, IC_TRASH, rr.x + S(48), rr.y + rh / 2, S(44), d->ok ? T->mut : T->warn);
        float aw = gfx_text_w(T_STRONG, a);
        text(c, T_STRONG, rr.x + rr.w - S(28) - aw, rr.y + S(18), a, T->fg);
        text_fit(c, T_BODY, rr.x + S(96), rr.y + S(16), rr.w - S(96) - aw - S(56), nm, T->fg, true);
        snprintf(line, sizeof line, "%s  ·  %d file%s  ·  %s%s", when, d->files, d->files == 1 ? "" : "s", where, d->ok ? "" : "  ·  partly deleted");
        text_fit(c, T_SMALL, rr.x + S(96), rr.y + S(16) + gfx_line_h(T_BODY) + S(6), rr.w - S(124), line, d->ok ? T->mut : T->warn, true);
    }
    scroll_end(c, &sc_del, E.ndels * (rh + gap));
    int kinds[1] = { B_NORMAL };
    int k = modal_buttons(c, r, "delm", labels, kinds, NULL, 1);
    if (k == 0 || U.back) { U.back = false; close_modal(); }
}

/* ------------------------------------------------------------------ access page */
static void page_access(Canvas *c, Rect cr)
{
    float x = cr.x + S(60), y = cr.y + S(70), w = cr.w - S(120);
    icon(c, IC_FOLDER, x + S(40), y + S(40), S(90), T->acc);
    y += S(110);
    text(c, T_TITLE, x, y, "Allow access to your files", T->fg);
    y += gfx_line_h(T_TITLE) + S(20);
    y += text_wrap(c, T_BODY, x, y, w, "ROM Tools moves ROMs between your Downloads folder, internal storage and the SD card, so Android needs to let it manage all files. Tap the button, then switch on \"Allow access to manage all files\" and come back.", T->mut, true);
    y += S(40);
    float bw = button_w("Open settings", S(88), false);
    if (button(c, "access", 0, rect(x, y, bw, S(88)), "Open settings", B_PRIMARY, true, -1)) { plat_request_access(); }
}

/* ------------------------------------------------------------------ crash report page
   Shown once after a run that crashed, so the details can be screenshotted and sent. */
static void page_crash(Canvas *c, Rect cr)
{
    float x = cr.x + S(50), y = cr.y + S(44), w = cr.w - S(100);
    text(c, T_TITLE, x, y, "ROM Tools closed unexpectedly", T->fg);
    y += gfx_line_h(T_TITLE) + S(14);
    y += text_wrap(c, T_BODY, x, y, w, "Sorry about that. Please take a screenshot of this page and send it to the developer. A copy is saved in Documents as \"ROM Tools crash report.txt\".", T->mut, true);
    y += S(18);
    float bw = button_w("Continue", S(80), false);
    float by = cr.y + cr.h - S(44) - S(80);
    /* the details, line by line, in the space above the button */
    const char *p = g_crash_report;
    char line[200];
    while (p && *p && y + gfx_line_h(T_SMALL) < by - S(10))
    {
        int n = 0;
        while (p[n] && p[n] != '\n' && n < (int)sizeof line - 1) { line[n] = p[n]; n++; }
        line[n] = 0;
        p += n; if (*p == '\n') { p++; }
        text_fit(c, T_SMALL, x, y, w, line, T->fg, false);
        y += gfx_line_h(T_SMALL) + S(2);
    }
    if (button(c, "crash_ok", 0, rect(x, by, bw, S(80)), "Continue", B_PRIMARY, true, -1) || U.back) { U.back = false; g_crash_report = NULL; U.again = true; }
}

/* ------------------------------------------------------------------ Backups page
   The apps with their saves and data, on the microSD card (backup.c, thor-backup.sh). */
static BkApp *bk_find(const char *pkg) { for (int i = 0; i < g_bk.n; i++) { if (!strcmp(g_bk.app[i].pkg, pkg)) { return &g_bk.app[i]; } } return NULL; }

static float bk_progress(Canvas *c, float x, float y, float w)
{
    if (!g_bk.running) { return 0; }
    float pad = D(g_rm.pad);
    float ph = D(g_rm.font[ROMUI_TEXT_STRONG] * 1.4f + g_rm.font[ROMUI_TEXT_SMALL] * 1.4f + 10 + g_rm.bar_h), h = ph + pad * 2;
    Rect r = rect(x, y, w, h);
    card(c, r, D(g_rm.radius_card), false);
    float bh = D(g_rm.ctrl_h) - S(16), bw = button_w("Stop", bh, false);
    bool can = !g_bk.stopping && strcmp(g_bk.phase, "start") && strcmp(g_bk.phase, "install") && strcmp(g_bk.phase, "delete");
    if (button(c, "bkstop", 0, rect(r.x + r.w - pad - bw, r.y + (h - bh) / 2, bw, bh), "Stop", B_NORMAL, can, -1)) { bk_stop(); }
    char label[300], line[200], a[32], b[32];
    bool rest = !strncmp(g_bk.mode, "restore", 7);
    const char *nm = g_bk.pkg[0] && strcmp(g_bk.pkg, "-") ? bk_name(g_bk.pkg) : "";
    snprintf(label, sizeof label, "%s%s%s", rest ? "Restoring" : !strcmp(g_bk.mode, "forget") ? "Deleting backups" : "Backing up", nm[0] ? "  ·  " : "", nm);
    fmt_size(a, sizeof a, (double)g_bk.done); fmt_size(b, sizeof b, (double)g_bk.total);
    size_t k = 0;
    line[0] = 0;
    if (g_bk.count > 1) { k = (size_t)snprintf(line, sizeof line, "App %d of %d  ·  ", g_bk.index, g_bk.count); }
    bool amount = g_bk.total > 0 && (!strcmp(g_bk.phase, "copy") || !strcmp(g_bk.phase, "restore"));
    if (g_bk.stopping) { snprintf(line + k, sizeof line - k, "Stopping…"); }
    else if (amount) { snprintf(line + k, sizeof line - k, "%s of %s", a, b); }
    else { snprintf(line + k, sizeof line - k, "%s", !strcmp(g_bk.phase, "look") ? "Looking for changes" : !strcmp(g_bk.phase, "check") ? "Checking the copy" : !strcmp(g_bk.phase, "install") ? "Installing" : "Starting…"); }
    double t = now_s();
    if (!amount) { U.anim = true; }
    float frac = amount ? (float)((double)g_bk.done / (double)g_bk.total) : 0;
    if (frac > 1) { frac = 1; }
    Rect pr = rect(r.x + pad, r.y + pad, r.w - pad * 2 - bw - S(32), ph);
    if (g_glass) { glass_progress(c, &GT, pr, D(g_rm.bar_h), label, line, frac, !amount, (float)(t - (long)t), false); }
    else { romui_progress(R(c), RR(pr), label, line, frac, !amount, (float)(t - (long)t), 0); }
    return h + S(20);
}

/* a message instead of the list */
static void bk_message(Canvas *c, float x, float y, float w, int ic, uint32_t col, const char *msg)
{
    float mh = text_wrap(c, T_BODY, 0, 0, w - S(170), msg, 0, false);
    Rect r = rect(x, y, w, mh + S(80));
    card(c, r, S(24), false);
    icon(c, ic, r.x + S(70), r.y + r.h / 2, S(60), col);
    text_wrap(c, T_BODY, r.x + S(130), r.y + S(40), r.w - S(170), msg, T->fg, true);
}

static void page_backups(Canvas *c, Rect cr)
{
    float y = page_header(c, cr, "Backups", "Your apps, saves, Wi-Fi and settings, on the microSD card", 0);
    float x = cr.x + S(40), w = cr.w - S(80);
    if (!g_bk.ready) { bk_message(c, x, y, w, IC_CLOCK, T->mut, "Looking at the backups…"); U.anim = true; return; }
    if (g_bk.root == 0) { bk_message(c, x, y, w, IC_WARN, T->warn, "Backups need the Thor's own root service, and it did not answer. It is part of AYN's software: restart the Thor and try again. On another device this page can't work."); return; }
    if (g_bk.card == 0 && !g_bk.running) { bk_message(c, x, y, w, IC_SD, T->warn, "There is no microSD card. Backups are kept on the card, so they survive a problem with the Thor itself."); return; }

    float th = S(118);
    bool v = g_bk.automatic;
    card(c, rect(x, y, w, th), S(22), false);
    if (toggle(c, "bk_auto", rect(x, y, w, th), "Automatic backups", "While charging with the screen off. Copies only what changed", &v)) { bk_set_auto(v); }
    y += th + S(18);

    float bh = S(80), b1 = button_w("Back up now", bh, true);
    if (button(c, "bk_now", 0, rect(x, y, b1, bh), "Back up now", B_PRIMARY, !g_bk.running, IC_SD)) { bk_now(NULL); }
    int have = 0, bad = 0;
    float b2 = button_w("Restore all…", bh, true);
    for (int i = 0; i < g_bk.n; i++) { have += g_bk.app[i].when > 0; bad += g_bk.app[i].problem[0] && !g_bk.app[i].off; }
    char l1[200], l2[200], a[32], b[32], wt[48];
    if (g_bk.last_when) { when_text(wt, sizeof wt, g_bk.last_when); }
    if (!have) { snprintf(l1, sizeof l1, "Nothing is backed up yet"); }
    else if (bad) { snprintf(l1, sizeof l1, "%d backed up  ·  %d need%s a look", have, bad, bad == 1 ? "s" : ""); }
    else { snprintf(l1, sizeof l1, "%d backed up", have); }
    fmt_size(a, sizeof a, (double)g_bk.used); fmt_size(b, sizeof b, (double)g_bk.card_free);
    size_t k = 0;
    l2[0] = 0;
    if (g_bk.last_when && (!strcmp(g_bk.last_mode, "auto") || !strcmp(g_bk.last_mode, "now")))
    {
        k = (size_t)snprintf(l2, sizeof l2, "%s %s  ·  ", !strcmp(g_bk.last_why, "done") ? "Last run" : "Interrupted", wt);
    }
    if (g_bk.card == 1) { snprintf(l2 + k, sizeof l2 - k, "%s used, %s free", a, b); }
    if (have && button(c, "bk_all", 0, rect(x + w - b2, y, b2, bh), "Restore all…", B_NORMAL, !g_bk.running, IC_UNDO)) { U.modal = M_BK_ALL; U.bk_older = 0; U.again = true; }
    float sx = x + b1 + S(28), right = x + w - (have ? b2 + S(28) : 0);
    text_fit(c, T_STRONG, sx, y + S(6), right - sx, l1, bad ? T->warn : T->fg, false);
    text_fit(c, T_SMALL, sx, y + S(6) + gfx_line_h(T_STRONG), right - sx, l2, T->mut, false);
    y += bh + S(24);
    y += bk_progress(c, x, y, w);
    /* how a restore went stays on the page until the next run */
    if (!g_bk.running && !strncmp(g_bk.last_mode, "restore", 7) && time(NULL) - g_bk.last_when < 1800)
    {
        char pkg[128], msg[460]; const char *sp = strchr(g_bk.last_text, ' ');
        snprintf(pkg, sizeof pkg, "%s", g_bk.last_text);
        char *e = strchr(pkg, ' '); if (e) { *e = 0; }
        bool all = !strcmp(g_bk.last_mode, "restoreall"), ok = all ? !g_bk.last_failed : g_bk.last_saved > 0;
        if (all && !g_bk.last_saved && !g_bk.last_failed) { snprintf(msg, sizeof msg, "There was nothing to restore."); }
        else if (all) { snprintf(msg, sizeof msg, "%s%d restored%s. Restart the Thor to finish.", strcmp(g_bk.last_why, "done") ? "Stopped: " : "", g_bk.last_saved, g_bk.last_failed ? "; what did not work is marked below" : ""); }
        else if (g_bk.last_saved && !strcmp(pkg, BK_SYSTEM)) { snprintf(msg, sizeof msg, "Wi-Fi and settings were restored. Restart the Thor to finish.%s%s%s", sp && sp[1] ? " Note: " : "", sp && sp[1] ? sp + 1 : "", sp && sp[1] ? "." : ""); }
        else if (g_bk.last_saved) { snprintf(msg, sizeof msg, "%s was restored. Open it once to check it.", bk_name(pkg)); }
        else { snprintf(msg, sizeof msg, "%s was not restored: %s.", bk_name(pkg), sp && sp[1] ? sp + 1 : "it did not work"); }
        float mh = text_wrap(c, T_SMALL, 0, 0, w - S(110), msg, 0, false);
        Rect r = rect(x, y, w, mh + S(44));
        card(c, r, S(22), false);
        icon(c, ok ? IC_CHECK : IC_WARN, r.x + S(48), r.y + r.h / 2, S(42), ok ? T->good : T->bad);
        text_wrap(c, T_SMALL, r.x + S(90), r.y + S(22), w - S(110), msg, T->fg, true);
        y += r.h + S(20);
    }

    text(c, T_TINY, x + S(4), y, "APPS AND SAVES", T->mut);
    y += gfx_line_h(T_TINY) + S(12);
    Rect view = rect(x - S(8), y, w + S(16), cr.y + cr.h - S(24) - y);
    scroll_begin(c, &sc_bk, view);
    float rh = S(112), gap = S(12);
    for (int i = 0; i < g_bk.n; i++)
    {
        float ry = y + i * (rh + gap) - sc_bk.off;
        if (ry + rh < view.y - rh - gap || ry > view.y + view.h + rh + gap) { continue; }
        BkApp *p = &g_bk.app[i];
        Rect r = rect(x, ry, w, rh);
        uint32_t id = hash_id("bk", i);
        row_bg(c, r, id);
        if (hit(id, r, true)) { U.modal = M_BK_APP; snprintf(U.bk_pkg, sizeof U.bk_pkg, "%s", p->pkg); U.bk_older = 0; }
        const char *st; uint32_t col; int ic;
        if (p->off) { st = "Turned off"; col = T->mut; ic = IC_BOX; }
        else if (p->problem[0]) { st = "Needs a look"; col = T->warn; ic = IC_WARN; }
        else if (!p->installed) { st = "Not installed"; col = T->mut; ic = IC_BOX; }
        else if (p->when) { st = "Backed up"; col = T->good; ic = IC_CHECK; }
        else { st = "Not yet"; col = T->mut; ic = IC_CLOCK; }
        if (!strcmp(p->pkg, BK_SAVES) && ic == IC_CLOCK) { ic = IC_FOLDER; }
        if (!strcmp(p->pkg, BK_SYSTEM) && ic == IC_CLOCK) { ic = IC_GEAR; }
        gfx_circle(c, r.x + S(56), r.y + rh / 2, S(32), argb_a(col, 40));
        icon(c, ic, r.x + S(56), r.y + rh / 2, S(44), col);
        float cw = chip_w(st), tx = r.x + S(108), mw = r.w - S(108) - cw - S(48);
        chip(c, r.x + r.w - S(24), r.y + rh / 2, st, col, true);
        text_fit(c, T_BODY, tx, r.y + S(18), mw, p->name, T->fg, true);
        char meta[320];
        if (p->problem[0] && !p->off) { snprintf(meta, sizeof meta, "%c%s", p->problem[0] >= 'a' && p->problem[0] <= 'z' ? p->problem[0] - 32 : p->problem[0], p->problem + 1); }
        else if (p->when)
        {
            fmt_size(a, sizeof a, (double)p->bytes); when_text(wt, sizeof wt, p->when);
            if (p->nolder) { snprintf(meta, sizeof meta, "%s  ·  %s  ·  %d older version%s", wt, a, p->nolder, p->nolder == 1 ? "" : "s"); } else { snprintf(meta, sizeof meta, "%s  ·  %s", wt, a); }
        }
        else if (!strcmp(p->pkg, BK_SAVES)) { snprintf(meta, sizeof meta, "RetroArch, Azahar and others keep saves in shared folders"); }
        else if (!strcmp(p->pkg, BK_SYSTEM)) { snprintf(meta, sizeof meta, "Wi-Fi networks, screen, sound, fan and button settings"); }
        else { snprintf(meta, sizeof meta, "%s", p->pkg); }
        text_fit(c, T_SMALL, tx, r.y + S(18) + gfx_line_h(T_BODY) + S(4), mw, meta, T->mut, false);
    }
    scroll_end(c, &sc_bk, g_bk.n * (rh + gap));
}

static void modal_bk_app(Canvas *c)
{
    BkApp *p = bk_find(U.bk_pkg);
    if (!p) { close_modal(); return; }
    bool saves = !strcmp(p->pkg, BK_SAVES), sys = !strcmp(p->pkg, BK_SYSTEM);
    char l1[200], l2[400], a[32], wt[48];
    if (p->when)
    {
        fmt_size(a, sizeof a, (double)p->bytes); when_text(wt, sizeof wt, p->when);
        snprintf(l1, sizeof l1, "Backed up %s  ·  %s%s%s", wt, a, p->ver[0] ? "  ·  version " : "", p->ver);
    }
    else { snprintf(l1, sizeof l1, "Not backed up yet"); }
    if (p->problem[0]) { snprintf(l2, sizeof l2, "Last time: %s.", p->problem); }
    else if (saves) { snprintf(l2, sizeof l2, "Save files and save states that emulators keep in shared folders on internal storage and the microSD card, found by their names. Games themselves are not copied."); }
    else if (sys) { snprintf(l2, sizeof l2, "Wi-Fi networks with their passwords, screen, sound, fan, light and button settings, AYN's button profiles, the home app, keyboard and accessibility choices. Not: accounts, Bluetooth pairings, the wallpaper."); }
    else if (p->off) { snprintf(l2, sizeof l2, "Turned off: this app is left out. Backups it already has are kept."); }
    else if (!p->installed) { snprintf(l2, sizeof l2, "This app isn't on the Thor any more. Restoring installs it again, with its data."); }
    else { snprintf(l2, sizeof l2, "The app itself, its private data, and its folders in Android/data and Android/obb."); }
    const char *labels[5]; int kinds[5], what[5]; bool en[5]; int n = 0;
#define BT(l, k, w, e) (labels[n] = (l), kinds[n] = (k), what[n] = (w), en[n++] = (e))
    if (p->when) { BT("Delete backups", B_DANGER, 3, !g_bk.running); }
    int nleft = n;
    BT("Close", B_QUIET, 0, true);
    if (p->installed) { BT(p->off ? "Turn on" : "Turn off", B_NORMAL, 4, true); BT("Back up now", p->when ? B_NORMAL : B_PRIMARY, 1, !g_bk.running); }
    if (p->when) { BT("Restore…", B_PRIMARY, 2, !g_bk.running); }
#undef BT
    float mw = S(1300) > U.w - S(60) ? U.w - S(60) : S(1300);
    float th = text_wrap(c, T_SMALL, 0, 0, mw - S(80), l2, 0, false);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(16) + gfx_line_h(T_SMALL) + S(18) + th + S(30) + modal_buttons_split_h(rect(0, 0, mw, 0), labels, n, nleft));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text_fit(c, T_SECTION, x, y, w, p->name, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(16);
    text_fit(c, T_SMALL, x, y, w, l1, T->fg, false);
    y += gfx_line_h(T_SMALL) + S(18);
    text_wrap(c, T_SMALL, x, y, w, l2, p->problem[0] ? T->warn : T->mut, true);
    int k = modal_buttons_split(c, r, "bkapp", labels, kinds, en, n, nleft);
    if (U.back) { U.back = false; close_modal(); return; }
    if (k < 0) { return; }
    switch (what[k])
    {
    case 0: close_modal(); break;
    case 1: bk_now(p->pkg); close_modal(); break;
    case 2: U.modal = M_BK_RESTORE; U.bk_older = 0; U.again = true; break;
    case 3: U.modal = M_BK_FORGET; U.again = true; break;
    case 4: bk_set_off(p->pkg, !p->off); U.again = true; break;
    }
}

static void modal_bk_restore(Canvas *c)
{
    BkApp *p = bk_find(U.bk_pkg);
    if (!p || !p->when) { close_modal(); return; }
    bool saves = !strcmp(p->pkg, BK_SAVES), sys = !strcmp(p->pkg, BK_SYSTEM);
    const char *warn = sys ? "The Thor's settings are replaced by the ones from the backup, and its Wi-Fi networks are added. What is set now is backed up first, as an older version. Restart the Thor afterwards."
                     : saves ? "Save files with the same names are replaced by the ones from the backup. The saves you have now are backed up first, as an older version. Close your emulators before you start."
                     : p->installed ? "The app closes, and its saves and data on the Thor are replaced by the backup. Anything you did in it since then is lost."
                                    : "The app is installed again, with its saves and data from the backup.";
    const char *labels[2] = { "Cancel", "Restore" };
    int kinds[2] = { B_QUIET, B_PRIMARY };
    bool en[2] = { true, !g_bk.running };
    int nv = 1 + p->nolder;
    float mw = S(1200) > U.w - S(60) ? U.w - S(60) : S(1200);
    float th = text_wrap(c, T_SMALL, 0, 0, mw - S(80), warn, 0, false), rh = S(78);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(20) + th + S(24) + nv * (rh + S(10)) + S(24) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    char t[200];
    snprintf(t, sizeof t, "Restore %s?", saves ? "the game saves" : sys ? "Wi-Fi and settings" : p->name);
    text_fit(c, T_SECTION, x, y, w, t, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(20);
    text_wrap(c, T_SMALL, x, y, w, warn, p->installed ? T->warn : T->mut, true);
    y += th + S(24);
    for (int i = 0; i < nv; i++)
    {
        long id = i ? p->older[i - 1] : 0;
        Rect b = rect(x, y, w, rh);
        uint32_t hid = hash_id("bkver", i);
        row_bg(c, b, hid);
        if (hit(hid, b, true)) { U.bk_older = id; }
        bool on = U.bk_older == id;
        if (on) { gfx_rrect_stroke(c, b, D(g_rm.radius_row + 2), S(4), T->acc); icon(c, IC_CHECK, b.x + S(44), b.y + rh / 2, S(44), T->acc); }
        char wt[48], l[120];
        when_text(wt, sizeof wt, i ? p->older[i - 1] : p->when);
        snprintf(l, sizeof l, "%s%s", wt, i ? "" : "  ·  newest");
        text_fit(c, T_BODY, b.x + S(84), b.y + (rh - gfx_line_h(T_BODY)) / 2, b.w - S(110), l, T->fg, false);
        y += rh + S(10);
    }
    int k = modal_buttons(c, r, "bkres", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; U.modal = M_BK_APP; U.again = true; }
    if (k == 1) { bk_restore(p->pkg, U.bk_older); close_modal(); }
}

static void modal_bk_all(Canvas *c)
{
    static const char *const name[2] = { "Only apps that are missing", "Everything" };
    static const char *const what[2] = { "Installs them again with their data. Nothing that is on the Thor now changes", "For a Thor that was reset: every app, the game saves, Wi-Fi and settings" };
    bool every = U.bk_older == 1;
    const char *warn = every ? "Every app in the backup closes and gets its data from the backup. Anything you did in them since then is lost. Keep the Thor charging and leave it alone until it is done, then restart it."
                             : "Keep the Thor charging and leave it alone until it is done. This can take a while.";
    const char *labels[2] = { "Cancel", "Restore" };
    int kinds[2] = { B_QUIET, every ? B_DANGER : B_PRIMARY };
    bool en[2] = { true, !g_bk.running };
    float mw = S(1300) > U.w - S(60) ? U.w - S(60) : S(1300);
    float th = text_wrap(c, T_SMALL, 0, 0, mw - S(80), warn, 0, false), rh = S(28) * 2 + gfx_line_h(T_BODY) + S(4) + gfx_line_h(T_SMALL);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(20) + 2 * (rh + S(14)) + S(10) + th + S(30) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    text_fit(c, T_SECTION, x, y, w, "Restore all backups?", T->fg, true);
    y += gfx_line_h(T_SECTION) + S(20);
    for (int i = 0; i < 2; i++)
    {
        Rect b = rect(x, y, w, rh);
        uint32_t hid = hash_id("bkall", i);
        row_bg(c, b, hid);
        if (hit(hid, b, true)) { U.bk_older = i; U.again = true; }
        if (U.bk_older == i) { gfx_rrect_stroke(c, b, D(g_rm.radius_row + 2), S(4), T->acc); icon(c, IC_CHECK, b.x + S(44), b.y + rh / 2, S(44), T->acc); }
        text_fit(c, T_BODY, b.x + S(84), b.y + S(28), b.w - S(110), name[i], T->fg, true);
        text_fit(c, T_SMALL, b.x + S(84), b.y + S(28) + gfx_line_h(T_BODY) + S(4), b.w - S(110), what[i], T->mut, false);
        y += rh + S(14);
    }
    y += S(10);
    text_wrap(c, T_SMALL, x, y, w, warn, every ? T->warn : T->mut, true);
    int k = modal_buttons(c, r, "bkallb", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; close_modal(); return; }
    if (k == 1) { bk_restore_all(!every); close_modal(); }
}

static void modal_bk_forget(Canvas *c)
{
    BkApp *p = bk_find(U.bk_pkg);
    if (!p) { close_modal(); return; }
    const char *warn = "Every backup of it on the card is deleted for good. Nothing on the Thor itself changes.";
    const char *labels[2] = { "Cancel", "Delete" };
    int kinds[2] = { B_QUIET, B_DANGER };
    bool en[2] = { true, !g_bk.running };
    float mw = S(1100) > U.w - S(60) ? U.w - S(60) : S(1100);
    float th = text_wrap(c, T_SMALL, 0, 0, mw - S(80), warn, 0, false);
    Rect r = modal_frame(c, mw, S(36) + gfx_line_h(T_SECTION) + S(20) + th + S(36) + modal_buttons_h(rect(0, 0, mw, 0), labels, 2));
    float x = r.x + S(40), y = r.y + S(36), w = r.w - S(80);
    char t[200];
    snprintf(t, sizeof t, "Delete the backups of %s?", p->name);
    text_fit(c, T_SECTION, x, y, w, t, T->fg, true);
    y += gfx_line_h(T_SECTION) + S(20);
    text_wrap(c, T_SMALL, x, y, w, warn, T->mut, true);
    int k = modal_buttons(c, r, "bkfor", labels, kinds, en, 2);
    if (k == 0 || U.back) { U.back = false; U.modal = M_BK_APP; U.again = true; }
    if (k == 1) { bk_forget(p->pkg); close_modal(); }
}

/* ------------------------------------------------------------------ input */
void ui_pointer(UiState *ui, int action, float x, float y)
{
    Up = ui;
    double t = now_s();
    U.again = true;
    if (action == P_DOWN)
    {
        U.down = true; U.dragging = false; U.px = U.sx = x; U.py = U.sy = y; U.drag_sc = NULL;
        U.focus_visible = false; U.nmove = 0;
        sc_dl.vel = sc_lib.vel = sc_dir.vel = sc_log.vel = sc_set.vel = sc_pick.vel = sc_sys.vel = sc_prev.vel = sc_undo.vel = sc_br.vel = sc_del.vel = sc_bk.vel = 0;
        return;
    }
    if (!U.down) { return; }
    float dy = y - U.py;
    U.px = x; U.py = y;
    U.move_t[U.nmove % 4] = t; U.move_y[U.nmove % 4] = y; U.nmove++;
    if (action == P_MOVE)
    {
        if (!U.dragging && (__builtin_fabsf(y - U.sy) > S(18) || __builtin_fabsf(x - U.sx) > S(30))) { U.dragging = true; }
        if (U.dragging && U.drag_sc)
        {
            Scroll *d = U.drag_sc;
            float maxo = d->content - d->view_h;
            d->off -= dy; d->follow_end = false;
            if (d->off > maxo) { d->off = maxo > 0 ? maxo : 0; }   /* never drawn past the ends */
            if (d->off < 0) { d->off = 0; }
        }
        return;
    }
    if (action == P_UP && !U.dragging) { U.tap = true; U.tx = U.sx; U.ty = U.sy; }
    if (action == P_UP && U.dragging && U.drag_sc && U.nmove >= 2)
    {
        int a = (U.nmove - 1) % 4, b = U.nmove >= 4 ? U.nmove % 4 : 0;
        double dt = U.move_t[a] - U.move_t[b];
        if (dt > 0.005 && dt < 0.3) { U.drag_sc->vel = -(float)((U.move_y[a] - U.move_y[b]) / dt); }
    }
    U.down = false; U.dragging = false;
}

static bool ui_key_locked(int key);
bool ui_key(UiState *ui, int key)
{
    Up = ui;
    pthread_mutex_lock(&E.mu);
    bool r = ui_key_locked(key);
    pthread_mutex_unlock(&E.mu);
    return r;
}

static bool ui_key_locked(int key)
{
    U.again = true;
    switch (key)
    {
    case K_UP: case K_DOWN: case K_LEFT: case K_RIGHT:
        if (!U.focus_visible) { U.focus_visible = true; U.nav = -1; } else { U.nav = key; }
        return true;
    case K_A: if (!U.focus_visible) { U.focus_visible = true; U.nav = -1; } else { U.activate = true; } return true;
    case K_B: case K_BACK:
        if (g_crash_report || U.modal != M_NONE || (U.page == PG_LIB && (U.in_folder || U.br_open))) { U.back = true; return true; }
        if (key == K_BACK) { return false; }
        if (U.page != 0) { go_page(0); }
        return true;
    case K_L1: if (U.modal == M_NONE) { go_page(k_order[(tab_of(U.page) + NPAGES - 1) % NPAGES]); } return true;
    case K_R1: if (U.modal == M_NONE) { go_page(k_order[(tab_of(U.page) + 1) % NPAGES]); } return true;
    case K_Y: if (U.modal == M_NONE && U.page == 0 && !E.prog.busy) { sort_now(); } return true;
    case K_SELECT: if (U.screens >= 2) { U.action = SA_MOVE; U.modal = M_NONE; } return true;
    }
    return false;
}

/* moves focus to the nearest focusable in the pressed direction */
static void do_nav(void)
{
    if (!U.nav || !U.nfoc) { U.nav = 0; return; }
    Focusable *cur = NULL;
    for (int i = 0; i < U.nfoc; i++) { if (U.foc[i].id == U.focus) { cur = &U.foc[i]; break; } }
    Focusable *best = NULL;
    if (!cur || U.nav == -1)
    {
        /* first visible item, top-left, preferring the content area */
        float bs = 1e18f;
        for (int i = 0; i < U.nfoc; i++)
        {
            Focusable *f = &U.foc[i];
            if (!rect_overlap(f->r, f->clip)) { continue; }
            float s = f->r.y * 3 + f->r.x - (f->r.x > U.w * 0.25f ? U.w * 2.0f : 0);
            if (s < bs) { bs = s; best = f; }
        }
    }
    else
    {
        float cx = cur->r.x + cur->r.w / 2, cy = cur->r.y + cur->r.h / 2, bs = 1e18f;
        for (int i = 0; i < U.nfoc; i++)
        {
            Focusable *f = &U.foc[i];
            if (f == cur) { continue; }
            float fx = f->r.x + f->r.w / 2, fy = f->r.y + f->r.h / 2;
            float dx = fx - cx, dy = fy - cy, along, across;
            switch (U.nav)
            {
            case K_UP: if (f->r.y + f->r.h > cur->r.y + 2) { continue; } along = -dy; across = dx; break;
            case K_DOWN: if (f->r.y < cur->r.y + cur->r.h - 2) { continue; } along = dy; across = dx; break;
            case K_LEFT: if (f->r.x + f->r.w > cur->r.x + 2) { continue; } along = -dx; across = dy; break;
            default: if (f->r.x < cur->r.x + cur->r.w - 2) { continue; } along = dx; across = dy; break;
            }
            /* overlap along the other axis counts as aligned */
            bool vert = U.nav == K_UP || U.nav == K_DOWN;
            float ov = vert ? (f->r.x < cur->r.x + cur->r.w && cur->r.x < f->r.x + f->r.w) : (f->r.y < cur->r.y + cur->r.h && cur->r.y < f->r.y + f->r.h);
            float s = along + (ov ? 0 : __builtin_fabsf(across) * 2.5f + 2000);
            if (s < bs) { bs = s; best = f; }
        }
    }
    if (best)
    {
        U.focus = best->id;
        if (best->sc)
        {
            Scroll *s = best->sc;
            float top = s->view.y + S(8), bot = s->view.y + s->view.h - S(8);
            if (best->r.y < top) { s->off -= top - best->r.y; }
            else if (best->r.y + best->r.h > bot) { s->off += best->r.y + best->r.h - bot; }
            s->vel = 0;
        }
        U.again = true;
    }
    U.nav = 0;
}

static void scroll_anim(Scroll *s, float dt)
{
    if (s->vel == 0 || U.down) { return; }
    s->off += s->vel * dt;
    /* stop at the ends here, before the frame is drawn, so a fast fling never shows a frame past the end */
    float maxo = s->content - s->view_h;
    if (maxo < 0) { maxo = 0; }
    if (s->off > maxo) { s->off = maxo; s->vel = 0; return; }
    if (s->off < 0) { s->off = 0; s->vel = 0; return; }
    float decay = __builtin_expf(-3.2f * dt);
    s->vel *= decay;
    if (__builtin_fabsf(s->vel) < 20) { s->vel = 0; }
    else { U.anim = true; }
}

void ui_debug_open(UiState *ui, int what, int arg)
{
    Up = ui;
    if (what == 1) { U.modal = M_DL_ITEM; snprintf(U.m_name, sizeof U.m_name, "%s", E.dl[arg].name); U.m_kind = E.dl[arg].kind; U.m_sys = E.dl[arg].sys; U.m_size = E.dl[arg].size; U.m_unpacked = E.dl[arg].unpacked; U.m_nparts = E.dl[arg].nparts; U.m_failed = E.dl[arg].failed; snprintf(U.m_note, sizeof U.m_note, "%s", E.dl[arg].note); snprintf(U.m_dext, sizeof U.m_dext, "%s", E.dl[arg].dext); }
    if (what == 2) { U.modal = M_PICK_SYS_DL; U.pick_all = false; }
    if (what == 3) { U.focus_visible = true; U.focus = hash_id("dl", arg); }
    if (what == 5) { U.modal = M_SCREENS; }
    if (what == 6) { U.modal = M_PREVIEW; sc_prev.off = 0; }
    if (what == 7) { U.modal = M_UNDO; sc_undo.off = 0; }
    if (what == 8) { U.page = PG_LIB; U.in_folder = false; U.br_open = true; snprintf(U.br_path, sizeof U.br_path, "%s", E.br_path); snprintf(U.br_base, sizeof U.br_base, "%s", E.br_path); U.br_sort = arg; sc_br.off = 0; }
    if (what == 9 && arg < E.nbr)
    {
        BrEntry *d = &E.br[arg];
        U.modal = M_BR_CONFIRM; snprintf(U.m_path, sizeof U.m_path, "%s/%s", E.br_path, d->name); snprintf(U.m_name, sizeof U.m_name, "%s", d->name);
        U.m_dir = d->dir; U.m_size = d->bytes; U.m_files = d->files; U.m_sized = d->sized; U.m_games = E.br_games; U.m_lib = false;
    }
    if (what >= 12 && what <= 14 && arg < g_bk.n) { U.modal = what == 12 ? M_BK_APP : what == 13 ? M_BK_RESTORE : M_BK_FORGET; U.bk_older = 0; snprintf(U.bk_pkg, sizeof U.bk_pkg, "%s", g_bk.app[arg].pkg); }
    if (what == 15 && arg < 2) { U.modal = M_BK_ALL; U.bk_older = arg; }
    if (what == 10) { U.modal = M_DELETED; sc_del.off = 0; }
    if (what == 11 && arg < E.ndir)
    {
        DirEntry *d = &E.dir[arg];
        U.modal = M_ENTRY; snprintf(U.m_name, sizeof U.m_name, "%s", d->name);
        snprintf(U.m_path, sizeof U.m_path, "%s/%s/%s", storage_base(&E.cfg, d->storage), U.folder, d->name);
        U.m_storage = d->storage; U.m_size = d->bytes; U.m_dir = d->dir; U.m_files = d->files; U.m_sized = true;
    }
    if (what == 4) { U.page = 1; U.in_folder = true; U.br_open = false; U.br_sort = 0; snprintf(U.folder, sizeof U.folder, "%s", E.dir_folder); }
}

/* ------------------------------------------------------------------ frame */
bool ui_frame(UiState *ui, Canvas *c)
{
    Up = ui;
    pthread_mutex_lock(&E.mu);
    double t = now_s();
    float dt = U.last_t > 0 ? (float)(t - U.last_t) : 0.016f;
    if (dt > 0.05f) { dt = 0.05f; }
    U.last_t = t;
    U.w = c->w; U.h = c->h;
    float mn = (float)(U.w < U.h ? U.w : U.h);
    U.u = mn / 1080.0f;
    if (U.u < 0.5f) { U.u = 0.5f; }
    if (U.u > 2.0f) { U.u = 2.0f; }
    U.wide = (float)U.w / (float)U.h >= 1.45f;
    gfx_set_scale(U.u);
    theme_use(E.cfg.theme == 2 || (E.cfg.theme == 0 && g_sys_dark), E.cfg.style == 1);
    DPX = 2.0f * U.u;
    GT.dp = DPX;
    U.anim = false;
    U.again = false;
    U.nfoc = 0;
    scroll_anim(&sc_dl, dt); scroll_anim(&sc_lib, dt); scroll_anim(&sc_dir, dt); scroll_anim(&sc_log, dt);
    scroll_anim(&sc_set, dt); scroll_anim(&sc_pick, dt); scroll_anim(&sc_sys, dt); scroll_anim(&sc_prev, dt); scroll_anim(&sc_undo, dt); scroll_anim(&sc_br, dt); scroll_anim(&sc_del, dt); scroll_anim(&sc_bk, dt);

    /* the kit's layout on both screens: a header (title, status, Screens, tabs), then one card */
    float M = D(16), th = S(116);
    Rect side = rect(M + S(8), S(14), U.w - 2 * M - S(16), th);
    Rect content = rect(M, S(14) + th + S(10), U.w - 2 * M, U.h - S(14) - th - S(10) - M);
    g_shadow_r[0] = rect(0, 0, 0, 0);
    g_shadow_r[1] = content; g_shadow_rad[1] = D(g_rm.radius_card);
    if (g_bg && (g_bgw != U.w || g_bgh != U.h)) { g_bgw = 0; }
    make_bg();
    for (int y = 0; y < U.h; y++) { memcpy(c->px + (size_t)y * c->stride, g_bg + (size_t)y * U.w, sizeof(uint32_t) * (size_t)U.w); }
    no_clip(c);
    U.input = U.modal == M_NONE;
    header(c, side);
    panel(c, content, D(g_rm.radius_card));
    if (g_crash_report) { page_crash(c, content); }
    else if (!g_has_access) { page_access(c, content); }
    else
    {
        switch (U.page)
        {
        case 0: page_sort(c, content); break;
        case 1: page_library(c, content); break;
        case 2: page_activity(c, content); break;
        case PG_BK: page_backups(c, content); break;
        default: page_settings(c, content); break;
        }
    }
    if (U.modal != M_NONE)
    {
        /* focus the modal's first item when it opens with the buttons */
        U.input = true;
        int s;
        switch (U.modal)
        {
        case M_DL_ITEM: modal_dl_item(c); break;
        case M_ENTRY: modal_entry(c); break;
        case M_CONFIRM_DELETE: modal_confirm(c, true); break;
        case M_CONFIRM_FIX: modal_confirm(c, false); break;
        case M_FOLDER: modal_folder(c); break;
        case M_SCREENS: modal_screens(c); break;
        case M_PREVIEW: modal_preview(c); break;
        case M_UNDO: modal_undo(c); break;
        case M_BR_ENTRY: modal_br_entry(c); break;
        case M_BR_CONFIRM: modal_br_confirm(c); break;
        case M_DELETED: modal_deleted(c); break;
        case M_BK_APP: modal_bk_app(c); break;
        case M_BK_RESTORE: modal_bk_restore(c); break;
        case M_BK_FORGET: modal_bk_forget(c); break;
        case M_BK_ALL: modal_bk_all(c); break;
        case M_PICK_SYS_DL:
            s = pick_system(c, "psd", "File it under…", U.m_name, U.m_dext);
            if (s == -4) { U.modal = M_DL_ITEM; U.again = true; }
            else if (s >= -1) { engine_sort_one(U.m_name, s); close_modal(); }
            break;
        case M_PICK_SYS_ENTRY:
            s = pick_system(c, "pse", "Move to which system?", U.m_name, NULL);
            if (s == -4) { U.modal = M_ENTRY; U.again = true; }
            else if (s >= -1) { engine_move_entry(U.folder, U.m_storage, U.m_name, s >= 0 ? g_systems[s].folder : "_Unsorted", storage_for(&E.cfg, E.sd_ok, s >= 0 ? g_systems[s].folder : "_Unsorted")); close_modal(); }
            break;
        }
    }
    if (U.back) { U.back = false; }
    if (U.focus_visible) { do_nav(); }
    /* a tap that hit nothing, or an A press with nothing focused, is dropped */
    U.tap = false; U.activate = false;
    if (!U.down) { U.drag_sc = NULL; }
    bool busy = E.prog.busy;
    pthread_mutex_unlock(&E.mu);
    (void)busy;
    return U.again || U.anim;
}
