#pragma once
#include "dryos.h"
#include "rbf_font.h"
#define FONT(font,fg,bg) (0 | ((font) & 0xFFFF0000) | ((bg) & 0xFF) << 8 | ((fg) & 0xFF))
#define FONT_DYN(id,fg,bg) FONT((id)<<16,fg,bg)
#define FONT_MONO_12 FONT_DYN(0, COLOR_WHITE, COLOR_BLACK)
#define FONT_MONO_20 FONT_DYN(1, COLOR_WHITE, COLOR_BLACK)
#define FONT_SANS_23 FONT_DYN(2, COLOR_WHITE, COLOR_BLACK)
#define FONT_SANS_28 FONT_DYN(3, COLOR_WHITE, COLOR_BLACK)
#define FONT_SANS_32 FONT_DYN(4, COLOR_WHITE, COLOR_BLACK)
#define FONT_SMALL FONT_MONO_12
#define FONT_MED FONT_SANS_23
#define FONT_MED_LARGE FONT_SANS_28
#define FONT_LARGE FONT_SANS_32
#define FONT_CANON FONT_DYN(7, COLOR_WHITE, COLOR_BLACK)
#define FONT_ID(f) (((f) >> 16) & 0x7)
#define FONT_ALIGN_LEFT 0x00000000
#define FONT_ALIGN_CENTER 0x01000000
#define FONT_ALIGN_RIGHT 0x02000000
#define COLOR_WHITE 0x01
#define COLOR_BLACK 0x02
#define COLOR_TRANSPARENT_BLACK 0x03
#define COLOR_RED 0x08
#define COLOR_DARK_RED 0x0C
#define COLOR_ORANGE 0x13
#define COLOR_GRAY(p) (38 + (p) * 41 / 100)
#define ICON_ML_SUBMENU -100
void bmp_putpixel(int x, int y, uint8_t c);
void bmp_fill(uint8_t c, int x, int y, int w, int h);
void fill_circle(int x, int y, int r, int c);
void draw_circle(int x, int y, int r, int c);
void draw_line(int x1, int y1, int x2, int y2, int c);
void draw_angled_line(int x, int y, int r, int ang, int c);
int bmp_printf(uint32_t fontspec, int x, int y, const char * fmt, ...);
int bmp_string_width(int fontspec, const char * s);
int bmp_strlen_clipped(int fontspec, const char * s, int maxlen);
uint32_t font_by_name(char * file, uint32_t fg, uint32_t bg);
#define BMP_LOCK(x) { x; }
#define COLOR_EMPTY 0x00
