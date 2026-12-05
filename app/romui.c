/* Clean UI Kit v1.0.0 - native C renderer (romui). See romui.h. */
#include "romui.h"
#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------ colour helpers */
#define A_(c) (((c) >> 24) & 0xFF)
#define R_(c) (((c) >> 16) & 0xFF)
#define G_(c) (((c) >> 8) & 0xFF)
#define B_(c) ((c) & 0xFF)
#define ARGB(a, r, g, b) ((romui_color)(((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b)))

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

romui_color romui_mix(romui_color a, romui_color b, float k)
{
    int ar = (int)R_(a), ag = (int)G_(a), ab = (int)B_(a), br = (int)R_(b), bg = (int)G_(b), bb = (int)B_(b);
    return ARGB(A_(a), (int)(ar + (br - ar) * k + 0.5f), (int)(ag + (bg - ag) * k + 0.5f), (int)(ab + (bb - ab) * k + 0.5f));
}

romui_color romui_alpha(romui_color c, int alpha) { return (c & 0x00FFFFFFu) | ((uint32_t)(alpha & 0xFF) << 24); }

/* Blend colour c (0xAARRGGBB) into one pixel with extra coverage 0..1. */
static void blend(romui_canvas *cv, int x, int y, romui_color c, float cov)
{
    if (x < cv->clip_x0 || y < cv->clip_y0 || x >= cv->clip_x1 || y >= cv->clip_y1) { return; }
    int a = (int)(A_(c) * cov + 0.5f);
    if (a <= 0) { return; }
    uint32_t *p = cv->px + (size_t)y * cv->stride + x;
    uint32_t d = *p;
#ifdef ROMUI_PIXEL_ARGB
    int dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
#else
    int dr = d & 0xFF, dg = (d >> 8) & 0xFF, db = (d >> 16) & 0xFF;
#endif
    int ia = 255 - a;
    int r = (R_(c) * a + dr * ia + 127) / 255;
    int g = (G_(c) * a + dg * ia + 127) / 255;
    int b = (B_(c) * a + db * ia + 127) / 255;
#ifdef ROMUI_PIXEL_ARGB
    *p = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
#else
    *p = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
#endif
}

/* ------------------------------------------------------------------ theme and metrics */
romui_theme romui_theme_make(int dark, romui_color accent)
{
    romui_theme t;
    memset(&t, 0, sizeof t);
    t.dark = dark;
    if (accent == 0) { accent = dark ? 0xFF0A84FF : 0xFF007AFF; }
    /* keep a custom accent readable on the background */
    float lum = (0.299f * R_(accent) + 0.587f * G_(accent) + 0.114f * B_(accent)) / 255.f;
    if (dark && lum < 0.38f) { accent = romui_mix(accent, 0xFFFFFFFF, 0.38f - lum + 0.1f); }
    if (!dark && lum > 0.62f) { accent = romui_mix(accent, 0xFF000000, lum - 0.62f + 0.1f); }
    t.acc = accent | 0xFF000000u;
    t.acc2 = romui_mix(t.acc, 0xFFFFFFFF, 0.18f);
    t.acc_deep = romui_mix(t.acc, 0xFF000000, 0.18f);
    if (dark)
    {
        t.good = 0xFF30D158; t.warn = 0xFFFF9F0A; t.bad = 0xFFFF453A;
        t.bg1 = 0xFF26262A; t.bg2 = 0xFF1C1C1F;
        t.fg = 0xFFECECEE; t.mut = 0xFF98989E;
        t.card = 0x10FFFFFF; t.card_edge = 0x18FFFFFF;
        t.line = 0x1EFFFFFF; t.hair = 0x1AFFFFFF; t.hover = 0x1AFFFFFF;
        t.btn = 0xFF56565C; t.btn_edge = 0x28FFFFFF; t.btn_hover = 0xFF626268; t.btn_press = 0xFF707076;
        t.seg_track = 0x16FFFFFF; t.seg_on = 0xFF626268; t.track = 0x22FFFFFF;
        t.field = 0xFF1E1E21; t.field_edge = 0x26FFFFFF; t.chips = 0x10FFFFFF;
    }
    else
    {
        t.good = 0xFF28B44B; t.warn = 0xFFE68C00; t.bad = 0xFFE6322D;
        t.bg1 = 0xFFF6F6F7; t.bg2 = 0xFFEAEAED;
        t.fg = 0xFF1D1D1F; t.mut = 0xFF6E6E73;
        t.card = 0x96FFFFFF; t.card_edge = 0x16000000;
        t.line = 0x1A000000; t.hair = 0x16000000; t.hover = 0x0E000000;
        t.btn = 0xFFFFFFFF; t.btn_edge = 0x28000000; t.btn_hover = 0xFFF8F8F9; t.btn_press = 0xFFE8E8EB;
        t.seg_track = 0x12000000; t.seg_on = 0xFFFFFFFF; t.track = 0x16000000;
        t.field = 0xFFFFFFFF; t.field_edge = 0x28000000; t.chips = 0x0C000000;
    }
    return t;
}

