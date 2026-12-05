#pragma once
typedef struct { int cp, adv, x0, y0, w, h, off; } Glyph;   /* adv in 1/64 px; x0,y0 from pen at baseline */
typedef struct { int size, semi, asc, desc, count; const Glyph *g; const unsigned char *px; } Font;
extern const Font g_fonts[];
extern const int g_font_count;
