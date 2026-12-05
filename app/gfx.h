/* gfx: software renderer for the Glass look. Pixels are RGBX_8888 (R in the low byte). */
#pragma once
#include "plat.h"
#include "font.h"

typedef struct { float x, y, w, h; } Rect;
typedef struct {
    uint32_t *px; int w, h, stride;          /* stride in pixels */
    int cx0, cy0, cx1, cy1;                  /* clip */
} Canvas;

enum { T_TINY, T_SMALL, T_BODY, T_STRONG, T_SECTION, T_TITLE, T_HUGE, T_COUNT };

void gfx_set_scale(float u);               /* picks font sizes for a UI scale (1.0 = 1080 px tall) */
void gfx_clip(Canvas *c, Rect r);           /* intersects */
void gfx_noclip(Canvas *c);
void gfx_fill(Canvas *c, Rect r, uint32_t argb);
void gfx_rrect(Canvas *c, Rect r, float rad, uint32_t top, uint32_t bottom);          /* vertical gradient */
void gfx_blur(Canvas *c, Rect r, float radius);                                        /* frosted glass: blurs what is drawn there */
void gfx_rrect_h(Canvas *c, Rect r, float rad, uint32_t left, uint32_t right);             /* horizontal gradient */
void gfx_rrect_stroke(Canvas *c, Rect r, float rad, float width, uint32_t argb);
void gfx_shadow(Canvas *c, Rect r, float rad, float blur, float dy, uint32_t argb);
void gfx_line(Canvas *c, float x0, float y0, float x1, float y1, float width, uint32_t argb);
void gfx_circle(Canvas *c, float cx, float cy, float rad, uint32_t argb);

const Font *gfx_font(int style);
float gfx_text_w(int style, const char *s);
float gfx_text(Canvas *c, int style, float x, float y, const char *s, uint32_t argb);   /* y = top of line box */
float gfx_line_h(int style);
int gfx_style_px(float size_px, bool semi);   /* style id for an exact pixel size (closest baked font) */
/* Fits s into maxw (adds an ellipsis at the end, or in the middle when middle is set). */
const char *gfx_fit(int style, const char *s, float maxw, bool middle, char *buf, size_t cap);

static inline uint32_t argb_a(uint32_t c, int a) { return (c & 0xffffff) | ((uint32_t)((((c >> 24) & 255) * a) / 255) << 24); }
static inline Rect rect(float x, float y, float w, float h) { Rect r = { x, y, w, h }; return r; }
static inline Rect inset(Rect r, float d) { Rect o = { r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d }; return o; }
static inline bool in_rect(Rect r, float x, float y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