romui_metrics romui_metrics_desktop(void)
{
    romui_metrics m;
    m.radius_card = 10; m.radius_ctrl = 6; m.radius_check = 4; m.radius_row = 5;
    m.ctrl_h = 28; m.icon_btn_w = 32; m.row_h = 28; m.check = 16; m.seg_h = 28; m.bar_h = 6;
    m.pad = 16; m.gap = 8;
    m.font[ROMUI_TEXT_BODY] = 13; m.font[ROMUI_TEXT_SMALL] = 11.5f; m.font[ROMUI_TEXT_STRONG] = 13;
    m.font[ROMUI_TEXT_SECTION] = 15; m.font[ROMUI_TEXT_TITLE] = 26; m.font[ROMUI_TEXT_TINY] = 11; m.font[ROMUI_TEXT_MONO] = 12;
    return m;
}

/* Same look, sized for fingers: 44-48dp targets, larger text. */
romui_metrics romui_metrics_touch(void)
{
    romui_metrics m;
    m.radius_card = 14; m.radius_ctrl = 9; m.radius_check = 6; m.radius_row = 8;
    m.ctrl_h = 44; m.icon_btn_w = 48; m.row_h = 52; m.check = 22; m.seg_h = 36; m.bar_h = 6;
    m.pad = 16; m.gap = 10;
    m.font[ROMUI_TEXT_BODY] = 15; m.font[ROMUI_TEXT_SMALL] = 13; m.font[ROMUI_TEXT_STRONG] = 15;
    m.font[ROMUI_TEXT_SECTION] = 17; m.font[ROMUI_TEXT_TITLE] = 28; m.font[ROMUI_TEXT_TINY] = 12; m.font[ROMUI_TEXT_MONO] = 13;
    return m;
}

void romui_canvas_init(romui_canvas *cv, uint32_t *px, int w, int h, int stride, float scale,
                       const romui_theme *t, const romui_metrics *m, const romui_text_api *text)
{
    cv->px = px; cv->w = w; cv->h = h; cv->stride = stride; cv->scale = scale > 0 ? scale : 1;
    cv->t = t; cv->m = m; cv->text = text;
    romui_unclip(cv);
}

void romui_unclip(romui_canvas *cv) { cv->clip_x0 = 0; cv->clip_y0 = 0; cv->clip_x1 = cv->w; cv->clip_y1 = cv->h; }

void romui_clip(romui_canvas *cv, romui_rect r)
{
    float s = cv->scale;
    cv->clip_x0 = (int)fmaxf(0, floorf(r.x * s));
    cv->clip_y0 = (int)fmaxf(0, floorf(r.y * s));
    cv->clip_x1 = (int)fminf((float)cv->w, ceilf((r.x + r.w) * s));
    cv->clip_y1 = (int)fminf((float)cv->h, ceilf((r.y + r.h) * s));
}

romui_color romui_tone_color(const romui_theme *t, romui_tone tone)
{
    switch (tone)
    {
        case ROMUI_TONE_MUTED: return t->mut;
        case ROMUI_TONE_GOOD: return t->good;
        case ROMUI_TONE_WARN: return t->warn;
        case ROMUI_TONE_BAD: return t->bad;
        case ROMUI_TONE_ACCENT: return t->acc;
        default: return t->fg;
    }
}

/* ------------------------------------------------------------------ shapes (signed distance fields, in pixels) */
static float sd_rrect(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - hw + r, qy = fabsf(py - cy) - hh + r;
    float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}

/* ROM Tools: the app hands rounded rects to its own span renderer (same shapes, far fewer per-pixel
   distance checks); define ROMUI_EXTERNAL_RRECT and provide romui_external_rrect() to use it. */
#define ROMUI_EXTERNAL_RRECT
#ifdef ROMUI_EXTERNAL_RRECT
void romui_external_rrect(romui_canvas *cv, float x, float y, float w, float h, float r, float stroke, romui_color c);
#endif

static void rrect_px(romui_canvas *cv, float x, float y, float w, float h, float r, float stroke, romui_color c)
{
    if (w <= 0 || h <= 0 || A_(c) == 0) { return; }
#ifdef ROMUI_EXTERNAL_RRECT
    romui_external_rrect(cv, x, y, w, h, clampf(r, 0, fminf(w, h) / 2), stroke, c);
    return;
#endif
    r = clampf(r, 0, fminf(w, h) / 2);
    float cx = x + w / 2, cy = y + h / 2, hw = w / 2, hh = h / 2;
    int x0 = (int)floorf(x - 1), y0 = (int)floorf(y - 1), x1 = (int)ceilf(x + w + 1), y1 = (int)ceilf(y + h + 1);
    if (x0 < cv->clip_x0) x0 = cv->clip_x0;
    if (y0 < cv->clip_y0) y0 = cv->clip_y0;
    if (x1 > cv->clip_x1) x1 = cv->clip_x1;
    if (y1 > cv->clip_y1) y1 = cv->clip_y1;
    for (int py = y0; py < y1; py++)
    {
        for (int px = x0; px < x1; px++)
        {
            float d = sd_rrect(px + 0.5f, py + 0.5f, cx, cy, hw, hh, r);
            float cov = stroke > 0 ? clampf(stroke / 2 + 0.5f - fabsf(d + stroke / 2), 0, 1)   /* stroke sits inside the edge */
                                   : clampf(0.5f - d, 0, 1);
            if (cov > 0) { blend(cv, px, py, c, cov); }
        }
    }
}

