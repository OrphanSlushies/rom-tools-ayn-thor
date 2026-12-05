/* glass.c: the Glass UI Kit look, drawn natively (see glass.h). Values are the kit's (glass-ui.css,
   page-mode.css); CSS px are design units here (t->dp pixels each). */
#include "glass.h"

#define A(c, a) (((uint32_t)(a) << 24) | ((c) & 0xffffffu))
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }
/* scales a colour's alpha: the kit's opacity: .4 on disabled controls */
static uint32_t fade(uint32_t c, float k) { return A(c, (uint32_t)(((c >> 24) & 255) * k + 0.5f)); }

GlassTheme glass_theme(bool dark, float dp)
{
    GlassTheme t;
    memset(&t, 0, sizeof t);
    t.dark = dark; t.dp = dp;
    if (!dark)
    {
        t.fg = 0xff111111; t.mut = A(0x14141e, 158); t.line = A(0xffffff, 140); t.hair = A(0x000000, 20);
        t.glass = A(0xffffff, 107); t.glass2 = A(0xffffff, 158); t.hover = A(0xffffff, 140);
        t.acc = 0xff0a72e8; t.acc2 = 0xff5aa9ff; t.sel = A(0x0a72e8, 41); t.sheen = A(0xffffff, 191); t.box = A(0x000000, 61);
        t.panel_top = A(0xffffff, 158); t.panel_bottom = A(0xebf0ff, 107);
        t.dialog = A(0xffffff, 209); t.chips_track = A(0x000000, 15); t.track = A(0x000000, 26);
        t.good = 0xff1a9e4b; t.warn = 0xffd97a00; t.bad = 0xffe0261b;
    }
    else
    {
        t.fg = 0xfff3f3f5; t.mut = A(0xebebf5, 153); t.line = A(0xffffff, 41); t.hair = A(0xffffff, 18);
        t.glass = A(0xffffff, 18); t.glass2 = A(0xffffff, 31); t.hover = A(0xffffff, 26);
        t.acc = 0xff3ea6ff; t.acc2 = 0xff8fd0ff; t.sel = A(0x3ea6ff, 46); t.sheen = A(0xffffff, 56); t.box = A(0xffffff, 82);
        t.panel_top = A(0x282832, 168); t.panel_bottom = A(0x1e2234, 158);
        t.dialog = A(0x282830, 217); t.chips_track = A(0x000000, 64); t.track = A(0xffffff, 20);
        t.good = 0xff30d158; t.warn = 0xffffa52e; t.bad = 0xffff5a50;
    }
    return t;
}

/* ---------------------------------------------------------------- background (.gl-bg)
   Four soft colour fields in the corners over a light or near-black base; the glass surfaces are
   translucent over it, which is what makes them read as glass. Drawn once per size and theme. */
typedef struct { float x, y, stop; uint32_t c; } Blob;
void glass_background(Canvas *c, const GlassTheme *t)
{
    static const Blob light[4] = { { .12f, .18f, .38f, 0x8cff5f78 }, { .88f, .12f, .42f, 0x8c50a0ff }, { .72f, .88f, .42f, 0x806ee1be }, { .18f, .92f, .38f, 0x73ffbe5a } };
    static const Blob dark[4] = { { .12f, .18f, .38f, 0x73c82850 }, { .88f, .12f, .42f, 0x732864dc }, { .72f, .88f, .42f, 0x661e9678 }, { .18f, .92f, .38f, 0x59c8781e } };
    const Blob *b = t->dark ? dark : light;
    uint32_t base = t->dark ? 0x0c0e15 : 0xe8ebf4;
    float W = (float)c->w, H = (float)c->h;
    float cx[4], cy[4], rad[4];
    for (int i = 0; i < 4; i++)
    {
        cx[i] = b[i].x * W; cy[i] = b[i].y * H;
        /* CSS "circle" radial gradients reach to the farthest corner; the colour stops at stop% of that */
        float fx = maxf(cx[i], W - cx[i]), fy = maxf(cy[i], H - cy[i]);
        rad[i] = __builtin_sqrtf(fx * fx + fy * fy) * b[i].stop;
    }
    uint32_t seed = 12345;
    for (int y = 0; y < c->h; y++)
    {
        uint32_t *row = c->px + (size_t)y * c->stride;
        for (int x = 0; x < c->w; x++)
        {
            float r = (float)((base >> 16) & 255), g = (float)((base >> 8) & 255), bl = (float)(base & 255);
            for (int i = 3; i >= 0; i--)   /* the first listed is on top */
            {
                float dx = x + 0.5f - cx[i], dy = y + 0.5f - cy[i];
                float k = 1.0f - __builtin_sqrtf(dx * dx + dy * dy) / rad[i];
                if (k <= 0) { continue; }
                float a = k * (float)(b[i].c >> 24) / 255.0f;
                r += ((float)((b[i].c >> 16) & 255) - r) * a;
                g += ((float)((b[i].c >> 8) & 255) - g) * a;
                bl += ((float)(b[i].c & 255) - bl) * a;
            }
            seed = seed * 1103515245u + 12345u;     /* a little dither so the fields don't band */
            float n = (float)((int)((seed >> 16) % 3) - 1);
            int ri = (int)clampf(r + n + 0.5f, 0, 255), gi = (int)clampf(g + n + 0.5f, 0, 255), bi = (int)clampf(bl + n + 0.5f, 0, 255);
            row[x] = 0xff000000u | ((uint32_t)bi << 16) | ((uint32_t)gi << 8) | (uint32_t)ri;   /* RGBX in memory */
        }
    }
}

