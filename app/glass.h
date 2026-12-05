/* glass: the Glass UI Kit v1.0.0 look (from Watch Later & Playlist Manager 1.3.1), drawn natively.
   A C port of the kit's glass-ui.css: the colour-field page background, translucent panels with a top
   sheen and a light border, pill-shaped glass buttons, gradient primary/danger buttons, the chip tab
   switcher, glowing gradient progress bars and the gradient version badge. All sizes are in pixels;
   `dp` in the theme is the pixel size of one design unit (CSS px). */
#pragma once
#include "gfx.h"

typedef struct {
    bool dark;
    float dp;
    uint32_t fg, mut, line, hair, glass, glass2, hover, acc, acc2, sel, sheen, box;
    uint32_t good, warn, bad;
    uint32_t panel_top, panel_bottom, dialog, chips_track, track;
} GlassTheme;

enum { GL_NORMAL, GL_PRIMARY, GL_DANGER };            /* button kinds */
enum { GL_ST_NORMAL, GL_ST_PRESSED, GL_ST_DISABLED };  /* control states */
enum { GL_TONE_NORMAL, GL_TONE_GOOD, GL_TONE_WARN, GL_TONE_BAD, GL_TONE_ACCENT };

GlassTheme glass_theme(bool dark, float dp);
void glass_background(Canvas *c, const GlassTheme *t);                   /* the four colour fields (.gl-bg) */
void glass_sheen(Canvas *c, Rect r, float rad, uint32_t col);            /* inset 0 1px 0 highlight along the top edge */
void glass_panel(Canvas *c, const GlassTheme *t, Rect r, float rad);     /* .panel */
void glass_card(Canvas *c, const GlassTheme *t, Rect r, float rad, bool hot);   /* aside / main / .card / rows */
void glass_dialog(Canvas *c, const GlassTheme *t, Rect r, float rad);    /* .dialog */
void glass_button(Canvas *c, const GlassTheme *t, Rect r, int kind, int state);  /* body only; the caller draws the label */
uint32_t glass_button_ink(const GlassTheme *t, int kind, int state);
void glass_switch(Canvas *c, const GlassTheme *t, Rect track, bool on, bool pressed);
void glass_segment(Canvas *c, const GlassTheme *t, Rect r, const char *const *labels, int n, int selected);   /* .chips */
float glass_pill_w(const char *label, int tone);
void glass_pill(Canvas *c, const GlassTheme *t, float x, float cy, const char *label, int tone);
float glass_badge_w(const char *label);
void glass_badge(Canvas *c, const GlassTheme *t, float x, float cy, const char *label);   /* .ver */
void glass_bar(Canvas *c, const GlassTheme *t, Rect track, double frac, bool danger, bool indeterminate, float phase);
void glass_progress(Canvas *c, const GlassTheme *t, Rect r, float bar_h, const char *label, const char *numbers,
                    float frac, bool indeterminate, float phase, bool danger);   /* .progress */