void romui_fill_rrect(romui_canvas *cv, romui_rect r, float radius, romui_color c)
{
    float s = cv->scale;
    rrect_px(cv, r.x * s, r.y * s, r.w * s, r.h * s, radius * s, 0, c);
}

void romui_stroke_rrect(romui_canvas *cv, romui_rect r, float radius, float width, romui_color c)
{
    float s = cv->scale;
    rrect_px(cv, r.x * s, r.y * s, r.w * s, r.h * s, radius * s, fmaxf(1.0f, width * s), c);
}

void romui_fill_circle(romui_canvas *cv, float cx, float cy, float radius, romui_color c)
{
    romui_rect r = { cx - radius, cy - radius, radius * 2, radius * 2 };
    romui_fill_rrect(cv, r, radius, c);
}

/* soft shadow outside a rounded rect (does not darken the shape itself) */
static void shadow(romui_canvas *cv, romui_rect r, float radius, float blur, float dy, int alpha)
{
    if (alpha <= 0) { return; }
    float s = cv->scale;
    float x = r.x * s, y = (r.y + dy) * s, w = r.w * s, h = r.h * s, rad = radius * s, b = blur * s;
    float cx = x + w / 2, cy = y + h / 2;
    float ix = r.x * s, iy = r.y * s;
    int x0 = (int)floorf(x - b - 1), y0 = (int)floorf(y - b - 1), x1 = (int)ceilf(x + w + b + 1), y1 = (int)ceilf(y + h + b + 1);
    for (int py = y0 < cv->clip_y0 ? cv->clip_y0 : y0; py < y1 && py < cv->clip_y1; py++)
    {
        for (int px = x0 < cv->clip_x0 ? cv->clip_x0 : x0; px < x1 && px < cv->clip_x1; px++)
        {
            float d = sd_rrect(px + 0.5f, py + 0.5f, cx, cy, w / 2, h / 2, rad);
            if (d < -1) { continue; }
            float inside = clampf(0.5f - sd_rrect(px + 0.5f, py + 0.5f, ix + w / 2, iy + h / 2, w / 2, h / 2, rad), 0, 1);
            float k = 1 - clampf(d / b, 0, 1);
            k = k * k;
            if (k > 0 && inside < 1) { blend(cv, px, py, ARGB(alpha, 0, 0, 0), k * (1 - inside)); }
        }
    }
}

static float sd_segment(float px, float py, float ax, float ay, float bx, float by)
{
    float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
    float l = bax * bax + bay * bay;
    float h = l > 0 ? clampf((pax * bax + pay * bay) / l, 0, 1) : 0;
    float dx = pax - bax * h, dy = pay - bay * h;
    return sqrtf(dx * dx + dy * dy);
}

void romui_line(romui_canvas *cv, float x0, float y0, float x1, float y1, float width, romui_color c)
{
    float s = cv->scale;
    float ax = x0 * s, ay = y0 * s, bx = x1 * s, by = y1 * s, hw = fmaxf(0.5f, width * s / 2);
    int lx = (int)floorf(fminf(ax, bx) - hw - 1), ly = (int)floorf(fminf(ay, by) - hw - 1);
    int hx = (int)ceilf(fmaxf(ax, bx) + hw + 1), hy = (int)ceilf(fmaxf(ay, by) + hw + 1);
    for (int py = ly; py < hy; py++)
    {
        for (int px = lx; px < hx; px++)
        {
            float d = sd_segment(px + 0.5f, py + 0.5f, ax, ay, bx, by) - hw;
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) { blend(cv, px, py, c, cov); }
        }
    }
}

/* filled convex polygon (dp points) */
static void poly(romui_canvas *cv, const float *pts, int n, romui_color c)
{
    float s = cv->scale, lx = 1e9f, ly = 1e9f, hx = -1e9f, hy = -1e9f, area = 0;
    for (int i = 0; i < n; i++)
    {
        float x = pts[2 * i] * s, y = pts[2 * i + 1] * s;
        lx = fminf(lx, x); ly = fminf(ly, y); hx = fmaxf(hx, x); hy = fmaxf(hy, y);
        int j = (i + 1) % n;
        area += pts[2 * i] * pts[2 * j + 1] - pts[2 * j] * pts[2 * i + 1];
    }
    float sign = area > 0 ? 1.f : -1.f;
    for (int py = (int)floorf(ly - 1); py < (int)ceilf(hy + 1); py++)
    {
        for (int px = (int)floorf(lx - 1); px < (int)ceilf(hx + 1); px++)
        {
            float qx = px + 0.5f, qy = py + 0.5f, dmin = 1e9f;
            for (int i = 0; i < n; i++)
            {
                int j = (i + 1) % n;
                float ax = pts[2 * i] * s, ay = pts[2 * i + 1] * s, bx = pts[2 * j] * s, by = pts[2 * j + 1] * s;
                float ex = bx - ax, ey = by - ay, len = sqrtf(ex * ex + ey * ey);
                if (len <= 0) { continue; }
                float d = sign * ((qx - ax) * ey - (qy - ay) * ex) / len;   /* >0 outside this edge */
                d = -d;
                if (d < dmin) { dmin = d; }
            }
            float cov = clampf(0.5f + dmin, 0, 1);
            if (cov > 0) { blend(cv, px, py, c, cov); }
        }
    }
}