/* ---------------------------------------------------------------- surfaces */
void glass_sheen(Canvas *c, Rect r, float rad, uint32_t col)
{
    int s0 = c->cx0, s1 = c->cy0, s2 = c->cx1, s3 = c->cy1;
    float dp = rad > 0 ? 1.0f : 1.0f;
    gfx_clip(c, rect(r.x, r.y, r.w, maxf(rad, 4)));
    gfx_rrect_stroke(c, rect(r.x, r.y + dp, r.w, r.h - dp), rad, 1.2f, col);
    c->cx0 = s0; c->cy0 = s1; c->cx1 = s2; c->cy1 = s3;
}

void glass_panel(Canvas *c, const GlassTheme *t, Rect r, float rad)
{
    gfx_rrect(c, r, rad, t->panel_top, t->panel_bottom);
    /* .panel::before: a soft white wash over the top 140 px */
    float sh = minf(140 * t->dp, r.h);
    gfx_rrect(c, rect(r.x, r.y, r.w, sh), rad, t->dark ? A(0xffffff, 20) : A(0xffffff, 115), A(0xffffff, 0));
    gfx_rrect_stroke(c, r, rad, maxf(1, t->dp * 0.6f), t->line);
    glass_sheen(c, r, rad, t->sheen);
}

void glass_card(Canvas *c, const GlassTheme *t, Rect r, float rad, bool hot)
{
    gfx_rrect(c, r, rad, hot ? t->glass2 : t->glass, hot ? t->glass2 : t->glass);
    gfx_rrect_stroke(c, r, rad, maxf(1, t->dp * 0.6f), t->line);
    glass_sheen(c, r, rad, t->sheen);
}

void glass_dialog(Canvas *c, const GlassTheme *t, Rect r, float rad)
{
    gfx_shadow(c, r, rad, 30 * t->dp, 10 * t->dp, t->dark ? 0x8c000000 : 0x59000000);
    /* .dialog: backdrop-filter: blur(30px). The square corners of the blurred area sit under the
       shadow-free rim; the tint below covers the rounded shape, so it's clipped to the corners first */
    {
        int s0 = c->cx0, s1 = c->cy0, s2 = c->cx1, s3 = c->cy1;
        gfx_clip(c, rect(r.x + rad * 0.3f, r.y + rad * 0.3f, r.w - rad * 0.6f, r.h - rad * 0.6f));
        gfx_blur(c, r, 30 * t->dp);
        c->cx0 = s0; c->cy0 = s1; c->cx1 = s2; c->cy1 = s3;
    }
    gfx_rrect(c, r, rad, t->dialog, t->dialog);
    gfx_rrect_stroke(c, r, rad, maxf(1, t->dp * 0.6f), t->line);
    glass_sheen(c, r, rad, t->sheen);
}

/* ---------------------------------------------------------------- controls */
uint32_t glass_button_ink(const GlassTheme *t, int kind, int state)
{
    uint32_t ink = kind == GL_NORMAL ? t->fg : 0xffffffff;
    return state == GL_ST_DISABLED ? fade(ink, 0.4f) : ink;
}

void glass_button(Canvas *c, const GlassTheme *t, Rect r, int kind, int state)
{
    float rad = r.h / 2, dp = t->dp;
    float k = state == GL_ST_DISABLED ? 0.4f : 1.0f;
    if (kind == GL_NORMAL)
    {
        uint32_t fill = state == GL_ST_PRESSED ? t->hover : t->glass;
        gfx_shadow(c, r, rad, 2 * dp, 1 * dp, fade(0x10000000, k));
        gfx_rrect(c, r, rad, fade(fill, k), fade(fill, k));
        gfx_rrect_stroke(c, r, rad, maxf(1, dp * 0.6f), fade(t->line, k));
        glass_sheen(c, r, rad, fade(t->sheen, k));
        return;
    }
    uint32_t a, b, glow;
    if (kind == GL_PRIMARY)
    {
        a = state == GL_ST_PRESSED ? t->acc2 : t->acc; b = state == GL_ST_PRESSED ? t->acc : 0xff2a66d9; glow = 0x591e6ef0;
    }
    else { a = state == GL_ST_PRESSED ? 0xffff5f5f : 0xffff4b4b; b = state == GL_ST_PRESSED ? 0xffd6001d : 0xffc4001a; glow = 0x59dc001e; }
    if (state != GL_ST_DISABLED) { gfx_shadow(c, r, rad, 14 * dp, 5 * dp, glow); }
    gfx_rrect_h(c, r, rad, fade(a, k), fade(b, k));
    gfx_rrect_stroke(c, r, rad, maxf(1, dp * 0.6f), fade(A(0xffffff, 89), k));
    glass_sheen(c, r, rad, fade(A(0xffffff, 115), k));
}

