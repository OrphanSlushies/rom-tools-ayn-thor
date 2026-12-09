#include "gfx.h"

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float fabsf_(float v) { return v < 0 ? -v : v; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline int ifloor(float v) { int i = (int)v; return (v < i) ? i - 1 : i; }
static inline int iceil(float v) { int i = (int)v; return (v > i) ? i + 1 : i; }

static inline int div255(int v) { v += 128; return (v + (v >> 8)) >> 8; }

static inline void blend(uint32_t *d, uint32_t argb, int cov)
{
    int a = div255((int)(argb >> 24) * cov);
    if (a <= 0) { return; }
    int r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
    if (a >= 255) { *d = 0xff000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r; return; }
    uint32_t v = *d;
    int ia = 255 - a;
    int dr = div255((int)(v & 255) * ia + r * a);
    int dg = div255((int)((v >> 8) & 255) * ia + g * a);
    int db = div255((int)((v >> 16) & 255) * ia + b * a);
    *d = 0xff000000u | ((uint32_t)db << 16) | ((uint32_t)dg << 8) | (uint32_t)dr;
}

/* a run of pixels with one colour and full coverage */
static inline void blend_span(uint32_t *p, int n, uint32_t argb)
{
    int a = (int)(argb >> 24);
    if (a <= 0) { return; }
    int r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
    if (a >= 255) { uint32_t px = 0xff000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r; for (int i = 0; i < n; i++) { p[i] = px; } return; }
    int ia = 255 - a, ra = r * a, ga = g * a, ba = b * a;
    for (int i = 0; i < n; i++)
    {
        uint32_t v = p[i];
        int dr = div255((int)(v & 255) * ia + ra);
        int dg = div255((int)((v >> 8) & 255) * ia + ga);
        int db = div255((int)((v >> 16) & 255) * ia + ba);
        p[i] = 0xff000000u | ((uint32_t)db << 16) | ((uint32_t)dg << 8) | (uint32_t)dr;
    }
}

static inline uint32_t lerp_c(uint32_t a, uint32_t b, float t)
{
    if (a == b) { return a; }
    uint32_t o = 0;
    for (int s = 0; s < 32; s += 8)
    {
        float ca = (float)((a >> s) & 255), cb = (float)((b >> s) & 255);
        o |= ((uint32_t)(ca + (cb - ca) * t + 0.5f) & 255) << s;
    }
    return o;
}

void gfx_noclip(Canvas *c) { c->cx0 = 0; c->cy0 = 0; c->cx1 = c->w; c->cy1 = c->h; }

void gfx_clip(Canvas *c, Rect r)
{
    int x0 = ifloor(r.x), y0 = ifloor(r.y), x1 = iceil(r.x + r.w), y1 = iceil(r.y + r.h);
    if (x0 > c->cx0) { c->cx0 = x0; }
    if (y0 > c->cy0) { c->cy0 = y0; }
    if (x1 < c->cx1) { c->cx1 = x1; }
    if (y1 < c->cy1) { c->cy1 = y1; }
    if (c->cx1 < c->cx0) { c->cx1 = c->cx0; }
    if (c->cy1 < c->cy0) { c->cy1 = c->cy0; }
}

static bool bbox(Canvas *c, float x, float y, float w, float h, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = ifloor(x); *y0 = ifloor(y); *x1 = iceil(x + w); *y1 = iceil(y + h);
    if (*x0 < c->cx0) { *x0 = c->cx0; }
    if (*y0 < c->cy0) { *y0 = c->cy0; }
    if (*x1 > c->cx1) { *x1 = c->cx1; }
    if (*y1 > c->cy1) { *y1 = c->cy1; }
    return *x0 < *x1 && *y0 < *y1;
}

void gfx_fill(Canvas *c, Rect r, uint32_t argb)
{
    int x0, y0, x1, y1;
    if (!bbox(c, r.x, r.y, r.w, r.h, &x0, &y0, &x1, &y1)) { return; }
    for (int y = y0; y < y1; y++)
    {
        blend_span(c->px + (size_t)y * c->stride + x0, x1 - x0, argb);
    }
}

static inline float sd_rrect(float px, float py, float cx, float cy, float hx, float hy, float rad)
{
    float qx = fabsf_(px - cx) - (hx - rad), qy = fabsf_(py - cy) - (hy - rad);
    float ox = maxf(qx, 0), oy = maxf(qy, 0);
    return __builtin_sqrtf(ox * ox + oy * oy) + minf(maxf(qx, qy), 0) - rad;
}

static void rrect_core(Canvas *c, Rect r, float rad, uint32_t top, uint32_t bottom, float sw)
{
    if (r.w <= 0 || r.h <= 0) { return; }
    float hx = r.w * 0.5f, hy = r.h * 0.5f, cx = r.x + hx, cy = r.y + hy;
    rad = clampf(rad, 0, minf(hx, hy));
    int x0, y0, x1, y1;
    if (!bbox(c, r.x - 1, r.y - 1, r.w + 2, r.h + 2, &x0, &y0, &x1, &y1)) { return; }
    for (int y = y0; y < y1; y++)
    {
        float py = y + 0.5f;
        uint32_t col = (top == bottom) ? top : lerp_c(top, bottom, clampf((py - r.y) / r.h, 0, 1));
        uint32_t *p = c->px + (size_t)y * c->stride;
        float band = fabsf_(py - cy) - (hy - rad);      /* > 0: inside a corner band */
        float vy = minf(py - r.y, r.y + r.h - py);      /* distance to top/bottom edge */
        if (band <= 0 && (sw <= 0 || vy > sw + 1.0f))
        {
            /* straight section: only the left and right edges need anti-aliasing */
            float vc = clampf(vy + 0.5f, 0, 1);
            for (int x = x0; x < x1; x++)
            {
                float px = x + 0.5f;
                float hd = minf(px - r.x, r.x + r.w - px);
                float cov;
                if (sw <= 0) { cov = minf(clampf(hd + 0.5f, 0, 1), vc); }
                else
                {
                    if (hd > sw + 1.0f) { int j = (int)(r.x + r.w - sw - 2.0f); if (j > x) { x = j; } continue; }
                    cov = clampf(hd + 0.5f, 0, 1) - clampf(hd - sw + 0.5f, 0, 1);
                }
                if (cov >= 0.999f && sw <= 0)
                {
                    /* run of fully covered pixels */
                    int end = (int)(r.x + r.w - 1.0f);
                    if (end > x1) { end = x1; }
                    if (vc >= 0.999f && end > x + 1)
                    {
                        blend_span(p + x, end - x, col);
                        x = end - 1;
                        continue;
                    }
                }
                if (cov > 0) { blend(p + x, col, (int)(cov * 255 + 0.5f)); }
            }
            continue;
        }
        /* corner band: exact distance only near the corners; the middle has the same coverage */
        int ml = (int)(r.x + rad) + 1, mr = (int)(r.x + r.w - rad) - 1;
        if (ml < x0) { ml = x0; }
        if (mr > x1) { mr = x1; }
        for (int x = x0; x < x1; x++)
        {
            if (x == ml && mr > ml)
            {
                float cov = clampf(vy + 0.5f, 0, 1);
                if (sw > 0) { cov -= clampf(vy - sw + 0.5f, 0, 1); }
                if (cov > 0)
                {
                    uint32_t cc = (col & 0xffffff) | ((uint32_t)(((col >> 24) * (unsigned)(cov * 255 + 0.5f)) / 255) << 24);
                    blend_span(p + ml, mr - ml, cc);
                }
                x = mr - 1;
                continue;
            }
            float d = sd_rrect(x + 0.5f, py, cx, cy, hx, hy, rad);
            float cov = clampf(0.5f - d, 0, 1);
            if (sw > 0) { cov -= clampf(0.5f - (d + sw), 0, 1); }
            if (cov > 0) { blend(p + x, col, (int)(cov * 255 + 0.5f)); }
        }
    }
}

void gfx_rrect(Canvas *c, Rect r, float rad, uint32_t top, uint32_t bottom) { rrect_core(c, r, rad, top, bottom, 0); }
void gfx_rrect_stroke(Canvas *c, Rect r, float rad, float width, uint32_t argb) { rrect_core(c, r, rad, argb, argb, width); }
void gfx_circle(Canvas *c, float cx, float cy, float rad, uint32_t argb) { rrect_core(c, rect(cx - rad, cy - rad, rad * 2, rad * 2), rad, argb, argb, 0); }

/* frosted glass: blurs what's already drawn inside r (the kit's backdrop-filter: blur()). Works on a
   copy shrunk 4x, box-blurred three times (close to a Gaussian), then stretched back with bilinear
   filtering, so even a dialog-sized area costs only a few milliseconds. */
void gfx_blur(Canvas *c, Rect r, float radius)
{
    int x0, y0, x1, y1;
    if (!bbox(c, r.x, r.y, r.w, r.h, &x0, &y0, &x1, &y1)) { return; }
    const int F = 4;
    int w = (x1 - x0 + F - 1) / F, h = (y1 - y0 + F - 1) / F;
    if (w < 2 || h < 2) { return; }
    float *a = malloc(sizeof(float) * 3 * (size_t)w * (size_t)h), *b = malloc(sizeof(float) * 3 * (size_t)w * (size_t)h);
    if (!a || !b) { free(a); free(b); return; }
    for (int j = 0; j < h; j++)
    {
        for (int i = 0; i < w; i++)
        {
            float s0 = 0, s1 = 0, s2 = 0; int n = 0;
            for (int yy = y0 + j * F; yy < y0 + j * F + F && yy < y1; yy++)
            {
                const uint32_t *p = c->px + (size_t)yy * c->stride;
                for (int xx = x0 + i * F; xx < x0 + i * F + F && xx < x1; xx++) { uint32_t v = p[xx]; s0 += v & 255; s1 += (v >> 8) & 255; s2 += (v >> 16) & 255; n++; }
            }
            float *o = a + 3 * ((size_t)j * w + i);
            o[0] = s0 / n; o[1] = s1 / n; o[2] = s2 / n;
        }
    }
    int k = (int)(radius / F / 3.0f + 0.5f);   /* three passes of a box this wide add up to the radius */
    if (k < 1) { k = 1; }
    for (int pass = 0; pass < 3; pass++)
    {
        for (int dir = 0; dir < 2; dir++)
        {
            int len = dir ? h : w, lines = dir ? w : h;
            for (int l = 0; l < lines; l++)
            {
                for (int ch = 0; ch < 3; ch++)
                {
                    float sum = 0; int n = 0;
                    #define AT(buf, t) (buf)[3 * (dir ? ((size_t)(t) * w + l) : ((size_t)l * w + (t))) + ch]
                    for (int t = 0; t < k && t < len; t++) { sum += AT(a, t); n++; }
                    for (int t = 0; t < len; t++)
                    {
                        if (t + k < len) { sum += AT(a, t + k); n++; }
                        if (t - k - 1 >= 0) { sum -= AT(a, t - k - 1); n--; }
                        AT(b, t) = sum / n;
                    }
                    #undef AT
                }
            }
            float *tmp = a; a = b; b = tmp;
        }
    }
    for (int yy = y0; yy < y1; yy++)
    {
        float fy = clampf((yy - y0 + 0.5f) / F - 0.5f, 0, (float)(h - 1));
        int j0 = (int)fy, j1 = j0 + 1 < h ? j0 + 1 : j0;
        float ty = fy - j0;
        uint32_t *p = c->px + (size_t)yy * c->stride;
        for (int xx = x0; xx < x1; xx++)
        {
            float fx = clampf((xx - x0 + 0.5f) / F - 0.5f, 0, (float)(w - 1));
            int i0 = (int)fx, i1 = i0 + 1 < w ? i0 + 1 : i0;
            float tx = fx - i0;
            const float *q00 = a + 3 * ((size_t)j0 * w + i0), *q01 = a + 3 * ((size_t)j0 * w + i1);
            const float *q10 = a + 3 * ((size_t)j1 * w + i0), *q11 = a + 3 * ((size_t)j1 * w + i1);
            uint32_t o = 0xff000000u;
            for (int ch = 0; ch < 3; ch++)
            {
                float top = q00[ch] + (q01[ch] - q00[ch]) * tx, bot = q10[ch] + (q11[ch] - q10[ch]) * tx;
                o |= ((uint32_t)(top + (bot - top) * ty + 0.5f) & 255) << (8 * ch);
            }
            p[xx] = o;
        }
    }
    free(a); free(b);
}

/* a filled rounded rect with a left-to-right gradient (Glass: primary buttons, progress fills, badges) */
void gfx_rrect_h(Canvas *c, Rect r, float rad, uint32_t left, uint32_t right)
{
    if (left == right) { rrect_core(c, r, rad, left, left, 0); return; }
    if (r.w <= 0 || r.h <= 0) { return; }
    float hx = r.w * 0.5f, hy = r.h * 0.5f, cx = r.x + hx, cy = r.y + hy;
    rad = clampf(rad, 0, minf(hx, hy));
    int x0, y0, x1, y1;
    if (!bbox(c, r.x - 1, r.y - 1, r.w + 2, r.h + 2, &x0, &y0, &x1, &y1)) { return; }
    for (int y = y0; y < y1; y++)
    {
        float py = y + 0.5f;
        uint32_t *p = c->px + (size_t)y * c->stride;
        for (int x = x0; x < x1; x++)
        {
            float px = x + 0.5f;
            float cov = clampf(0.5f - sd_rrect(px, py, cx, cy, hx, hy, rad), 0, 1);
            if (cov > 0) { blend(p + x, lerp_c(left, right, clampf((px - r.x) / r.w, 0, 1)), (int)(cov * 255 + 0.5f)); }
        }
    }
}

void gfx_shadow(Canvas *c, Rect r, float rad, float blur, float dy, uint32_t argb)
{
    float hx = r.w * 0.5f, hy = r.h * 0.5f, cx = r.x + hx, cy = r.y + hy + dy;
    rad = clampf(rad, 0, minf(hx, hy));
    int x0, y0, x1, y1;
    if (!bbox(c, r.x - blur, r.y + dy - blur, r.w + 2 * blur, r.h + 2 * blur, &x0, &y0, &x1, &y1)) { return; }
    for (int y = y0; y < y1; y++)
    {
        uint32_t *p = c->px + (size_t)y * c->stride;
        float py = y + 0.5f;
        for (int x = x0; x < x1; x++)
        {
            float d = sd_rrect(x + 0.5f, py, cx, cy, hx, hy, rad);
            if (d < 0)
            {
                /* inside the (offset) shadow shape: full shadow where the box itself doesn't cover it,
                   so there is no light gap between the box's edge and its shadow */
                float d0 = sd_rrect(x + 0.5f, py, cx, cy - dy, hx, hy, rad);
                if (d0 < 0) { float m = -d < -d0 ? -d : -d0; int skip = (int)m - 1; if (skip > 0) { x += skip; } continue; }
                blend(p + x, argb, d0 < 1 ? (int)(d0 * 255) : 255);
                continue;
            }
            float f = 1.0f - d / blur;
            if (f <= 0) { continue; }
            /* never under the box itself: the shadow is offset down, so its soft edge would otherwise
               show through a see-through box as a dark band along the top */
            float d0 = sd_rrect(x + 0.5f, py, cx, cy - dy, hx, hy, rad);
            if (d0 < 0) { continue; }
            int a8 = (int)(f * f * 255);
            if (d0 < 1) { a8 = (int)(a8 * d0); }
            blend(p + x, argb, a8);
        }
    }
}

void gfx_line(Canvas *c, float ax, float ay, float bx, float by, float width, uint32_t argb)
{
    float hw = width * 0.5f;
    float minx = minf(ax, bx) - hw - 1, miny = minf(ay, by) - hw - 1;
    float maxx = maxf(ax, bx) + hw + 1, maxy = maxf(ay, by) + hw + 1;
    int x0, y0, x1, y1;
    if (!bbox(c, minx, miny, maxx - minx, maxy - miny, &x0, &y0, &x1, &y1)) { return; }
    float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    for (int y = y0; y < y1; y++)
    {
        uint32_t *p = c->px + (size_t)y * c->stride;
        for (int x = x0; x < x1; x++)
        {
            float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float t = len2 > 0 ? clampf((px * dx + py * dy) / len2, 0, 1) : 0;
            float ex = px - dx * t, ey = py - dy * t;
            float d = __builtin_sqrtf(ex * ex + ey * ey) - hw;
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) { blend(p + x, argb, (int)(cov * 255 + 0.5f)); }
        }
    }
}