/* ring arc from a0 to a1 (radians, clockwise in screen space) */
static void arc(romui_canvas *cv, float cx, float cy, float r, float a0, float a1, float width, romui_color c)
{
    const int steps = 28;
    float px = cx + r * cosf(a0), py = cy + r * sinf(a0);
    for (int i = 1; i <= steps; i++)
    {
        float a = a0 + (a1 - a0) * i / steps;
        float nx = cx + r * cosf(a), ny = cy + r * sinf(a);
        romui_line(cv, px, py, nx, ny, width, c);
        px = nx; py = ny;
    }
}

void romui_icon_draw(romui_canvas *cv, romui_icon icon, float cx, float cy, float size, romui_color c)
{
    float k = size / 16.f;   /* icons are designed on a 16dp grid */
    float w = 1.5f * k;
    switch (icon)
    {
        case ROMUI_ICON_FOLDER:
        {
            float x0 = cx - 8 * k, y0 = cy - 5.5f * k, x1 = cx + 8 * k, y1 = cy + 6 * k;
            float p[] = { x0, y1, x0, y0 + k, x0 + k, y0, x0 + 5.5f * k, y0, x0 + 7.5f * k, y0 + 2.2f * k, x1 - k, y0 + 2.2f * k, x1, y0 + 3.2f * k, x1, y1 };
            for (int i = 0; i < 8; i++) { int j = (i + 1) % 8; romui_line(cv, p[2 * i], p[2 * i + 1], p[2 * j], p[2 * j + 1], w, c); }
            romui_line(cv, x0, cy - 0.8f * k, x1, cy - 0.8f * k, w, c);
            break;
        }
        case ROMUI_ICON_REFRESH:
        {
            float r = 6 * k, a0 = -1.047f;
            arc(cv, cx, cy, r, a0, a0 + 5.06f, w, c);
            float ex = cx + r * cosf(a0), ey = cy + r * sinf(a0);
            float t[] = { ex + 3.2f * k, ey - 2.6f * k, ex + 1.6f * k, ey + 3.6f * k, ex - 3.4f * k, ey - 0.8f * k };
            poly(cv, t, 3, c);
            break;
        }
        case ROMUI_ICON_EJECT:
        {
            float t[] = { cx, cy - 7 * k, cx + 7 * k, cy + 1 * k, cx - 7 * k, cy + 1 * k };
            poly(cv, t, 3, c);
            romui_rect bar = { cx - 7 * k, cy + 3.5f * k, 14 * k, 2.4f * k };
            romui_fill_rrect(cv, bar, 0.6f * k, c);
            break;
        }
        case ROMUI_ICON_CHEVRONS:
            romui_line(cv, cx - 3.2f * k, cy - 1.6f * k, cx, cy - 4.6f * k, w, c);
            romui_line(cv, cx, cy - 4.6f * k, cx + 3.2f * k, cy - 1.6f * k, w, c);
            romui_line(cv, cx - 3.2f * k, cy + 1.6f * k, cx, cy + 4.6f * k, w, c);
            romui_line(cv, cx, cy + 4.6f * k, cx + 3.2f * k, cy + 1.6f * k, w, c);
            break;
        case ROMUI_ICON_CHEVRON_RIGHT:
            romui_line(cv, cx - 2.2f * k, cy - 5 * k, cx + 2.8f * k, cy, w, c);
            romui_line(cv, cx + 2.8f * k, cy, cx - 2.2f * k, cy + 5 * k, w, c);
            break;
        case ROMUI_ICON_CHECK:
            romui_line(cv, cx - 4 * k, cy + 0.4f * k, cx - 1.1f * k, cy + 3.2f * k, 2 * k, c);
            romui_line(cv, cx - 1.1f * k, cy + 3.2f * k, cx + 4 * k, cy - 3.1f * k, 2 * k, c);
            break;
        case ROMUI_ICON_TRASH:
            romui_line(cv, cx - 6 * k, cy - 4.5f * k, cx + 6 * k, cy - 4.5f * k, w, c);
            romui_line(cv, cx - 2 * k, cy - 6.5f * k, cx + 2 * k, cy - 6.5f * k, w, c);
            romui_line(cv, cx - 4.5f * k, cy - 4.5f * k, cx - 3.6f * k, cy + 6.5f * k, w, c);
            romui_line(cv, cx + 4.5f * k, cy - 4.5f * k, cx + 3.6f * k, cy + 6.5f * k, w, c);
            romui_line(cv, cx - 3.6f * k, cy + 6.5f * k, cx + 3.6f * k, cy + 6.5f * k, w, c);
            break;
        case ROMUI_ICON_SEARCH:
            arc(cv, cx - 1.2f * k, cy - 1.2f * k, 4.6f * k, 0, 6.2832f, w, c);
            romui_line(cv, cx + 2.2f * k, cy + 2.2f * k, cx + 6 * k, cy + 6 * k, w, c);
            break;
        default: break;
    }
}

