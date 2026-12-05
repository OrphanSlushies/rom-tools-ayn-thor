/*
 * Clean UI Kit v1.0.0 - native C renderer (romui)
 *
 * The look of ROM Tools 2.x for Windows/macOS (flat cards, macOS-style controls, accent colour,
 * light and dark), for apps that draw their own pixels: an Android NativeActivity writing into an
 * ANativeWindow buffer, or any other 32-bit framebuffer.
 *
 * - C99, no dependencies, one .c file. Anti-aliased shapes (signed distance fields).
 * - All positions and sizes you pass are in dp; the canvas scale turns them into pixels.
 * - Text is drawn by YOUR font code through two callbacks (measure + draw), so the kit works
 *   with whatever font renderer the app already has (stb_truetype, FreeType, a bitmap font...).
 * - Two metric sets: romui_metrics_touch() for phones/handhelds (48dp touch targets) and
 *   romui_metrics_desktop() for mouse-driven windows (the exact desktop sizes).
 */
#ifndef ROMUI_H
#define ROMUI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pixel layout of the buffer. Android's WINDOW_FORMAT_RGBA_8888 stores bytes R,G,B,A, which is
 * 0xAABBGGRR read as a little-endian uint32 (the default). Define ROMUI_PIXEL_ARGB for 0xAARRGGBB
 * buffers (Windows DIBs, most desktop framebuffers). */

/* Colours everywhere in the API are 0xAARRGGBB. */
typedef uint32_t romui_color;

typedef struct { float x, y, w, h; } romui_rect;

typedef enum { ROMUI_TONE_NORMAL, ROMUI_TONE_MUTED, ROMUI_TONE_GOOD, ROMUI_TONE_WARN, ROMUI_TONE_BAD, ROMUI_TONE_ACCENT } romui_tone;
typedef enum { ROMUI_BTN_NORMAL, ROMUI_BTN_PRIMARY, ROMUI_BTN_DANGER, ROMUI_BTN_LINK } romui_button_kind;
typedef enum { ROMUI_STATE_NORMAL, ROMUI_STATE_HOVER, ROMUI_STATE_PRESSED, ROMUI_STATE_DISABLED } romui_state;
typedef enum { ROMUI_ICON_NONE, ROMUI_ICON_FOLDER, ROMUI_ICON_REFRESH, ROMUI_ICON_EJECT, ROMUI_ICON_CHEVRONS, ROMUI_ICON_CHECK, ROMUI_ICON_CHEVRON_RIGHT, ROMUI_ICON_TRASH, ROMUI_ICON_SEARCH } romui_icon;
typedef enum { ROMUI_TEXT_BODY, ROMUI_TEXT_SMALL, ROMUI_TEXT_STRONG, ROMUI_TEXT_SECTION, ROMUI_TEXT_TITLE, ROMUI_TEXT_TINY, ROMUI_TEXT_MONO, ROMUI_TEXT__COUNT } romui_text_style;
typedef enum { ROMUI_ALIGN_LEFT, ROMUI_ALIGN_CENTER, ROMUI_ALIGN_RIGHT } romui_align;

struct romui_canvas;

/* Your font code. Sizes are in PIXELS (already scaled). weight is 400 (regular) or 600 (semibold).
 * draw(): x is the left edge, cy the vertical centre of the line; clip text to max_w (or ellipsize). */
typedef struct {
    float (*measure)(void *user, const char *utf8, float size_px, int weight, int mono);
    void  (*draw)(void *user, struct romui_canvas *cv, const char *utf8, float size_px, int weight, int mono,
                  float x, float cy, float max_w, romui_color color);
    void *user;
} romui_text_api;

typedef struct {
    romui_color bg1, bg2;                 /* window background, top to bottom */
    romui_color fg, mut;                  /* text, secondary text */
    romui_color acc, acc2, acc_deep;      /* accent, lighter, deeper */
    romui_color card, card_edge;
    romui_color line, hair, hover;
    romui_color btn, btn_edge, btn_hover, btn_press;
    romui_color seg_track, seg_on, track;
    romui_color field, field_edge, chips;
    romui_color good, warn, bad;
    int dark;
} romui_theme;

typedef struct {
    float radius_card, radius_ctrl, radius_check, radius_row;
    float ctrl_h;       /* buttons, fields, popups */
    float icon_btn_w;   /* square-ish icon buttons */
    float row_h;        /* list rows */
    float check;        /* checkbox box size */
    float seg_h;
    float bar_h;        /* progress bar thickness */
    float pad;          /* card inner padding */
    float gap;          /* space between controls */
    float font[ROMUI_TEXT__COUNT];
} romui_metrics;