void glass_switch(Canvas *c, const GlassTheme *t, Rect tr, bool on, bool pressed)
{
    float rad = tr.h / 2, dp = t->dp;
    if (on)
    {
        gfx_shadow(c, tr, rad, 8 * dp, 2 * dp, t->sel);
        gfx_rrect_h(c, tr, rad, t->acc, t->acc2);
        glass_sheen(c, tr, rad, A(0xffffff, 115));
    }
    else
    {
        uint32_t f = pressed ? t->hover : (t->dark ? A(0xffffff, 31) : A(0x000000, 26));
        gfx_rrect(c, tr, rad, f, f);
        gfx_rrect_stroke(c, tr, rad, maxf(1, dp * 0.6f), t->line);
        glass_sheen(c, tr, rad, t->sheen);
    }
    float k = tr.h - 5 * dp;
    Rect knob = rect(on ? tr.x + tr.w - k - 2.5f * dp : tr.x + 2.5f * dp, tr.y + 2.5f * dp, k, k);
    gfx_shadow(c, knob, k / 2, 4 * dp, 1.5f * dp, 0x40000000);
    gfx_rrect(c, knob, k / 2, 0xffffffff, t->dark ? 0xffe9e9ee : 0xfff4f5f8);
}

void glass_segment(Canvas *c, const GlassTheme *t, Rect r, const char *const *labels, int n, int selected)
{
    float dp = t->dp, rad = r.h / 2, pad = 3 * dp;
    gfx_rrect(c, r, rad, t->chips_track, t->chips_track);
    gfx_rrect_stroke(c, r, rad, maxf(1, dp * 0.6f), t->line);
    float w = (r.w - pad * 2) / n;
    for (int i = 0; i < n; i++)
    {
        Rect ch = rect(r.x + pad + w * i, r.y + pad, w, r.h - pad * 2);
        bool on = i == selected;
        if (on)
        {
            uint32_t f = t->dark ? A(0xffffff, 51) : t->glass2;
            gfx_shadow(c, ch, ch.h / 2, 6 * dp, 2 * dp, t->dark ? 0x59000000 : 0x26000000);
            gfx_rrect(c, ch, ch.h / 2, f, f);
            glass_sheen(c, ch, ch.h / 2, t->dark ? A(0xffffff, 64) : t->sheen);
        }
        int st = on ? T_STRONG : T_BODY;
        char buf[120];
        const char *s = gfx_fit(st, labels[i], ch.w - 12 * dp, false, buf, sizeof buf);
        float tw = gfx_text_w(st, s);
        gfx_text(c, st, ch.x + (ch.w - tw) / 2, ch.y + (ch.h - gfx_line_h(st)) / 2, s, on ? t->acc : t->fg);
    }
}

static uint32_t tone_col(const GlassTheme *t, int tone)
{
    switch (tone) { case GL_TONE_GOOD: return t->good; case GL_TONE_WARN: return t->warn; case GL_TONE_BAD: return t->bad; case GL_TONE_ACCENT: return t->acc; }
    return t->mut;
}

float glass_pill_w(const char *label, int tone)
{
    float h = gfx_line_h(T_SMALL) * 1.5f;
    bool dot = tone == GL_TONE_GOOD || tone == GL_TONE_WARN || tone == GL_TONE_BAD;
    return gfx_text_w(T_SMALL, label) + h * 0.85f + (dot ? h * 0.62f : 0);
}

void glass_pill(Canvas *c, const GlassTheme *t, float x, float cy, const char *label, int tone)
{
    float h = gfx_line_h(T_SMALL) * 1.5f, w = glass_pill_w(label, tone);
    Rect r = rect(x, cy - h / 2, w, h);
    gfx_rrect(c, r, h / 2, t->glass, t->glass);
    gfx_rrect_stroke(c, r, h / 2, maxf(1, t->dp * 0.6f), t->line);
    glass_sheen(c, r, h / 2, t->sheen);
    bool dot = tone == GL_TONE_GOOD || tone == GL_TONE_WARN || tone == GL_TONE_BAD;
    float tx = x + h * 0.42f;
    if (dot)
    {
        float d = h * 0.16f;
        gfx_circle(c, tx + d, cy, d * 2.0f, A(tone_col(t, tone), 50));
        gfx_circle(c, tx + d, cy, d, tone_col(t, tone));
        tx += h * 0.62f;
    }
    uint32_t ink = (tone == GL_TONE_WARN || tone == GL_TONE_BAD || tone == GL_TONE_ACCENT) ? tone_col(t, tone) : t->mut;
    gfx_text(c, T_SMALL, tx, cy - gfx_line_h(T_SMALL) / 2, label, ink);
}