/* ------------------------------------------------------------------ text */
static int weight_of(romui_text_style st) { return (st == ROMUI_TEXT_STRONG || st == ROMUI_TEXT_SECTION || st == ROMUI_TEXT_TITLE || st == ROMUI_TEXT_TINY) ? 600 : 400; }

float romui_text_width(romui_canvas *cv, const char *s, romui_text_style st)
{
    if (!cv->text || !cv->text->measure || !s) { return 0; }
    return cv->text->measure(cv->text->user, s, cv->m->font[st] * cv->scale, weight_of(st), st == ROMUI_TEXT_MONO) / cv->scale;
}

void romui_text_draw(romui_canvas *cv, const char *s, romui_text_style st, romui_rect r, romui_align a, romui_color c)
{
    if (!cv->text || !cv->text->draw || !s || !*s) { return; }
    float w = romui_text_width(cv, s, st);
    float x = r.x;
    if (a == ROMUI_ALIGN_CENTER) { x = r.x + (r.w - w) / 2; }
    else if (a == ROMUI_ALIGN_RIGHT) { x = r.x + r.w - w; }
    if (x < r.x) { x = r.x; }
    float s_ = cv->scale;
    cv->text->draw(cv->text->user, cv, s, cv->m->font[st] * s_, weight_of(st), st == ROMUI_TEXT_MONO,
                   x * s_, (r.y + r.h / 2) * s_, (r.x + r.w - x) * s_, c);
}

/* ------------------------------------------------------------------ components */
void romui_background(romui_canvas *cv)
{
    const romui_theme *t = cv->t;
    for (int y = cv->clip_y0; y < cv->clip_y1; y++)
    {
        float k = cv->h > 1 ? (float)y / (cv->h - 1) : 0;
        romui_color c = romui_mix(t->bg1, t->bg2, k);
#ifdef ROMUI_PIXEL_ARGB
        uint32_t v = 0xFF000000u | (c & 0xFFFFFF);
#else
        uint32_t v = 0xFF000000u | ((uint32_t)B_(c) << 16) | ((uint32_t)G_(c) << 8) | R_(c);
#endif
        uint32_t *row = cv->px + (size_t)y * cv->stride;
        for (int x = cv->clip_x0; x < cv->clip_x1; x++) { row[x] = v; }
    }
}

void romui_card(romui_canvas *cv, romui_rect r, const char *title)
{
    const romui_theme *t = cv->t;
    const romui_metrics *m = cv->m;
    shadow(cv, r, m->radius_card, 4, 1, t->dark ? 60 : 22);
    romui_fill_rrect(cv, r, m->radius_card, t->card);
    romui_stroke_rrect(cv, r, m->radius_card, 1, t->card_edge);
    if (title)
    {
        float h = m->font[ROMUI_TEXT_SECTION] * 1.5f;
        romui_rect tr = { r.x + m->pad, r.y + m->pad - 4, r.w - 2 * m->pad, h };
        romui_text_draw(cv, title, ROMUI_TEXT_SECTION, tr, ROMUI_ALIGN_LEFT, t->fg);
    }
}

void romui_divider(romui_canvas *cv, float x, float y, float w)
{
    romui_rect r = { x, y, w, 1.0f / cv->scale };
    romui_fill_rrect(cv, r, 0, cv->t->hair);
}

void romui_label(romui_canvas *cv, romui_rect r, const char *s, romui_text_style st, romui_tone tone, romui_align a)
{
    romui_text_draw(cv, s, st, r, a, romui_tone_color(cv->t, tone));
}

static void button_body(romui_canvas *cv, romui_rect r, romui_button_kind kind, romui_state st, romui_color *ink)
{
    const romui_theme *t = cv->t;
    float rad = cv->m->radius_ctrl;
    romui_color fill, edge;
    if (kind == ROMUI_BTN_PRIMARY || kind == ROMUI_BTN_DANGER)
    {
        romui_color base = kind == ROMUI_BTN_PRIMARY ? t->acc : t->bad;
        fill = st == ROMUI_STATE_PRESSED ? romui_mix(base, 0xFF000000, 0.15f) : (st == ROMUI_STATE_HOVER ? romui_mix(base, 0xFFFFFFFF, 0.08f) : base);
        edge = 0x1E000000;
        *ink = 0xFFFFFFFF;
        if (st == ROMUI_STATE_DISABLED) { fill = romui_alpha(base, t->dark ? 70 : 90); *ink = 0xAAFFFFFF; }
    }
    else
    {
        fill = st == ROMUI_STATE_PRESSED ? t->btn_press : (st == ROMUI_STATE_HOVER ? t->btn_hover : t->btn);
        edge = t->btn_edge;
        *ink = t->fg;
        if (st == ROMUI_STATE_DISABLED) { fill = romui_alpha(t->btn, t->dark ? 120 : 160); *ink = romui_alpha(t->mut, 130); }
    }
    romui_rect sh = { r.x, r.y + 0.8f, r.w, r.h };
    romui_fill_rrect(cv, sh, rad, t->dark ? 0x3C000000 : 0x1A000000);   /* 1dp drop shadow */
    romui_fill_rrect(cv, r, rad, fill);
    romui_stroke_rrect(cv, r, rad, 1, edge);
    if (t->dark && kind == ROMUI_BTN_NORMAL && st != ROMUI_STATE_DISABLED)
    {
        romui_line(cv, r.x + rad, r.y + 0.6f, r.x + r.w - rad, r.y + 0.6f, 1.0f / cv->scale, 0x16FFFFFF);   /* top highlight */
    }
}