typedef struct romui_canvas {
    uint32_t *px;       /* first pixel */
    int w, h;           /* size in pixels */
    int stride;         /* pixels per row (ANativeWindow_Buffer.stride) */
    float scale;        /* pixels per dp: density_dpi / 160 (AConfiguration_getDensity) */
    int clip_x0, clip_y0, clip_x1, clip_y1;   /* pixel clip, set by romui_canvas_init / romui_clip */
    const romui_theme *t;
    const romui_metrics *m;
    const romui_text_api *text;
} romui_canvas;

/* ---- setup ---- */
romui_theme   romui_theme_make(int dark, romui_color accent);  /* accent 0 = the default blue */
romui_metrics romui_metrics_touch(void);
romui_metrics romui_metrics_desktop(void);
void romui_canvas_init(romui_canvas *cv, uint32_t *px, int w, int h, int stride, float scale,
                       const romui_theme *t, const romui_metrics *m, const romui_text_api *text);
void romui_clip(romui_canvas *cv, romui_rect r_dp);   /* restrict drawing (e.g. a scrolling list) */
void romui_unclip(romui_canvas *cv);
romui_color romui_tone_color(const romui_theme *t, romui_tone tone);
romui_color romui_mix(romui_color a, romui_color b, float k);
romui_color romui_alpha(romui_color c, int alpha);

/* ---- primitives (dp) ---- */
void romui_fill_rrect(romui_canvas *cv, romui_rect r, float radius, romui_color c);
void romui_stroke_rrect(romui_canvas *cv, romui_rect r, float radius, float width, romui_color c);
void romui_fill_circle(romui_canvas *cv, float cx, float cy, float radius, romui_color c);
void romui_line(romui_canvas *cv, float x0, float y0, float x1, float y1, float width, romui_color c);
void romui_icon_draw(romui_canvas *cv, romui_icon icon, float cx, float cy, float size, romui_color c);
float romui_text_width(romui_canvas *cv, const char *s, romui_text_style st);
void romui_text_draw(romui_canvas *cv, const char *s, romui_text_style st, romui_rect r, romui_align a, romui_color c);

/* ---- components (dp) ---- */
void romui_background(romui_canvas *cv);
void romui_card(romui_canvas *cv, romui_rect r, const char *title);          /* title may be NULL */
void romui_divider(romui_canvas *cv, float x, float y, float w);
void romui_label(romui_canvas *cv, romui_rect r, const char *s, romui_text_style st, romui_tone tone, romui_align a);
void romui_button(romui_canvas *cv, romui_rect r, const char *label, romui_button_kind kind, romui_state st);
void romui_icon_button(romui_canvas *cv, romui_rect r, romui_icon icon, romui_state st);
void romui_popup(romui_canvas *cv, romui_rect r, const char *value, romui_state st);
void romui_checkbox(romui_canvas *cv, romui_rect r, const char *label, int checked, romui_state st);
void romui_switch(romui_canvas *cv, romui_rect r, const char *label, int on, romui_state st);   /* touch-friendly alternative */
void romui_segment(romui_canvas *cv, romui_rect r, const char *const *labels, int n, int selected);
int  romui_segment_hit(romui_rect r, int n, float x, float y);                /* which segment a tap hits, or -1 */
void romui_field(romui_canvas *cv, romui_rect r, const char *text, const char *placeholder, int focused);
void romui_pill(romui_canvas *cv, float x, float y, const char *text, romui_tone tone, romui_rect *out); /* out: size used */
void romui_badge(romui_canvas *cv, float x, float y, const char *text, romui_rect *out);               /* "v2.5.0" */
void romui_status(romui_canvas *cv, romui_rect r, const char *text, romui_tone tone);
void romui_progress(romui_canvas *cv, romui_rect r, const char *label, const char *numbers, float fraction, int indeterminate, float phase, int danger);
void romui_list_frame(romui_canvas *cv, romui_rect r);                       /* call, then rows, then romui_unclip */
void romui_list_row(romui_canvas *cv, romui_rect row, const char *const *cells, const float *widths, const romui_align *align,
                    const romui_tone *tones, int ncells, int selected);       /* width 0 = flexible column */
void romui_scrollbar(romui_canvas *cv, romui_rect track, float content_h, float view_h, float scroll);

#ifdef __cplusplus
}
#endif
#endif