float glass_badge_w(const char *label) { return gfx_text_w(T_TINY, label) + gfx_line_h(T_TINY) * 1.1f; }

void glass_badge(Canvas *c, const GlassTheme *t, float x, float cy, const char *label)
{
    float h = gfx_line_h(T_TINY) * 1.35f, w = glass_badge_w(label);
    Rect r = rect(x, cy - h / 2, w, h);
    gfx_shadow(c, r, h / 2, 6 * t->dp, 2 * t->dp, t->sel);
    gfx_rrect_h(c, r, h / 2, t->acc, t->acc2);
    glass_sheen(c, r, h / 2, A(0xffffff, 115));
    gfx_text(c, T_TINY, x + (w - gfx_text_w(T_TINY, label)) / 2, cy - gfx_line_h(T_TINY) / 2, label, 0xffffffff);
}

/* .track + .fill: a recessed track, and a gradient fill with a glow, a top highlight and the moving shine */
void glass_bar(Canvas *c, const GlassTheme *t, Rect tr, double frac, bool danger, bool indeterminate, float phase)
{
    float rad = tr.h / 2, dp = t->dp;
    gfx_rrect(c, tr, rad, t->dark ? A(0x000000, 70) : A(0x000000, 46), t->track);   /* darker at the top: inset shadow */
    Rect f = tr;
    if (indeterminate)
    {
        float w = tr.w * 0.35f, x = tr.x - w + (tr.w + w) * phase;
        float x0 = maxf(x, tr.x), x1 = minf(x + w, tr.x + tr.w);
        f.x = x0; f.w = x1 - x0;
    }
    else { f.w = (float)(tr.w * clampf((float)frac, 0, 1)); }
    if (f.w < 1) { return; }
    if (f.w < tr.h && !indeterminate) { f.w = tr.h; }
    uint32_t a = danger ? 0xffe0001b : t->acc, b = danger ? 0xffff6b6b : t->acc2;
    gfx_shadow(c, f, rad, 8 * dp, 0, danger ? 0x80ff5050 : A(t->acc2, 110));
    gfx_rrect_h(c, f, rad, a, b);
    glass_sheen(c, f, rad, A(0xffffff, 140));
    if (!indeterminate)
    {
        /* the shine: a light band sweeping along the fill */
        int s0 = c->cx0, s1 = c->cy0, s2 = c->cx1, s3 = c->cy1;
        gfx_clip(c, f);
        float bw = maxf(f.w * 0.4f, tr.h * 2), bx = f.x - bw + (f.w + bw) * phase;
        gfx_rrect_h(c, rect(bx, f.y, bw / 2, f.h), 0, A(0xffffff, 0), A(0xffffff, 110));
        gfx_rrect_h(c, rect(bx + bw / 2, f.y, bw / 2, f.h), 0, A(0xffffff, 110), A(0xffffff, 0));
        c->cx0 = s0; c->cy0 = s1; c->cx1 = s2; c->cy1 = s3;
    }
}

void glass_progress(Canvas *c, const GlassTheme *t, Rect r, float bar_h, const char *label, const char *numbers,
                    float frac, bool indeterminate, float phase, bool danger)
{
    char pct[8] = "";
    if (!indeterminate)
    {
        int p = (int)(clampf(frac, 0, 1) * 100);
        snprintf(pct, sizeof pct, "%d%%", p);
    }
    float lh = gfx_line_h(T_STRONG), pw = gfx_text_w(T_SECTION, "100%") + 8 * t->dp;
    char buf[400];
    gfx_text(c, T_STRONG, r.x, r.y, gfx_fit(T_STRONG, label, r.w - pw - 12 * t->dp, true, buf, sizeof buf), t->fg);
    if (pct[0]) { gfx_text(c, T_SECTION, r.x + r.w - gfx_text_w(T_SECTION, pct), r.y + (lh - gfx_line_h(T_SECTION)) / 2, pct, t->fg); }
    gfx_text(c, T_SMALL, r.x, r.y + lh, gfx_fit(T_SMALL, numbers, r.w, false, buf, sizeof buf), t->mut);
    glass_bar(c, t, rect(r.x, r.y + r.h - bar_h, r.w, bar_h), frac, danger, indeterminate, phase);
}