void romui_button(romui_canvas *cv, romui_rect r, const char *label, romui_button_kind kind, romui_state st)
{
    if (kind == ROMUI_BTN_LINK)
    {
        romui_text_draw(cv, label, ROMUI_TEXT_BODY, r, ROMUI_ALIGN_CENTER, st == ROMUI_STATE_DISABLED ? cv->t->mut : cv->t->acc);
        return;
    }
    romui_color ink;
    button_body(cv, r, kind, st, &ink);
    romui_text_draw(cv, label, ROMUI_TEXT_BODY, r, ROMUI_ALIGN_CENTER, ink);
}

void romui_icon_button(romui_canvas *cv, romui_rect r, romui_icon icon, romui_state st)
{
    romui_color ink;
    button_body(cv, r, ROMUI_BTN_NORMAL, st, &ink);
    romui_icon_draw(cv, icon, r.x + r.w / 2, r.y + r.h / 2, cv->m->ctrl_h * 0.55f, ink);
}

void romui_popup(romui_canvas *cv, romui_rect r, const char *value, romui_state st)
{
    romui_color ink;
    button_body(cv, r, ROMUI_BTN_NORMAL, st, &ink);
    float chip_w = cv->m->ctrl_h * 0.64f, inset = cv->m->ctrl_h * 0.14f;
    romui_rect tr = { r.x + 10, r.y, r.w - chip_w - 20, r.h };
    romui_text_draw(cv, value, ROMUI_TEXT_BODY, tr, ROMUI_ALIGN_LEFT, ink);
    romui_rect chip = { r.x + r.w - chip_w - inset, r.y + inset, chip_w, r.h - 2 * inset };
    if (st != ROMUI_STATE_DISABLED) { romui_fill_rrect(cv, chip, cv->m->radius_ctrl * 0.66f, cv->t->acc); }
    romui_icon_draw(cv, ROMUI_ICON_CHEVRONS, chip.x + chip.w / 2, chip.y + chip.h / 2, chip.h * 0.8f, st == ROMUI_STATE_DISABLED ? ink : 0xFFFFFFFF);
}

void romui_checkbox(romui_canvas *cv, romui_rect r, const char *label, int checked, romui_state st)
{
    const romui_theme *t = cv->t;
    float b = cv->m->check, rad = cv->m->radius_check;
    romui_rect box = { r.x + 1, r.y + (r.h - b) / 2, b, b };
    if (checked)
    {
        romui_fill_rrect(cv, box, rad, st == ROMUI_STATE_PRESSED ? t->acc_deep : t->acc);
        romui_icon_draw(cv, ROMUI_ICON_CHECK, box.x + b / 2, box.y + b / 2, b, 0xFFFFFFFF);
    }
    else
    {
        romui_rect sh = { box.x, box.y + 0.6f, b, b };
        romui_fill_rrect(cv, sh, rad, t->dark ? 0x32000000 : 0x12000000);
        romui_fill_rrect(cv, box, rad, st == ROMUI_STATE_PRESSED ? t->btn_press : t->btn);
        romui_stroke_rrect(cv, box, rad, 1, st == ROMUI_STATE_HOVER ? t->acc : t->btn_edge);
    }
    romui_rect tr = { r.x + b + b * 0.6f, r.y, r.w - b * 1.6f, r.h };
    romui_text_draw(cv, label, ROMUI_TEXT_BODY, tr, ROMUI_ALIGN_LEFT, st == ROMUI_STATE_DISABLED ? t->mut : t->fg);
}

void romui_switch(romui_canvas *cv, romui_rect r, const char *label, int on, romui_state st)
{
    const romui_theme *t = cv->t;
    float h = cv->m->check * 1.3f, w = h * 1.7f;
    romui_rect track = { r.x + r.w - w, r.y + (r.h - h) / 2, w, h };
    romui_fill_rrect(cv, track, h / 2, on ? (st == ROMUI_STATE_DISABLED ? romui_alpha(t->acc, 110) : t->acc) : (t->dark ? 0xFF48484E : 0xFFE3E3E7));
    float k = h - 4;
    romui_rect knob = { on ? track.x + w - k - 2 : track.x + 2, track.y + 2, k, k };
    romui_rect ks = { knob.x, knob.y + 0.8f, k, k };
    romui_fill_rrect(cv, ks, k / 2, 0x30000000);
    romui_fill_rrect(cv, knob, k / 2, 0xFFFFFFFF);
    romui_rect tr = { r.x, r.y, r.w - w - 12, r.h };
    romui_text_draw(cv, label, ROMUI_TEXT_BODY, tr, ROMUI_ALIGN_LEFT, st == ROMUI_STATE_DISABLED ? t->mut : t->fg);
}