/* ------------------------------------------------------------------ text */
/* the Clean UI Kit's touch type scale at 2 px per dp: tiny 12dp, small 13, body 15, strong 15 semibold,
   section 17, title 28 */
static const int k_nominal[T_COUNT] = { 24, 26, 30, 30, 34, 56, 64 };
static const int k_semi[T_COUNT] = { 1, 0, 0, 1, 1, 1, 1 };
#define EXTRA_STYLES 24
static const Font *g_style[T_COUNT + EXTRA_STYLES];   /* fixed styles, then sizes asked for by pixel size */
static int g_nextra;

void gfx_set_scale(float u)
{
    g_nextra = 0;
    for (int s = 0; s < T_COUNT; s++)
    {
        float want = k_nominal[s] * u;
        const Font *best = 0;
        float bd = 1e9f;
        for (int i = 0; i < g_font_count; i++)
        {
            if (g_fonts[i].semi != k_semi[s]) { continue; }
            float d = fabsf_(g_fonts[i].size - want);
            if (d < bd) { bd = d; best = &g_fonts[i]; }
        }
        g_style[s] = best;
    }
}

const Font *gfx_font(int style) { if (!g_style[0]) { gfx_set_scale(1); } return g_style[style]; }

/* a style for an exact pixel size (the kit's text callbacks): the closest baked size of that weight */
int gfx_style_px(float size_px, bool semi)
{
    if (!g_style[0]) { gfx_set_scale(1); }
    const Font *best = 0;
    float bd = 1e9f;
    for (int i = 0; i < g_font_count; i++)
    {
        if (g_fonts[i].semi != (semi ? 1 : 0)) { continue; }
        float d = fabsf_(g_fonts[i].size - size_px);
        if (d < bd) { bd = d; best = &g_fonts[i]; }
    }
    for (int i = 0; i < T_COUNT + g_nextra; i++) { if (g_style[i] == best) { return i; } }
    if (g_nextra >= EXTRA_STYLES) { return semi ? T_STRONG : T_BODY; }
    g_style[T_COUNT + g_nextra] = best;
    return T_COUNT + g_nextra++;
}
float gfx_line_h(int style) { const Font *f = gfx_font(style); return (float)(f->asc + f->desc); }