static romui_rect seg_chip(romui_rect r, int n, int i)
{
    float w = (r.w - 4) / n;
    romui_rect c = { r.x + 2 + i * w, r.y + 2, w, r.h - 4 };
    return c;
}

void romui_segment(romui_canvas *cv, romui_rect r, const char *const *labels, int n, int selected)
{
    const romui_theme *t = cv->t;
    float rad = cv->m->radius_ctrl + 1;
    romui_fill_rrect(cv, r, rad, t->seg_track);
    for (int i = 0; i < n; i++)
    {
        romui_rect c = seg_chip(r, n, i);
        if (i == selected)
        {
            romui_rect sh = { c.x, c.y + 0.8f, c.w, c.h };
            romui_fill_rrect(cv, sh, rad - 2, t->dark ? 0x46000000 : 0x1E000000);
            romui_fill_rrect(cv, c, rad - 2, t->seg_on);
        }
        else if (i > 0 && i != selected + 1)
        {
            romui_line(cv, c.x, c.y + c.h * 0.25f, c.x, c.y + c.h * 0.75f, 1.0f / cv->scale, t->line);
        }
        romui_text_draw(cv, labels[i], i == selected ? ROMUI_TEXT_STRONG : ROMUI_TEXT_BODY, c, ROMUI_ALIGN_CENTER, t->fg);
    }
}

int romui_segment_hit(romui_rect r, int n, float x, float y)
{
    if (y < r.y || y > r.y + r.h || x < r.x || x > r.x + r.w || n <= 0) { return -1; }
    int i = (int)((x - r.x - 2) / ((r.w - 4) / n));
    return i < 0 ? 0 : (i >= n ? n - 1 : i);
}

void romui_field(romui_canvas *cv, romui_rect r, const char *text, const char *placeholder, int focused)
{
    const romui_theme *t = cv->t;
    float rad = cv->m->radius_ctrl;
    if (focused)
    {
        romui_rect ring = { r.x - 3, r.y - 3, r.w + 6, r.h + 6 };
        romui_stroke_rrect(cv, ring, rad + 3, 3.5f, romui_alpha(t->acc, 110));
    }
    romui_fill_rrect(cv, r, rad, t->field);
    romui_stroke_rrect(cv, r, rad, 1, focused ? t->acc : t->field_edge);
    romui_rect tr = { r.x + 10, r.y, r.w - 20, r.h };
    int empty = !text || !*text;
    romui_text_draw(cv, empty ? placeholder : text, ROMUI_TEXT_BODY, tr, ROMUI_ALIGN_LEFT, empty ? t->mut : t->fg);
}

void romui_pill(romui_canvas *cv, float x, float y, const char *text, romui_tone tone, romui_rect *out)
{
    const romui_theme *t = cv->t;
    int dot = tone == ROMUI_TONE_GOOD || tone == ROMUI_TONE_WARN || tone == ROMUI_TONE_BAD;
    float fs = cv->m->font[ROMUI_TEXT_SMALL];
    float h = fs * 2.1f, dw = dot ? fs : 0;
    float w = romui_text_width(cv, text, ROMUI_TEXT_SMALL) + fs * 1.75f + dw;
    romui_rect r = { x, y, w, h };
    romui_fill_rrect(cv, r, h / 2, t->chips);
    romui_stroke_rrect(cv, r, h / 2, 1, t->line);
    float tx = x + fs * 0.87f;
    if (dot) { romui_fill_circle(cv, tx + fs * 0.3f, y + h / 2, fs * 0.3f, romui_tone_color(t, tone)); tx += dw; }
    romui_rect tr = { tx, y, w - (tx - x) - 6, h };
    romui_text_draw(cv, text, ROMUI_TEXT_SMALL, tr, ROMUI_ALIGN_LEFT, (tone == ROMUI_TONE_BAD || tone == ROMUI_TONE_WARN) ? romui_tone_color(t, tone) : t->mut);
    if (out) { *out = r; }
}

void romui_badge(romui_canvas *cv, float x, float y, const char *text, romui_rect *out)
{
    const romui_theme *t = cv->t;
    float fs = cv->m->font[ROMUI_TEXT_TINY];
    float h = fs * 1.8f, w = romui_text_width(cv, text, ROMUI_TEXT_TINY) + fs * 1.45f;
    romui_rect r = { x, y, w, h };
    romui_fill_rrect(cv, r, h / 2, romui_alpha(t->acc, t->dark ? 60 : 36));
    romui_text_draw(cv, text, ROMUI_TEXT_TINY, r, ROMUI_ALIGN_CENTER, t->dark ? t->acc2 : t->acc_deep);
    if (out) { *out = r; }
}