static int utf8_next(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    int c = s[0];
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xe0) == 0xc0 && (s[1] & 0xc0) == 0x80) { *ps += 2; return ((c & 0x1f) << 6) | (s[1] & 0x3f); }
    if ((c & 0xf0) == 0xe0 && (s[1] & 0xc0) == 0x80 && (s[2] & 0xc0) == 0x80) { *ps += 3; return ((c & 0x0f) << 12) | ((s[1] & 0x3f) << 6) | (s[2] & 0x3f); }
    if ((c & 0xf8) == 0xf0 && (s[1] & 0xc0) == 0x80 && (s[2] & 0xc0) == 0x80 && (s[3] & 0xc0) == 0x80)
    { *ps += 4; return ((c & 0x07) << 18) | ((s[1] & 0x3f) << 12) | ((s[2] & 0x3f) << 6) | (s[3] & 0x3f); }
    *ps += 1;
    return 0xfffd;
}

static const Glyph *glyph(const Font *f, int cp)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi)
    {
        int mid = (lo + hi) >> 1;
        if (f->g[mid].cp == cp) { return &f->g[mid]; }
        if (f->g[mid].cp < cp) { lo = mid + 1; } else { hi = mid - 1; }
    }
    if (cp == '?') { return &f->g[0]; }
    return glyph(f, '?');
}

float gfx_text_w(int style, const char *s)
{
    const Font *f = gfx_font(style);
    int w = 0;
    while (*s) { w += glyph(f, utf8_next(&s))->adv; }
    return w / 64.0f;
}

float gfx_text(Canvas *c, int style, float x, float y, const char *s, uint32_t argb)
{
    const Font *f = gfx_font(style);
    int pen = (int)(x * 64), base = (int)(y + 0.5f) + f->asc;
    while (*s)
    {
        const Glyph *g = glyph(f, utf8_next(&s));
        int gx = (pen + 32) / 64 + g->x0, gy = base + g->y0;
        pen += g->adv;
        if (!g->w) { continue; }
        if (gx >= c->cx1 || gy >= c->cy1 || gx + g->w <= c->cx0 || gy + g->h <= c->cy0) { continue; }
        for (int j = 0; j < g->h; j++)
        {
            int yy = gy + j;
            if (yy < c->cy0 || yy >= c->cy1) { continue; }
            const unsigned char *src = f->px + g->off + j * g->w;
            uint32_t *p = c->px + (size_t)yy * c->stride;
            for (int i = 0; i < g->w; i++)
            {
                int xx = gx + i;
                if (src[i] && xx >= c->cx0 && xx < c->cx1) { blend(p + xx, argb, src[i]); }
            }
        }
    }
    return pen / 64.0f - x;
}