void romui_status(romui_canvas *cv, romui_rect r, const char *text, romui_tone tone)
{
    const romui_theme *t = cv->t;
    romui_color c = romui_tone_color(t, tone);
    float d = cv->m->font[ROMUI_TEXT_BODY] * 0.92f, cy = r.y + r.h / 2;
    romui_fill_circle(cv, r.x + d / 2, cy, d / 2, romui_alpha(c, 45));
    romui_fill_circle(cv, r.x + d / 2, cy, d * 0.29f, c);
    romui_rect tr = { r.x + d * 1.6f, r.y, r.w - d * 1.6f, r.h };
    romui_text_draw(cv, text, ROMUI_TEXT_BODY, tr, ROMUI_ALIGN_LEFT, t->fg);
}

void romui_progress(romui_canvas *cv, romui_rect r, const char *label, const char *numbers, float fraction, int indeterminate, float phase, int danger)
{
    const romui_theme *t = cv->t;
    const romui_metrics *m = cv->m;
    char pct[8] = "";
    fraction = clampf(fraction, 0, 1);
    if (!indeterminate)
    {
        int p = (int)floorf(fraction * 100);
        int n = 0;
        if (p >= 100) { pct[n++] = '1'; pct[n++] = '0'; pct[n++] = '0'; }
        else { if (p >= 10) { pct[n++] = (char)('0' + p / 10); } pct[n++] = (char)('0' + p % 10); }
        pct[n++] = '%'; pct[n] = 0;
    }
    float lh = m->font[ROMUI_TEXT_STRONG] * 1.4f, pw = m->font[ROMUI_TEXT_STRONG] * 4.6f;
    romui_rect l1 = { r.x, r.y, r.w - pw - 8, lh }, l2 = { r.x + r.w - pw, r.y, pw, lh };
    romui_rect l3 = { r.x, r.y + lh, r.w, m->font[ROMUI_TEXT_SMALL] * 1.4f };
    romui_text_draw(cv, label, ROMUI_TEXT_STRONG, l1, ROMUI_ALIGN_LEFT, t->fg);
    romui_text_draw(cv, pct, ROMUI_TEXT_STRONG, l2, ROMUI_ALIGN_RIGHT, t->mut);
    romui_text_draw(cv, numbers, ROMUI_TEXT_SMALL, l3, ROMUI_ALIGN_LEFT, t->mut);
    romui_rect track = { r.x, r.y + r.h - m->bar_h, r.w, m->bar_h };
    romui_fill_rrect(cv, track, m->bar_h / 2, t->track);
    romui_rect fill = track;
    if (indeterminate)
    {
        float w = track.w * 0.3f, x = track.x - w + (track.w + w) * phase;
        float x0 = fmaxf(x, track.x), x1 = fminf(x + w, track.x + track.w);
        fill.x = x0; fill.w = x1 - x0;
    }
    else { fill.w = track.w * fraction; }
    if (fill.w >= 1) { romui_fill_rrect(cv, fill, m->bar_h / 2, danger ? t->bad : t->acc); }
}

void romui_list_frame(romui_canvas *cv, romui_rect r)
{
    romui_fill_rrect(cv, r, cv->m->radius_ctrl, cv->t->field);
    romui_stroke_rrect(cv, r, cv->m->radius_ctrl, 1, cv->t->field_edge);
    romui_rect inner = { r.x + 4, r.y + 4, r.w - 8, r.h - 8 };
    romui_clip(cv, inner);
}

void romui_list_row(romui_canvas *cv, romui_rect row, const char *const *cells, const float *widths, const romui_align *align,
                    const romui_tone *tones, int ncells, int selected)
{
    const romui_theme *t = cv->t;
    if (selected)
    {
        romui_rect sr = { row.x, row.y + 1, row.w, row.h - 2 };
        romui_fill_rrect(cv, sr, cv->m->radius_row, t->acc);
    }
    float fixed = 0;
    for (int c = 0; c < ncells; c++) { fixed += widths ? widths[c] : 0; }
    float x = row.x + 10;
    for (int c = 0; c < ncells; c++)
    {
        float w = (widths && widths[c] > 0) ? widths[c] : (row.w - 20 - fixed);
        romui_tone tone = tones ? tones[c] : (c == 0 ? ROMUI_TONE_NORMAL : ROMUI_TONE_MUTED);
        romui_color ink = selected ? (tone == ROMUI_TONE_NORMAL ? 0xFFFFFFFF : 0xD8FFFFFF) : romui_tone_color(t, tone);
        romui_rect cr = { x, row.y, w - 8, row.h };
        romui_text_draw(cv, cells[c], c == 0 ? ROMUI_TEXT_BODY : ROMUI_TEXT_SMALL, cr, align ? align[c] : ROMUI_ALIGN_LEFT, ink);
        x += w;
    }
}

void romui_scrollbar(romui_canvas *cv, romui_rect track, float content_h, float view_h, float scroll)
{
    if (content_h <= view_h || view_h <= 0) { return; }
    float h = fmaxf(24, view_h * view_h / content_h);
    float max = content_h - view_h;
    float y = track.y + (track.h - h) * clampf(scroll / max, 0, 1);
    romui_rect th = { track.x + track.w - 6, y, 5, h };
    romui_fill_rrect(cv, th, 2.5f, romui_alpha(cv->t->mut, cv->t->dark ? 90 : 70));
}