const char *gfx_fit(int style, const char *s, float maxw, bool middle, char *buf, size_t cap)
{
    if (gfx_text_w(style, s) <= maxw) { return s; }
    const Font *f = gfx_font(style);
    const char *ell = "\xE2\x80\xA6";
    int budget = (int)(maxw * 64) - glyph(f, 0x2026)->adv;
    if (budget < 0) { budget = 0; }
    size_t n = strlen(s);
    if (cap < 8) { return ""; }
    if (!middle)
    {
        const char *p = s;
        int w = 0;
        while (*p)
        {
            const char *q = p;
            int a = glyph(f, utf8_next(&q))->adv;
            if (w + a > budget) { break; }
            w += a; p = q;
        }
        size_t k = (size_t)(p - s);
        if (k > cap - 4) { k = cap - 4; }
        memcpy(buf, s, k); memcpy(buf + k, ell, 4);
        return buf;
    }
    /* middle: keep the start and the end (paths and long names keep their tail) */
    int half = budget / 2;
    const char *p = s; int w = 0;
    while (*p) { const char *q = p; int a = glyph(f, utf8_next(&q))->adv; if (w + a > half) { break; } w += a; p = q; }
    size_t head = (size_t)(p - s);
    int left = budget - w;
    size_t tail = n;
    int tw = 0;
    while (tail > head)
    {
        size_t t = tail - 1;
        while (t > head && (((unsigned char)s[t]) & 0xc0) == 0x80) { t--; }
        const char *q = s + t;
        int a = glyph(f, utf8_next(&q))->adv;
        if (tw + a > left) { break; }
        tw += a; tail = t;
    }
    size_t tl = n - tail;
    if (head + tl + 4 > cap) { return ""; }
    memcpy(buf, s, head); memcpy(buf + head, ell, 3); memcpy(buf + head + 3, s + tail, tl); buf[head + 3 + tl] = 0;
    return buf;
}
