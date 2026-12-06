/** \file
 * Studio: the magic-bulb interface for the EOS 1100D.
 *
 * Home is a 3x2 grid of tiles, one per tab. Each tab page lists ML menu
 * entries (five rows at a time) next to a detail panel. Submenus open as
 * further pages. All values are read and changed through the ML menu
 * entries themselves (menu_studio_entry_info / menu_studio_entry_select),
 * so features and modules need no Studio-specific code.
 *
 * Layout, colours and key hints follow doc/magic-bulb/menu-design.md.
 * Coordinates are in the 720x480 BMP overlay.
 */

#include "dryos.h"
#include "bmp.h"
#include "menu.h"
#include "config.h"
#include "property.h"
#include "propvalues.h"
#include "gui.h"
#include "gui-common.h"
#include "lens.h"
#include "shoot.h"
#include "studio.h"
#include "zebra.h"
#include "lvinfo.h"
#include "powersave.h"
#include "screen_own.h"

#ifndef STUDIO_HOST
#include "fio-ml.h"
#include "mem.h"

/* Y, U, V of a palette entry, read back from the display hardware */
void studio_palette_yuv(int i, int * y, int * u, int * v)
{
    uint32_t pal = shamem_read(LCD_Palette[3 * i]);
    if (!pal)
        pal = LCD_Palette[3 * i + 2];
    *y = (pal >> 16) & 0xFF;
    *u = (int8_t) ((pal >> 8) & 0xFF);
    *v = (int8_t) (pal & 0xFF);
}

uint8_t * studio_read_file(const char * path, int * size)
{
    return read_entire_file(path, size);
}
#endif

/* ------------------------------------------------------------------ */
/* settings                                                           */
/* ------------------------------------------------------------------ */

static CONFIG_INT("studio.night", studio_night, 0);

/* Magic Bulb's own self-timer: 0 off, 2 or 10 s, or -1 for the custom time.
 * Canon's drive stays on Single while it is used. */
static CONFIG_INT("studio.timer", studio_timer, 0);
static CONFIG_INT("studio.timer.custom", studio_timer_custom, 30);
static volatile int timer_left = 0;     /* seconds left while counting, else 0 */

int studio_is_active(void)
{
    return 1;
}

/* ------------------------------------------------------------------ */
/* tabs                                                               */
/* ------------------------------------------------------------------ */

enum { ICON_CAM, ICON_EXP, ICON_AF, ICON_DISP, ICON_VID, ICON_CARD };

#define TAB_COUNT 6
#define TAB_MAX_MENUS 6

struct studio_tab
{
    const char * name;
    int icon;
    const char * menus[TAB_MAX_MENUS];  /* ML menus shown on this tab, in order; 0-terminated */
};

/* Studio's own entries for each tab (defined at the end of this file).
 * They are added to the ML menus as usual, but shown first on their tab. */
static struct menu_entry studio_shoot_menu[2];
static struct menu_entry studio_expo_menu[1];
static struct menu_entry studio_focus_menu[1];
static struct menu_entry studio_display_menu[1];

static struct menu_entry * const pinned[TAB_COUNT] = {
    studio_shoot_menu, studio_expo_menu, studio_focus_menu, studio_display_menu, 0, 0,
};
static const int pinned_count[TAB_COUNT] = { 2, 1, 1, 1, 0, 0 };

static const struct studio_tab tabs[TAB_COUNT] = {
    { "Shoot",         ICON_CAM,  { "Shoot", 0 } },
    { "Exposure",      ICON_EXP,  { "Expo", 0 } },
    { "Focus",         ICON_AF,   { "Focus", 0 } },
    { "Display",       ICON_DISP, { "Overlay", "Display", 0 } },
    { "Video",         ICON_VID,  { "Movie", "Audio", 0 } },
    { "Card & camera", ICON_CARD, { "Prefs", "Scripts", "Modules", "Debug", 0 } },
};

/* ------------------------------------------------------------------ */
/* navigation state                                                   */
/* ------------------------------------------------------------------ */

#define MAX_DEPTH 6     /* Home, tab page, up to four nested submenus */
#define MAX_ROWS 160
#define ROWS_VISIBLE 5

struct studio_page
{
    int tab;                /* tab index (page 1 and deeper) */
    struct menu * submenu;  /* 0 on the tab page itself */
    int sel;                /* cursor row */
    int scroll;             /* first visible row */
};

static struct studio_page stack[MAX_DEPTH];
static int depth = 0;       /* 0 = Home */
static int home_sel = 0;

static struct menu_entry * rows[MAX_ROWS];
static int row_count = 0;

/* year from the camera clock, for the copyright line */
static int current_year(void)
{
#ifndef STUDIO_HOST
    struct tm now;
    LoadCalendarFromRTC(&now);
    int year = now.tm_year + 1900;
    if (year >= 2024 && year < 2100)
        return year;
#endif
    return 2026;
}

/* draw a whole screen off screen, then show it at once (no half-drawn frames) */
static void frame_begin(void)
{
#ifndef STUDIO_HOST
    bmp_draw_to_idle(1);
#endif
}

static void frame_end(void)
{
#ifndef STUDIO_HOST
    bmp_draw_to_idle(0);
    bmp_idle_copy(1, 0);
#endif
}

/* ------------------------------------------------------------------ */
/* shooting screen and Quick screen                                   */
/* ------------------------------------------------------------------ */

/* The shooting screen replaces Canon's INFO screen in photo mode. The
 * Quick screen (Q button) is the same layout with a cursor: the dial
 * changes the selected setting. Every setting is changed by Magic Bulb
 * itself; Canon's own Q screen is never opened. */

enum { QK_MENU, QK_EC, QK_DRIVE, QK_QUALITY, QK_METERING, QK_AF, QK_ALO, QK_INFO };

struct quick_item
{
    const char * label;
    int kind;
    const char * menu;      /* QK_MENU: ML menu and entry that change it */
    const char * entry;
    const char * lvinfo;    /* where the displayed value comes from, if not the entry */
};

/* 0..2 hero tiles, 3 exposure scale, 4..11 chips */
static const struct quick_item quick_items[] = {
    { "Shutter",  QK_MENU,  "Expo", "Shutter",       "Shutter" },
    { "Aperture", QK_MENU,  "Expo", "Aperture",      "Aperture" },
    { "ISO",      QK_MENU,  "Expo", "ISO",           "ISO" },
    { "Exposure", QK_EC,    0, 0, 0 },
    { "WB",       QK_MENU,  "Expo", "White Balance", "White Balance" },
    { "Style",    QK_MENU,  "Expo", "Picture Style", 0 },
    { "Quality",  QK_QUALITY, 0, 0,                  "Pic Quality" },
    { "Drive",    QK_DRIVE, 0, 0, 0 },
    { "Metering", QK_METERING, 0, 0, 0 },
    { "Focus",    QK_AF,    0, 0, 0 },
    { "ALO",      QK_ALO,   0, 0,                    "ALO/HTP" },
    { "Card",     QK_INFO,  0, 0,                    "Free space" },
};
#define QUICK_COUNT COUNT(quick_items)

/* rows of the cursor grid, for up/down */
static const int quick_rows[4][2] = { { 0, 3 }, { 3, 4 }, { 4, 8 }, { 8, 12 } };

static int quick_mode = 0;      /* the menu is showing the Quick screen */
static int quick_inline = 0;    /* the shooting screen is showing the Quick cursor (photo mode, no menu) */
static int quick_pending = 0;   /* Q was pressed; the next menu open is Quick */
static int quick_sel = 0;
static int shoot_screen_redraw = 0;  /* draw the shooting screen again on the next tick */
static int av_held = 0;              /* Av button held (dial changes aperture or EC) */

struct studio_colors;
static void draw_quick(struct studio_colors * k);
static void quick_change(int delta);
static void quick_move_row(int dir);
static void metering_change(int delta);
static void af_change(int delta);
static void timer_start(void);
static int timer_seconds(void);

void studio_on_menu_open(void)
{
    depth = 0;
    quick_mode = quick_pending;
    quick_pending = 0;
}

/* ------------------------------------------------------------------ */
/* menu helpers                                                       */
/* ------------------------------------------------------------------ */

static struct menu * find_menu(const char * name, int submenu)
{
    for (struct menu * m = menu_get_root(); m; m = m->next)
    {
        if ((m->icon == ICON_ML_SUBMENU) != !!submenu)
            continue;
        if (streq(m->name, name))
            return m;
    }
    return 0;
}

static struct menu * entry_submenu(struct menu_entry * entry)
{
    if (!entry->children)
        return 0;
    return find_menu(entry->name, 1);
}

static int entry_visible(struct menu_entry * e)
{
    if (MENU_IS_EOL(e) || e->shidden || e->hidden || e->placeholder || !e->name)
        return 0;
    if (e->advanced && !(e->parent_menu && e->parent_menu->advanced))
        return 0;
    return 1;
}

static int is_pinned(struct menu_entry * e, int tab)
{
    for (int i = 0; i < pinned_count[tab]; i++)
        if (e == &pinned[tab][i])
            return 1;
    return 0;
}

static void add_menu_rows(struct menu * menu, int tab)
{
    if (!menu)
        return;
    for (struct menu_entry * e = menu->children; e && row_count < MAX_ROWS; e = e->next)
    {
        if (entry_visible(e) && (tab < 0 || !is_pinned(e, tab)))
            rows[row_count++] = e;
    }
}

/* fills rows[] for the page on top of the stack (menu_sem held) */
static void build_rows(void)
{
    row_count = 0;
    if (depth == 0)
        return;

    struct studio_page * page = &stack[depth - 1];
    if (page->submenu)
    {
        add_menu_rows(page->submenu, -1);
    }
    else
    {
        for (int i = 0; i < pinned_count[page->tab]; i++)
        {
            struct menu_entry * e = &pinned[page->tab][i];
            if (e->parent_menu && entry_visible(e))
                rows[row_count++] = e;
        }
        for (int i = 0; i < TAB_MAX_MENUS && tabs[page->tab].menus[i]; i++)
        {
            add_menu_rows(find_menu(tabs[page->tab].menus[i], 0), page->tab);
        }
    }

    page->sel = COERCE(page->sel, 0, MAX(row_count - 1, 0));
    if (page->sel < page->scroll)
        page->scroll = page->sel;
    if (page->sel >= page->scroll + ROWS_VISIBLE)
        page->scroll = page->sel - ROWS_VISIBLE + 1;
    page->scroll = COERCE(page->scroll, 0, MAX(row_count - ROWS_VISIBLE, 0));
}

/* ------------------------------------------------------------------ */
/* colours                                                            */
/* ------------------------------------------------------------------ */

struct studio_colors
{
    int bg, ink, dim, panel, cursor, on_cursor, accent;
};

static struct studio_colors colors(void)
{
    if (studio_night)
    {
        return (struct studio_colors) {
            .bg = COLOR_BLACK, .ink = COLOR_RED, .dim = COLOR_DARK_RED,
            .panel = COLOR_BLACK, .cursor = COLOR_DARK_RED, .on_cursor = COLOR_RED,
            .accent = COLOR_RED,
        };
    }
    return (struct studio_colors) {
        .bg = COLOR_BLACK, .ink = COLOR_WHITE, .dim = COLOR_GRAY(60),
        .panel = COLOR_GRAY(12), .cursor = COLOR_ORANGE, .on_cursor = COLOR_BLACK,
        .accent = COLOR_ORANGE,
    };
}

/* ------------------------------------------------------------------ */
/* fonts                                                              */
/* ------------------------------------------------------------------ */

/* Smooth text. The 1100D screen has far fewer dots than the 720x480
 * overlay, so 1-bit fonts look jagged there. Studio draws its own text
 * from MBF fonts (tools/fonts/ttf2mbf.py): 2 bits of coverage per pixel,
 * blended between the text and background colours using the nearest
 * entries of the camera's palette. Fonts: ML/FONTS/STUDIO28.MBF and
 * STUDIO36.MBF (JetBrains Mono Bold). If they are missing, the stock
 * fonts are used. */
#define FS 0
#define FL 1
#define FH 2      /* hero numbers on the shooting screen */
#define FX 3      /* countdown digits (0-9 and the colon only) */
#define FONT_COUNT 4

struct mbf
{
    int height, ascent, first, last, max_w, row;
    const uint8_t * widths;
    const uint8_t * bits;
};

static struct mbf mbf_fonts[FONT_COUNT];
static int fonts_tried = 0;

static int mbf_parse(struct mbf * f, const uint8_t * d, int size)
{
    if (!d || size < 16 || memcmp(d, "MBF1", 4) != 0)
        return 0;
    #define U16(o) (d[o] | (d[(o) + 1] << 8))
    f->height = U16(4); f->ascent = U16(6); f->first = U16(8);
    f->last = U16(10); f->max_w = U16(12); f->row = U16(14);
    #undef U16
    int count = f->last - f->first + 1;
    if (count <= 0 || 16 + count + count * f->height * f->row > size)
        return 0;
    f->widths = d + 16;
    f->bits = d + 16 + count;
    return 1;
}

static void load_fonts(void)
{
    if (fonts_tried)
        return;
    fonts_tried = 1;
    static const char * const files[FONT_COUNT] = {
        "ML/FONTS/STUDIO28.MBF", "ML/FONTS/STUDIO36.MBF", "ML/FONTS/STUDIO56.MBF", "ML/FONTS/STUDIO120.MBF",
    };
    for (int i = 0; i < FONT_COUNT; i++)
    {
        int size = 0;
        uint8_t * d = studio_read_file(files[i], &size);
        if (!mbf_parse(&mbf_fonts[i], d, size))
            mbf_fonts[i].height = 0;
    }
}

/* stock font used when the MBF file is missing */
static int stock_font(int font)
{
    return font == FS ? FONT_MED : FONT_LARGE;
}

static int char_width(struct mbf * f, unsigned char c)
{
    if (c < f->first || c > f->last)
        c = ('?' <= f->last) ? '?' : f->first;
    return f->widths[c - f->first];
}

static int string_width(int font, const char * s)
{
    struct mbf * f = &mbf_fonts[font];
    if (!f->height)
        return bmp_string_width(stock_font(font), s);
    int w = 0;
    while (*s)
        w += char_width(f, (unsigned char) *s++);
    return w;
}

/* number of characters of s that fit in max_w pixels */
static int chars_fitting(int font, const char * s, int max_w)
{
    struct mbf * f = &mbf_fonts[font];
    if (!f->height)
        return bmp_strlen_clipped(stock_font(font), s, max_w);
    int w = 0, n = 0;
    while (s[n])
    {
        w += char_width(f, (unsigned char) s[n]);
        if (w > max_w)
            break;
        n++;
    }
    return n;
}

/* palette entries a blend may use: white, black, the named colours and the grey ramp */
static int blend_candidate(int i)
{
    return i == COLOR_WHITE || i == COLOR_BLACK || (i >= 0x05 && i <= 0x13 && i != 0x0A && i != 0x0D)
        || (i >= 21 && i <= 25) || (i >= 38 && i <= 79);
}

/* colour between bg (level 0) and fg (level 3), as the nearest palette entry */
static int blend(int fg, int bg, int level)
{
    static struct { uint8_t fg, bg, mix[2]; } cache[24];
    static int cached = 0;

    if (level <= 0) return bg;
    if (level >= 3) return fg;

    for (int i = 0; i < cached; i++)
        if (cache[i].fg == fg && cache[i].bg == bg)
            return cache[i].mix[level - 1];

    int fy, fu, fv, by, bu, bv;
    studio_palette_yuv(fg, &fy, &fu, &fv);
    studio_palette_yuv(bg, &by, &bu, &bv);

    uint8_t mix[2];
    for (int l = 1; l <= 2; l++)
    {
        int ty = (by * (3 - l) + fy * l) / 3;
        int tu = (bu * (3 - l) + fu * l) / 3;
        int tv = (bv * (3 - l) + fv * l) / 3;
        int best = l == 1 ? bg : fg, best_d = 1 << 30;
        for (int i = 1; i < 256; i++)
        {
            if (!blend_candidate(i)) continue;
            int y, u, v;
            studio_palette_yuv(i, &y, &u, &v);
            int d = 2 * (y - ty) * (y - ty) + (u - tu) * (u - tu) + (v - tv) * (v - tv);
            if (d < best_d) { best_d = d; best = i; }
        }
        mix[l - 1] = best;
    }

    if (cached < (int) COUNT(cache))
    {
        cache[cached].fg = fg; cache[cached].bg = bg;
        cache[cached].mix[0] = mix[0]; cache[cached].mix[1] = mix[1];
        cached++;
    }
    return mix[level - 1];
}

/* draws s with its top-left corner at (x, y), over a background already painted in bg */
static void draw_string(int font, int x, int y, int fg, int bg, const char * s)
{
    struct mbf * f = &mbf_fonts[font];
    if (!f->height)
    {
        bmp_printf(FONT(stock_font(font), fg, bg), x, y, "%s", s);
        return;
    }

    int c1 = blend(fg, bg, 1), c2 = blend(fg, bg, 2);
    const int colors[4] = { -1, c1, c2, fg };

    for (; *s; s++)
    {
        unsigned char c = *s;
        if (c < f->first || c > f->last) c = ('?' <= f->last) ? '?' : f->first;
        int w = f->widths[c - f->first];
        const uint8_t * g = f->bits + (c - f->first) * f->height * f->row;
        for (int yy = 0; yy < f->height; yy++, g += f->row)
        {
            for (int xx = 0; xx < w; xx++)
            {
                int level = (g[xx >> 2] >> ((xx & 3) * 2)) & 3;
                if (level)
                    bmp_putpixel(x + xx, y + yy, colors[level]);
            }
        }
        x += w;
    }
}

/* ------------------------------------------------------------------ */
/* drawing primitives                                                 */
/* ------------------------------------------------------------------ */

static void fill_rect(int x, int y, int w, int h, int c)
{
    bmp_fill(c, x, y, w, h);
}

static void fill_round_rect(int x, int y, int w, int h, int r, int c)
{
    fill_rect(x + r, y, w - 2 * r, h, c);
    fill_rect(x, y + r, r, h - 2 * r, c);
    fill_rect(x + w - r, y + r, r, h - 2 * r, c);
    fill_circle(x + r,         y + r,         r, c);
    fill_circle(x + w - r - 1, y + r,         r, c);
    fill_circle(x + r,         y + h - r - 1, r, c);
    fill_circle(x + w - r - 1, y + h - r - 1, r, c);
}

static void round_rect_outline(int x, int y, int w, int h, int r, int c, int bg)
{
    fill_round_rect(x, y, w, h, r, c);
    fill_round_rect(x + 2, y + 2, w - 4, h - 4, MAX(r - 2, 1), bg);
}

static void thick_line(int x1, int y1, int x2, int y2, int c)
{
    draw_line(x1, y1, x2, y2, c);
    draw_line(x1 + 1, y1, x2 + 1, y2, c);
    draw_line(x1, y1 + 1, x2, y2 + 1, c);
}

static void ring(int x, int y, int r, int c)
{
    draw_circle(x, y, r, c);
    draw_circle(x, y, r - 1, c);
}

/* ML's own font has symbol characters at 0x7F..0x9F; spell them out */
static void expand_symbols(const char * in, char * out, int size)
{
    int n = 0;
    for (; *in && n < size - 1; in++)
    {
        unsigned char c = *in;
        const char * rep = 0;
        char one[2] = { c, 0 };
        switch (c)
        {
            case 0x7F: rep = "..."; break;
            case 0x80: rep = "ISO "; break;
            case 0x81: rep = "f/"; break;
            case 0x82: rep = "1/"; break;
            case 0x83: rep = "\xb0"; break;
            case 0x84: rep = "\xb5"; break;
            case 0x85: rep = "\xb1"; break;
            case 0x87: rep = "\xb7"; break;
            case 0x88: rep = "x"; break;
            case 0x89: rep = "c"; break;
            case 0x8A: rep = "m"; break;
            case 0x8B: rep = "inf"; break;
            case 0x8C: rep = "!"; break;
            default:   rep = (c >= 0x80 && c < 0xA0) ? "" : one; break;
        }
        while (*rep && n < size - 1)
            out[n++] = *rep++;
    }
    out[n] = 0;
}

/* text, clipped to max_w pixels; align is FONT_ALIGN_LEFT / CENTER / RIGHT relative to x */
static void text(int font, int x, int y, int max_w, int align, int fg, int bg, const char * s)
{
    char buf[64];
    expand_symbols(s, buf, sizeof(buf));
    int n = chars_fitting(font, buf, max_w);
    if (n >= 0 && n < (int) sizeof(buf))
        buf[n] = 0;

    int w = string_width(font, buf);
    if (align == FONT_ALIGN_RIGHT)
        x -= w;
    else if (align == FONT_ALIGN_CENTER)
        x -= w / 2;

    draw_string(font, x, y, fg, bg, buf);
}

/* ------------------------------------------------------------------ */
/* icons: 24-unit line drawings scaled to size s (design spec, Home)  */
/* ------------------------------------------------------------------ */

#define U(v) ((v) * s / 24)

static void draw_icon(int icon, int cx, int cy, int s, int c, int bg)
{
    int x0 = cx - s / 2, y0 = cy - s / 2;

    switch (icon)
    {
        case ICON_CAM:
            round_rect_outline(x0 + U(2), y0 + U(7), U(20), U(14), U(2), c, bg);
            thick_line(x0 + U(8),  y0 + U(7), x0 + U(10), y0 + U(4), c);
            thick_line(x0 + U(10), y0 + U(4), x0 + U(14), y0 + U(4), c);
            thick_line(x0 + U(14), y0 + U(4), x0 + U(16), y0 + U(7), c);
            ring(x0 + U(12), y0 + U(14), U(4), c);
            break;

        case ICON_EXP:
        {
            int r = U(9);
            ring(cx, cy, r, c);
            /* right half filled */
            for (int dy = -r; dy <= r; dy++)
                for (int dx = 0; dx <= r; dx++)
                    if (dx * dx + dy * dy <= r * r)
                        bmp_putpixel(cx + dx, cy + dy, c);
            break;
        }

        case ICON_AF:
        {
            int a = U(3), b = U(8), e = U(16), f = U(21);
            thick_line(x0 + a, y0 + b, x0 + a, y0 + a, c); thick_line(x0 + a, y0 + a, x0 + b, y0 + a, c);
            thick_line(x0 + e, y0 + a, x0 + f, y0 + a, c); thick_line(x0 + f, y0 + a, x0 + f, y0 + b, c);
            thick_line(x0 + f, y0 + e, x0 + f, y0 + f, c); thick_line(x0 + f, y0 + f, x0 + e, y0 + f, c);
            thick_line(x0 + b, y0 + f, x0 + a, y0 + f, c); thick_line(x0 + a, y0 + f, x0 + a, y0 + e, c);
            fill_circle(cx, cy, U(2) + 1, c);
            break;
        }

        case ICON_DISP:
            round_rect_outline(x0 + U(2), y0 + U(4), U(20), U(14), U(1) + 1, c, bg);
            thick_line(x0 + U(6), y0 + U(21), x0 + U(18), y0 + U(21), c);
            thick_line(x0 + U(6), y0 + U(9),  x0 + U(14), y0 + U(9),  c);
            thick_line(x0 + U(6), y0 + U(13), x0 + U(18), y0 + U(13), c);
            break;

        case ICON_VID:
            round_rect_outline(x0 + U(2), y0 + U(6), U(14), U(12), U(2), c, bg);
            thick_line(x0 + U(16), y0 + U(10), x0 + U(22), y0 + U(7),  c);
            thick_line(x0 + U(22), y0 + U(7),  x0 + U(22), y0 + U(17), c);
            thick_line(x0 + U(22), y0 + U(17), x0 + U(16), y0 + U(14), c);
            break;

        case ICON_CARD:
            thick_line(x0 + U(6),  y0 + U(2),  x0 + U(15), y0 + U(2),  c);
            thick_line(x0 + U(15), y0 + U(2),  x0 + U(20), y0 + U(7),  c);
            thick_line(x0 + U(20), y0 + U(7),  x0 + U(20), y0 + U(22), c);
            thick_line(x0 + U(20), y0 + U(22), x0 + U(6),  y0 + U(22), c);
            thick_line(x0 + U(6),  y0 + U(22), x0 + U(6),  y0 + U(2),  c);
            thick_line(x0 + U(9),  y0 + U(5),  x0 + U(9),  y0 + U(8),  c);
            thick_line(x0 + U(12), y0 + U(5),  x0 + U(12), y0 + U(8),  c);
            thick_line(x0 + U(15), y0 + U(5),  x0 + U(15), y0 + U(8),  c);
            break;
    }
}

#undef U

/* ------------------------------------------------------------------ */
/* status bar: mode, shots remaining, battery                         */
/* ------------------------------------------------------------------ */

/* The 1100D only reports Canon's battery bars (CONFIG_BATTERY_INFO is off),
 * so the percentage is an estimate in 25% steps. Check the bar count on
 * the camera: if a full battery reports fewer bars, lower this value. */
#define BATTERY_FULL_BARS 3

static int battery_percent(void)
{
    /* 3 bars: 0 -> 25%, 1 -> 50%, 2 -> 75%, 3 -> 100% */
    int bars = COERCE(battery_level_bars, 0, BATTERY_FULL_BARS);
    return (bars + 1) * 100 / (BATTERY_FULL_BARS + 1);
}

static void draw_battery(int x, int y, int pct, int c, int bg)
{
    round_rect_outline(x, y, 34, 16, 2, c, bg);
    fill_rect(x + 34, y + 5, 3, 6, c);
    fill_rect(x + 4, y + 4, MAX(2, 26 * pct / 100), 8, c);
}

static void draw_status(struct studio_colors * k)
{
    char buf[32];
    int pct = battery_percent();

    snprintf(buf, sizeof(buf), "%d%%", pct);
    text(FS, 704, 21, 80, FONT_ALIGN_RIGHT, k->dim, k->bg, buf);
    draw_battery(604, 25, pct, k->dim, k->bg);

    snprintf(buf, sizeof(buf), "%d", avail_shot);
    text(FS, 590, 21, 200, FONT_ALIGN_RIGHT, k->dim, k->bg, buf);
}

/* ------------------------------------------------------------------ */
/* logo and startup screen                                            */
/* ------------------------------------------------------------------ */

/* Magic Bulb logo: a bulb with a four-point star in the glass.
 * s is the height of the whole mark, (cx, cy) its centre. */
void studio_draw_logo(int cx, int cy, int s, int glass, int metal, int bg)
{
    int top = cy - s / 2;
    int r = s * 31 / 100;               /* glass radius */
    int gy = top + r;                   /* glass centre */

    fill_circle(cx, gy, r, glass);

    /* neck: tapers from the glass to the screw base */
    int n0 = gy + r * 70 / 100, n1 = top + s * 76 / 100;
    for (int y = n0; y < n1; y++)
    {
        int h0 = r * 71 / 100, h1 = s * 17 / 100;    /* starts at the glass's own width there */
        int half = h0 - (h0 - h1) * (y - n0) / MAX(n1 - n0, 1);
        fill_rect(cx - half, y, 2 * half, 1, glass);
    }

    /* screw base: two bands and the contact */
    int bw = s * 34 / 100, bh = MAX(s * 6 / 100, 3), gap = MAX(s * 2 / 100, 2);
    int y = n1 + gap;
    fill_round_rect(cx - bw / 2, y, bw, bh, bh / 2, metal);
    y += bh + gap;
    fill_round_rect(cx - bw / 2, y, bw, bh, bh / 2, metal);
    y += bh + gap;
    fill_round_rect(cx - bw / 4, y, bw / 2, bh, bh / 2, metal);

    /* four-point star in the glass */
    int L = r * 62 / 100;
    for (int d = -L; d <= L; d++)
    {
        int w = MAX((L - ABS(d)) * 2 / 9, 1);
        fill_rect(cx - w, gy + d, 2 * w + 1, 1, bg);    /* vertical spike */
        fill_rect(cx + d, gy - w, 1, 2 * w + 1, bg);    /* horizontal spike */
    }
}

void studio_draw_splash(void)
{
    load_fonts();
    fill_rect(0, 0, 720, 480, COLOR_BLACK);
    studio_draw_logo(360, 180, 230, COLOR_ORANGE, COLOR_GRAY(60), COLOR_BLACK);
    text(FL, 360, 324, 600, FONT_ALIGN_CENTER, COLOR_WHITE, COLOR_BLACK, "Magic Bulb");
    text(FS, 360, 380, 600, FONT_ALIGN_CENTER, COLOR_GRAY(60), COLOR_BLACK, "Canon EOS 1100D");

    char copy[48];
    snprintf(copy, sizeof(copy), "\xa9 %d Thomas Melak", current_year());
    text(FS, 360, 430, 600, FONT_ALIGN_CENTER, COLOR_GRAY(45), COLOR_BLACK, copy);
}

/* ------------------------------------------------------------------ */
/* Home                                                               */
/* ------------------------------------------------------------------ */

static void draw_home(struct studio_colors * k)
{
    text(FL, 24, 16, 300, FONT_ALIGN_LEFT, k->ink, k->bg, "Menu");
    draw_status(k);

    for (int i = 0; i < TAB_COUNT; i++)
    {
        int x = 16 + (i % 3) * 232;
        int y = 64 + (i / 3) * 204;
        int sel = (i == home_sel);
        int fill = sel ? k->cursor : k->panel;
        int ink = sel ? k->on_cursor : k->ink;

        fill_round_rect(x, y, 224, 196, 16, fill);
        if (studio_night && !sel)
            round_rect_outline(x, y, 224, 196, 16, k->dim, k->bg);
        draw_icon(tabs[i].icon, x + 112, y + 72, 64, ink, fill);
        text(FL, x + 112, y + 132, 208, FONT_ALIGN_CENTER, ink, fill, tabs[i].name);
    }
}

/* ------------------------------------------------------------------ */
/* tab page                                                           */
/* ------------------------------------------------------------------ */

/* wraps s into up to max_lines lines of max_w pixels */
static void draw_wrapped(int font, int x, int y, int max_w, int line_h, int max_lines, int fg, int bg, const char * s)
{
    char line[64];
    char expanded[256];
    int lines = 0;
    expand_symbols(s, expanded, sizeof(expanded));
    s = expanded;

    while (*s && lines < max_lines)
    {
        while (*s == ' ') s++;
        int n = chars_fitting(font, s, max_w);
        int len = strlen(s);
        if (n <= 0) break;
        if (n < len)
        {
            /* break at the last space that fits */
            int b = n;
            while (b > 0 && s[b] != ' ') b--;
            if (b > 0) n = b;
        }
        snprintf(line, MIN(n + 1, (int) sizeof(line)), "%s", s);
        draw_string(font, x, y + lines * line_h, fg, bg, line);
        s += n;
        lines++;
    }
}

static void draw_page(struct studio_colors * k)
{
    struct studio_page * page = &stack[depth - 1];
    char title[48];
    char name[MENU_MAX_NAME_LEN];
    char value[MENU_MAX_VALUE_LEN];

    snprintf(title, sizeof(title), "%s", page->submenu ? page->submenu->name : tabs[page->tab].name);

    /* back chevron and title */
    thick_line(30, 26, 20, 38, k->dim);
    thick_line(20, 38, 30, 50, k->dim);
    text(FL, 44, 16, 380, FONT_ALIGN_LEFT, k->ink, k->bg, title);
    draw_status(k);

    if (row_count == 0)
    {
        text(FS, 24, 100, 400, FONT_ALIGN_LEFT, k->dim, k->bg, "Nothing here yet.");
    }

    /* rows */
    for (int j = 0; j < ROWS_VISIBLE && page->scroll + j < row_count; j++)
    {
        int i = page->scroll + j;
        int y = 72 + j * 78;
        int sel = (i == page->sel);
        struct menu_display_info info;

        menu_studio_entry_info(rows[i], &info);
        snprintf(name, sizeof(name), "%s", info.name);
        snprintf(value, sizeof(value), "%s", info.value);

        int bg = sel ? k->cursor : k->bg;
        if (sel)
            fill_round_rect(8, y, 432, 70, 10, k->cursor);

        int has_sub = entry_submenu(rows[i]) != 0;
        int val_w = value[0] ? MIN(string_width(FL, value), 200) : 0;
        if (has_sub && !value[0])
            snprintf(value, sizeof(value), ">");

        text(FL, 24, y + 16, 400 - val_w - 16, FONT_ALIGN_LEFT, sel ? k->on_cursor : k->ink, bg, name);
        text(FL, 424, y + 16, 200, FONT_ALIGN_RIGHT, sel ? k->on_cursor : k->ink, bg, value);
    }

    /* scroll bar */
    if (row_count > ROWS_VISIBLE)
    {
        int bar_h = 382 * ROWS_VISIBLE / row_count;
        int bar_y = 72 + 382 * page->scroll / row_count;
        fill_round_rect(444, bar_y, 4, MAX(bar_h, 8), 2, k->dim);
    }

    /* detail panel */
    fill_round_rect(456, 72, 248, 392, 14, k->panel);
    if (studio_night)
        round_rect_outline(456, 72, 248, 392, 14, k->dim, k->bg);

    if (row_count > 0)
    {
        struct menu_entry * entry = rows[page->sel];
        struct menu_display_info info;
        char help[MENU_MAX_HELP_LEN];
        char warning[MENU_MAX_WARNING_LEN];

        menu_studio_entry_info(entry, &info);
        snprintf(name, sizeof(name), "%s", info.name);
        snprintf(value, sizeof(value), "%s", info.value);
        snprintf(help, sizeof(help), "%s", info.help[0] ? info.help : (entry->help ? entry->help : ""));
        snprintf(warning, sizeof(warning), "%s", info.warning);

        /* per-choice help uses \n separators in ML; keep the first line */
        char * nl = strchr(help, '\n');
        if (nl) *nl = 0;

        text(FS, 476, 86, 212, FONT_ALIGN_LEFT, k->dim, k->panel, name);

        int y = 128;
        if (value[0])
        {
            text(FL, 476, y, 212, FONT_ALIGN_LEFT, k->accent, k->panel, value);
            y += 58;
        }

        /* previous, current and next value, for entries with a list of choices */
        if (entry->choices && !entry->select)
        {
            int idx = SELECTED_INDEX(entry);
            int n = NUM_CHOICES(entry);
            for (int d = -1; d <= 1; d++)
            {
                int c = idx + d;
                if (c < 0 || c >= n || !entry->choices[c]) continue;
                char line[48];
                snprintf(line, sizeof(line), "%s%s", d == 0 ? "> " : "  ", entry->choices[c]);
                text(FS, 476, y + (d + 1) * 32, 212, FONT_ALIGN_LEFT, d == 0 ? k->ink : k->dim, k->panel, line);
            }
            y += 108;
        }
        else if (entry_submenu(entry))
        {
            text(FS, 476, y, 212, FONT_ALIGN_LEFT, k->dim, k->panel, "SET to open");
            y += 40;
        }

        const char * body = warning[0] ? warning : help[0] ? help : "SET to change, MENU to go back.";
        draw_wrapped(FS, 476, y, 212, 32, MIN(4, (456 - y) / 32), warning[0] ? k->accent : k->ink, k->panel, body);
    }
}

void studio_display(void)
{
    struct studio_colors k = colors();

    load_fonts();
    fill_rect(0, 0, 720, 480, k.bg);

    if (quick_mode)
    {
        draw_quick(&k);
        return;
    }

    menu_studio_lock();
    build_rows();
    if (depth == 0)
        draw_home(&k);
    else
        draw_page(&k);
    menu_studio_unlock();
}

/* ------------------------------------------------------------------ */
/* keys                                                               */
/* ------------------------------------------------------------------ */

static void push_page(int tab, struct menu * submenu)
{
    if (depth >= MAX_DEPTH)
        return;
    stack[depth] = (struct studio_page) { .tab = tab, .submenu = submenu, .sel = 0, .scroll = 0 };
    depth++;
}

static struct menu_entry * selected_entry(void)
{
    if (depth == 0)
        return 0;
    menu_studio_lock();
    build_rows();
    struct menu_entry * e = row_count ? rows[stack[depth - 1].sel] : 0;
    menu_studio_unlock();
    return e;
}

static void page_move(int delta)
{
    struct studio_page * page = &stack[depth - 1];
    menu_studio_lock();
    build_rows();
    if (row_count)
        page->sel = MOD(page->sel + delta, row_count);
    build_rows();
    menu_studio_unlock();
}

static void page_change(int delta)
{
    struct menu_entry * e = selected_entry();
    if (!e)
        return;
    if (entry_submenu(e))
    {
        if (delta > 0)
            push_page(stack[depth - 1].tab, entry_submenu(e));
        return;
    }
    menu_studio_entry_select(e, delta > 0 ? 0 : 1);
}

static void page_set(void)
{
    struct menu_entry * e = selected_entry();
    if (!e)
        return;
    struct menu * sub = entry_submenu(e);
    if (sub)
        push_page(stack[depth - 1].tab, sub);
    else
        menu_studio_entry_select(e, 0);
}

static void page_q(void)
{
    struct menu_entry * e = selected_entry();
    if (!e)
        return;
    struct menu * sub = entry_submenu(e);
    if (e->select_Q)
        menu_studio_entry_select(e, 2);
    else if (sub)
        push_page(stack[depth - 1].tab, sub);
}

static void quick_close(void)
{
    if (quick_inline)
    {
        quick_inline = 0;
        shoot_screen_redraw = 1;
    }
    else
        gui_stop_menu();
}

static int quick_handle_key(struct event * event)
{
    switch (event->param)
    {
        case BGMT_Q:
    #ifdef BGMT_Q_ALT_
        case BGMT_Q_ALT_:
    #endif
        case BGMT_MENU:
            quick_close();
            return 0;

        case BGMT_PRESS_HALFSHUTTER:
            quick_close();
            return 1;

        case BGMT_PRESS_LEFT:
            quick_sel = MOD(quick_sel - 1, (int) QUICK_COUNT);
            return 0;

        case BGMT_PRESS_RIGHT:
            quick_sel = MOD(quick_sel + 1, (int) QUICK_COUNT);
            return 0;

        case BGMT_PRESS_UP:
            quick_move_row(-1);
            return 0;

        case BGMT_PRESS_DOWN:
            quick_move_row(1);
            return 0;

        case BGMT_WHEEL_LEFT:
        case BGMT_WHEEL_UP:
            quick_change(-1);
            return 0;

        case BGMT_WHEEL_RIGHT:
        case BGMT_WHEEL_DOWN:
            quick_change(1);
            return 0;

        case BGMT_PRESS_SET:
            quick_change(1);
            return 0;

        case BGMT_UNPRESS_SET:
        case BGMT_INFO:
        case BGMT_PLAY:
            return 0;
    }
    return 1;
}

int studio_handle_key(struct event * event)
{
    if (quick_mode)
        return quick_handle_key(event);

    int home = (depth == 0);

    switch (event->param)
    {
        case BGMT_MENU:
            if (home)
                gui_stop_menu();
            else
                depth--;
            return 0;

        case BGMT_PRESS_HALFSHUTTER:
            gui_stop_menu();
            return 1;

        case BGMT_PRESS_UP:
            if (home) home_sel = MOD(home_sel - 3, TAB_COUNT);
            else page_move(-1);
            return 0;

        case BGMT_PRESS_DOWN:
            if (home) home_sel = MOD(home_sel + 3, TAB_COUNT);
            else page_move(1);
            return 0;

        case BGMT_PRESS_LEFT:
            if (home) home_sel = MOD(home_sel - 1, TAB_COUNT);
            else page_change(-1);
            return 0;

        case BGMT_PRESS_RIGHT:
            if (home) home_sel = MOD(home_sel + 1, TAB_COUNT);
            else page_change(1);
            return 0;

        /* main dial: moves on Home, changes the value on a page */
        case BGMT_WHEEL_LEFT:
        case BGMT_WHEEL_UP:
            if (home) home_sel = MOD(home_sel - 1, TAB_COUNT);
            else page_change(-1);
            return 0;

        case BGMT_WHEEL_RIGHT:
        case BGMT_WHEEL_DOWN:
            if (home) home_sel = MOD(home_sel + 1, TAB_COUNT);
            else page_change(1);
            return 0;

        case BGMT_PRESS_SET:
            if (home) push_page(home_sel, 0);
            else page_set();
            return 0;

        case BGMT_UNPRESS_SET:
            return 0;   /* keep Canon's dialog underneath from redrawing */

        case BGMT_Q:
            if (!home) page_q();
            return 0;

        case BGMT_INFO:
        case BGMT_PLAY:
            return 0;   /* reserved for later phases; never fall through to Canon */
    }

    return 1;
}

/* ------------------------------------------------------------------ */
/* key router: buttons that would open Canon's screens                */
/* ------------------------------------------------------------------ */

static void open_quick(int sel)
{
    if (sel >= 0)
        quick_sel = sel;

    /* In photo mode the Quick screen is the shooting screen with a cursor.
     * Opening a menu would bring up Canon's menu underneath, which showed
     * through while values changed; here Canon's screen stays held. */
    if (studio_owns_screen())
    {
        quick_inline = 1;
        shoot_screen_redraw = 1;
        studio_shoot_screen_tick(1);
        return;
    }

    quick_pending = 1;
    gui_open_menu();
}

int handle_studio_router(struct event * event)
{
    if (IS_FAKE(event))
        return 1;

#ifdef CONFIG_MENU_WITH_AV
    /* Av held: the dial changes aperture (M) or exposure compensation */
    {
        extern int update_bgmt_av_status(struct event * event);
        int av = update_bgmt_av_status(event);
        if (av >= 0 && av != av_held)
        {
            av_held = av;
            lens_display_set_dirty();
        }
    }
#endif

    if (gui_menu_shown() || gui_state != GUISTATE_IDLE)
        return 1;

    /* a half-press with a Magic Bulb timer chosen starts the countdown on release */
    if (event->param == BGMT_PRESS_HALFSHUTTER && timer_seconds() && !timer_left)
    {
        if (quick_inline)
            quick_close();
        timer_start();
        return 1;   /* Canon still focuses */
    }

    /* the Quick cursor on the shooting screen takes every key while it's up */
    if (quick_inline)
    {
        if (!studio_owns_screen())
        {
            quick_inline = 0;
            return 1;
        }
        if (event->param == BGMT_PLAY)
        {
            quick_close();
            return 1;
        }
        int ret = quick_handle_key(event);
        if (ret == 0)
        {
            /* the cursor moves now; changed values are picked up as they arrive */
            shoot_screen_redraw = 1;
            studio_shoot_screen_tick(1);
        }
        return ret;
    }

    if (event->param == BGMT_MENU)
    {
        quick_pending = 0;
        gui_open_menu();
        return 0;
    }

    /* Q opens Magic Bulb's Quick screen instead of Canon's.
     * In Live View the 1100D sends a second code for Q. */
    if (event->param == BGMT_Q
    #ifdef BGMT_Q_ALT_
        || event->param == BGMT_Q_ALT_
    #endif
    )
    {
        open_quick(-1);
        return 0;
    }

    /* Live View keeps its own use of the other buttons (moving the AF point) */
    if (lv)
        return 1;

    /* In photo mode Canon's cross keys and SET open its own setting
     * screens; open the Quick screen on the same setting instead. */
    switch (event->param)
    {
        case BGMT_PRESS_UP:     open_quick(2); return 0;   /* ISO */
        case BGMT_PRESS_DOWN:   open_quick(4); return 0;   /* WB */
        case BGMT_PRESS_LEFT:   open_quick(7); return 0;   /* drive */
        case BGMT_PRESS_RIGHT:  open_quick(9); return 0;   /* AF */
        case BGMT_PRESS_SET:    open_quick(-1); return 0;
        case BGMT_UNPRESS_SET:  return 0;

        /* DISP: Canon cycles its own screens; Magic Bulb turns the screen off and on */
        case BGMT_INFO:
            if (DISPLAY_IS_ON)
                display_off();
            else
            {
                display_on();
                shoot_screen_redraw = 1;
            }
            return 0;
    }

    return 1;
}

/* ------------------------------------------------------------------ */
/* Studio's own menu entries                                          */
/* ------------------------------------------------------------------ */

/* Drive mode: ML already changes this property safely (lens_set_drivemode) */
/* Drive positions: Canon's drive modes plus Magic Bulb's timers, which
 * run with Canon's drive on Single so the countdown can be shown. */
enum { DP_SINGLE, DP_CONT, DP_T2, DP_T10, DP_TCUSTOM, DP_REMOTE, DP_T10C, DP_COUNT };
static const int dp_canon[DP_COUNT] = {
    DRIVE_SINGLE, DRIVE_CONTINUOUS, DRIVE_SINGLE, DRIVE_SINGLE, DRIVE_SINGLE,
    DRIVE_SELFTIMER_REMOTE, DRIVE_SELFTIMER_CONTINUOUS,
};
static const int dp_timer[DP_COUNT] = { 0, 0, 2, 10, -1, 0, 0 };

static int drive_pos(void)
{
    switch (drive_mode)
    {
        case DRIVE_SINGLE:
            return studio_timer == 2 ? DP_T2 : studio_timer == 10 ? DP_T10 : studio_timer < 0 ? DP_TCUSTOM : DP_SINGLE;
        case DRIVE_CONTINUOUS:           return DP_CONT;
        case DRIVE_SELFTIMER_REMOTE:     return DP_REMOTE;
        case DRIVE_SELFTIMER_2SEC:       return DP_T2;
        case DRIVE_SELFTIMER_CONTINUOUS: return DP_T10C;
    }
    return -1;
}

static void drive_set_pos(int p)
{
    studio_timer = dp_timer[p];
    if (drive_mode != dp_canon[p])
        lens_set_drivemode(dp_canon[p]);
}

static void drive_step(int delta)
{
    int p = drive_pos();
    drive_set_pos(p < 0 ? DP_SINGLE : MOD(p + delta, DP_COUNT));
}

/* seconds the timer counts, or 0 if no Magic Bulb timer is on */
static int timer_seconds(void)
{
    if (drive_mode != DRIVE_SINGLE || !studio_timer)
        return 0;
    return studio_timer > 0 ? studio_timer : studio_timer_custom;
}

static const char * drive_text(int p, int shrt)
{
    static char buf[24];
    static const char * const lng[DP_COUNT] = { "Single", "Continuous", "Timer 2s", "Timer 10s", 0, "Remote (10s)", "10s + continuous" };
    static const char * const sht[DP_COUNT] = { "Single", "Cont.", "2s", "10s", 0, "Remote", "10s+C" };
    if (p < 0)
        return "?";
    if (p == DP_TCUSTOM)
    {
        int t = studio_timer_custom;
        if (t >= 60 && t % 60 == 0)
            snprintf(buf, sizeof(buf), shrt ? "%dm" : "Timer %d min", t / 60);
        else
            snprintf(buf, sizeof(buf), shrt ? "%ds" : "Timer %ds", t);
        return buf;
    }
    return shrt ? sht[p] : lng[p];
}

static MENU_SELECT_FUNC(drive_select)
{
    drive_step(delta);
}

static const int timer_choices[] = { 3, 5, 15, 20, 30, 45, 60, 90, 120, 180, 300, 600 };

static MENU_SELECT_FUNC(timer_custom_select)
{
    int i = 0;
    while (i < COUNT(timer_choices) - 1 && timer_choices[i] < studio_timer_custom)
        i++;
    studio_timer_custom = timer_choices[MOD(i + delta, COUNT(timer_choices))];
    /* choosing a time also selects the custom timer */
    drive_set_pos(DP_TCUSTOM);
}

static MENU_UPDATE_FUNC(timer_custom_update)
{
    int t = studio_timer_custom;
    if (t >= 60 && t % 60 == 0)
        MENU_SET_VALUE("%d min", t / 60);
    else
        MENU_SET_VALUE("%d s", t);
}

static MENU_UPDATE_FUNC(drive_update)
{
    int p = drive_pos();
    if (p >= 0)
        MENU_SET_VALUE("%s", drive_text(p, 0));
    else
        MENU_SET_VALUE("Other (%d)", drive_mode);
}

static MENU_SELECT_FUNC(metering_select)
{
    metering_change(delta);
}

static MENU_SELECT_FUNC(af_mode_select)
{
    af_change(delta);
}

static MENU_UPDATE_FUNC(metering_update)
{
    switch (metering_mode)
    {
        case 3:  MENU_SET_VALUE("Evaluative"); break;
        case 4:  MENU_SET_VALUE("Partial"); break;
        case 5:  MENU_SET_VALUE("Center"); break;
        default: MENU_SET_VALUE("%d", metering_mode); break;
    }
}

static MENU_UPDATE_FUNC(af_mode_update)
{
    switch (af_mode)
    {
        case 0:  MENU_SET_VALUE("One Shot"); break;
        case 1:  MENU_SET_VALUE("AI Servo"); break;
        case 2:  MENU_SET_VALUE("AI Focus"); break;
        case 3:  MENU_SET_VALUE("Manual"); MENU_SET_WARNING(MENU_WARN_NOT_WORKING, "Set the lens switch to AF first."); break;
        default: MENU_SET_VALUE("%d", af_mode); break;
    }
}

static struct menu_entry studio_shoot_menu[2] = {
    {
        .name   = "Drive mode",
        .select = drive_select,
        .update = drive_update,
        .help   = "Single, continuous or self-timer.",
    },
    {
        .name   = "Custom timer",
        .select = timer_custom_select,
        .update = timer_custom_update,
        .help   = "Self-timer length. Half-press, then let go to start.",
    },
};

static struct menu_entry studio_expo_menu[1] = {
    {
        .name   = "Metering",
        .select = metering_select,
        .update = metering_update,
        .help   = "Evaluative, partial or center-weighted.",
    },
};

static struct menu_entry studio_focus_menu[1] = {
    {
        .name   = "AF mode",
        .select = af_mode_select,
        .update = af_mode_update,
        .help   = "One Shot, AI Servo or AI Focus.",
    },
};

static struct menu_entry studio_display_menu[1] = {
    {
        .name   = "Night red",
        .priv   = &studio_night,
        .max    = 1,
        .help   = "Turns every screen red on black, for astro.",
    },
};

static struct menu_entry * find_entry(const char * menu_name, const char * entry_name)
{
    struct menu * m = find_menu(menu_name, 0);
    if (!m)
        return 0;
    for (struct menu_entry * e = m->children; e; e = e->next)
        if (e->name && streq(e->name, entry_name))
            return e;
    return 0;
}

static const char * metering_name(void)
{
    switch (metering_mode)
    {
        case 3:  return "Eval";
        case 4:  return "Partial";
        case 5:  return "Center";
        default: return "?";
    }
}

static const char * af_name(void)
{
    /* the lens switch wins over the AF mode */
    char mf[8] = "";
    lvinfo_get_value("AF/MF", mf, sizeof(mf));
    if (streq(mf, "MF"))
        return "Manual";

    static char raw[12];
    switch (af_mode)
    {
        case 0:  return "One Shot";
        case 1:  return "AI Servo";
        case 2:  return "AI Focus";
        case 3:  return "Manual";
        default:
            /* a value not seen yet: show it, so it can be added */
            snprintf(raw, sizeof(raw), "AF %d", af_mode);
            return raw;
    }
}

static const char * drive_short(void)
{
    return drive_text(drive_pos(), 1);
}

/* text shown for item i */
static void quick_value(int i, char * buf, int size)
{
    const struct quick_item * q = &quick_items[i];
    buf[0] = 0;

    if (q->lvinfo)
        lvinfo_get_value(q->lvinfo, buf, size);

    if (!buf[0] && q->kind == QK_MENU)
    {
        struct menu_entry * e = find_entry(q->menu, q->entry);
        if (e)
        {
            struct menu_display_info info;
            menu_studio_lock();
            menu_studio_entry_info(e, &info);
            menu_studio_unlock();
            snprintf(buf, size, "%s", info.value);
        }
    }

    if (i == 7)  snprintf(buf, size, "%s", drive_short());
    if (i == 8)  snprintf(buf, size, "%s", metering_name());
    if (i == 9)  snprintf(buf, size, "%s", af_name());

    /* the hero tiles already say ISO */
    char tmp[32];
    expand_symbols(buf, tmp, sizeof(tmp));
    const char * v = tmp;
    if (i == 2 && strncmp(v, "ISO", 3) == 0)
        for (v += 3; *v == ' '; v++);
    if (i == 4 && streq(v, "AutoWB"))
        v = "Auto";
    snprintf(buf, size, "%s", v[0] ? v : "-");
}

/* exposure compensation, in thirds of a stop (Canon stores 1/8 EV) */
static int ec_thirds(void)
{
    int ae = lens_info.ae;
    return ae >= 0 ? (ae * 3 + 4) / 8 : -((-ae * 3 + 4) / 8);
}

static void ec_change(int delta)
{
    int t = COERCE(ec_thirds() + delta, -15, 15);
    int ae = t >= 0 ? (t * 8 + 1) / 3 : -((-t * 8 + 1) / 3);
    lens_set_ae(ae);
}

/* ------------------------------------------------------------------ */
/* settings Canon only offered on its own screens                     */
/* ------------------------------------------------------------------ */

/* Only values Canon itself uses on this generation of cameras are ever
 * written, and only when the current value is one of them; anything
 * unexpected is left alone instead of guessed. */

static int value_index(const int * values, int n, int v)
{
    for (int i = 0; i < n; i++)
        if (values[i] == v)
            return i;
    return -1;
}

/* next value in the list, or -1 if the current one isn't known */
static int cycle_value(const int * values, int n, int current, int delta)
{
    int i = value_index(values, n, current);
    return i < 0 ? -1 : values[MOD(i + delta, n)];
}

static const int metering_values[] = { 3, 4, 5 };   /* evaluative, partial, center */

static const int af_values[] = { 0, 1, 2 };         /* One Shot, AI Servo, AI Focus */

static const int quality_values[] = {
    PICQ_LARGE_FINE, PICQ_LARGE_COARSE, PICQ_MED_FINE, PICQ_MED_COARSE,
    PICQ_SMALL_FINE, PICQ_SMALL_COARSE, PICQ_RAW_JPG_LARGE_FINE, PICQ_RAW,
};


#ifndef STUDIO_HOST
/* ALO is a small buffer (actual and chosen setting, M-mode flag);
 * keep a copy so a change writes back exactly what Canon gave us */
static uint8_t alo_buf[16];
static unsigned alo_len = 0;
PROP_HANDLER(PROP_ALO)
{
    alo_len = MIN(len, sizeof(alo_buf));
    memcpy(alo_buf, buf, alo_len);
}

/* registered so their length is known when quality is written */
PROP_HANDLER(PROP_PIC_QUALITY2) {}
PROP_HANDLER(PROP_PIC_QUALITY3) {}
#endif

static void set_int_prop(unsigned prop, int v)
{
    prop_request_change(prop, &v, 4);
}

static void metering_change(int delta)
{
    int v = cycle_value(metering_values, COUNT(metering_values), metering_mode, delta);
    if (v >= 0)
        set_int_prop(PROP_METERING_MODE, v);
}

static void af_change(int delta)
{
    /* manual focus is set on the lens switch */
    int v = cycle_value(af_values, COUNT(af_values), af_mode, delta);
    if (v >= 0)
        set_int_prop(PROP_AF_MODE, v);
}

static void quality_change(int delta)
{
    int v = cycle_value(quality_values, COUNT(quality_values), pic_quality, delta);
    if (v < 0)
        return;
    set_int_prop(PROP_PIC_QUALITY, v);
    set_int_prop(PROP_PIC_QUALITY2, v);
    set_int_prop(PROP_PIC_QUALITY3, v);
}

static void alo_change(int delta)
{
#ifndef STUDIO_HOST
    if (alo_len < 2 || alo_buf[1] > ALO_OFF)
        return;
    uint8_t b[16];
    memcpy(b, alo_buf, alo_len);
    b[0] = b[1] = MOD(b[1] + delta, 4);
    prop_request_change(PROP_ALO, b, alo_len);
#else
    (void) delta;
#endif
}

static void quick_change(int delta)
{
    const struct quick_item * q = &quick_items[quick_sel];
    switch (q->kind)
    {
        case QK_MENU:
        {
            struct menu_entry * e = find_entry(q->menu, q->entry);
            if (e) menu_studio_entry_select(e, delta > 0 ? 0 : 1);
            break;
        }
        case QK_EC:
            ec_change(delta);
            break;
        case QK_DRIVE:
            drive_step(delta);
            break;
        case QK_QUALITY:  quality_change(delta);  break;
        case QK_METERING: metering_change(delta); break;
        case QK_AF:       af_change(delta);       break;
        case QK_ALO:      alo_change(delta);      break;
    }
}

static void quick_move_row(int dir)
{
    int r = 0;
    for (int k = 0; k < 4; k++)
        if (quick_sel >= quick_rows[k][0] && quick_sel < quick_rows[k][1])
            r = k;
    int col = quick_sel - quick_rows[r][0];
    int nr = MOD(r + dir, 4);
    int n = quick_rows[nr][1] - quick_rows[nr][0];
    /* keep roughly the same horizontal position */
    int w = quick_rows[r][1] - quick_rows[r][0];
    int ncol = w > 1 ? col * n / w : n / 2;
    quick_sel = quick_rows[nr][0] + MIN(ncol, n - 1);
}

static void draw_mode_badge(struct studio_colors * k, int x, int y)
{
    char mode[8];
    snprintf(mode, sizeof(mode), "%s", get_shootmode_name_short(shooting_mode));
    int w = MAX(string_width(FL, mode) + 28, 72);
    fill_round_rect(x, y, w, 48, 12, k->accent);
    text(FL, x + w / 2, y + 6, w, FONT_ALIGN_CENTER, k->on_cursor, k->accent, mode);
}

static void draw_ec_scale(struct studio_colors * k, int y, int sel)
{
    int x0 = 72, x1 = 648;
    int bg = sel ? k->panel : k->bg;
    if (sel)
        fill_round_rect(16, y - 6, 688, 76, 14, k->panel);
    if (sel)
        round_rect_outline(16, y - 6, 688, 76, 14, k->cursor, k->panel);

    int cy = y + 24;
    /* exposure compensation; the 1100D ignores it in M, so it's dimmed there */
    int manual = (shooting_mode == SHOOTMODE_M);
    text(FS, 18, cy - 15, 50, FONT_ALIGN_LEFT, k->dim, bg, "EV");
    fill_rect(x0, cy, x1 - x0, 2, k->dim);
    for (int t = -9; t <= 9; t++)
    {
        int x = x0 + (x1 - x0) * (t + 9) / 18;
        int major = (t % 3 == 0);
        fill_rect(x - 1, cy - (major ? 10 : 5), 3, major ? 22 : 12, major ? k->ink : k->dim);
        if (major)
        {
            char lbl[4];
            snprintf(lbl, sizeof(lbl), t > 0 ? "+%d" : "%d", t / 3);
            text(FS, x, cy + 14, 60, FONT_ALIGN_CENTER, k->dim, bg, lbl);
        }
    }

    /* marker: an orange triangle above the scale */
    int t = COERCE(ec_thirds(), -9, 9);
    int mx = x0 + (x1 - x0) * (t + 9) / 18;
    for (int r = 0; r < 12; r++)
        fill_rect(mx - 12 + r, cy - 24 + r, 25 - 2 * r, 1, manual ? k->dim : k->accent);
}

static void timer_text(int left, char * buf, int size)
{
    if (left >= 60)
        snprintf(buf, size, "%d:%02d", left / 60, left % 60);
    else
        snprintf(buf, size, "%d", left);
}

/* the self-timer countdown: a panel with the seconds left in large type */
static void draw_countdown(struct studio_colors * k, int x, int y, int w, int h, int left)
{
    char n[12];
    timer_text(left, n, sizeof(n));
    fill_round_rect(x, y, w, h, 18, k->accent);
    text(FS, x + w / 2, y + 14, w - 20, FONT_ALIGN_CENTER, k->on_cursor, k->accent, "Self-timer");
    int big = mbf_fonts[FX].height && string_width(FX, n) <= w - 20 ? FX : FH;
    int fh = big == FX ? 120 : 56;
    text(big, x + w / 2, y + (h - fh) / 2, w - 20, FONT_ALIGN_CENTER, k->on_cursor, k->accent, n);
    text(FS, x + w / 2, y + h - 44, w - 20, FONT_ALIGN_CENTER, k->on_cursor, k->accent, "Half-press to cancel");
}

static void draw_shoot_layout(struct studio_colors * k, int cursor)
{
    char v[32];

    draw_mode_badge(k, 16, 12);
    draw_status(k);

    /* hero tiles: shutter, aperture, ISO */
    for (int i = 0; i < 3; i++)
    {
        int x = 16 + i * 232, y = 72;
        int sel = (cursor == i);
        int fill = sel ? k->cursor : k->panel;
        fill_round_rect(x, y, 224, 136, 16, fill);
        text(FS, x + 18, y + 12, 190, FONT_ALIGN_LEFT, sel ? k->on_cursor : k->dim, fill, quick_items[i].label);
        quick_value(i, v, sizeof(v));
        int f = string_width(FH, v) <= 196 ? FH : FL;
        text(f, x + 18, y + (f == FH ? 56 : 70), 196, FONT_ALIGN_LEFT, sel ? k->on_cursor : k->ink, fill, v);
    }

    draw_ec_scale(k, 222, cursor == 3);

    /* chips */
    for (int i = 4; i < (int) QUICK_COUNT; i++)
    {
        int c = (i - 4) % 4, r = (i - 4) / 4;
        int x = 16 + c * 174, y = 306 + r * 88;
        int sel = (cursor == i);
        int fill = sel ? k->cursor : k->panel;
        fill_round_rect(x, y, 166, 80, 12, fill);
        text(FS, x + 14, y + 8, 140, FONT_ALIGN_LEFT, sel ? k->on_cursor : k->dim, fill, quick_items[i].label);
        quick_value(i, v, sizeof(v));
        text(FS, x + 14, y + 42, 140, FONT_ALIGN_LEFT, sel ? k->on_cursor : k->ink, fill, v);
    }

    if (timer_left > 0)
        draw_countdown(k, 16, 72, 688, 218, timer_left);
}

static void draw_quick(struct studio_colors * k)
{
    draw_shoot_layout(k, quick_sel);
}

/* Hiding Canon's screen: hold its front buffer and, where the camera
 * allows it, show Magic Bulb's own buffer so Canon draws off screen. */
static void hold_canon_screen(void)
{
    canon_gui_disable_front_buffer();
    screen_own_take();
}

static void give_back_canon_screen(int redraw)
{
    screen_own_release();
    canon_gui_enable_front_buffer(redraw);
}

/* Canon's INFO screen is replaced while the camera is idle in photo mode:
 * Canon keeps drawing it off screen (its front buffer is held), and the
 * shooting screen is drawn in its place. Called from the shoot task. */
static int shoot_screen_owned = 0;
static volatile int splash_showing = 0;   /* the startup screen owns the display */

void studio_shoot_screen_tick(int show)
{
    if (splash_showing)
        return;

    static int hide_since = 0;
    if (!show)
    {
        if (!shoot_screen_owned)
            return;

        /* screen off (DISP): keep holding it, nothing to give back */
        if (!DISPLAY_IS_ON && !lv && !gui_menu_shown())
            return;

        /* a moment away from idle (half-press, a shot being saved) should
         * not let Canon's screen flash in; give it back only after 600 ms.
         * The menu and Live View take over right away. */
        int now = get_ms_clock();
        if (!hide_since)
            hide_since = now;
        if (!lv && !gui_menu_shown() && now - hide_since < 600)
            return;

        hide_since = 0;
        shoot_screen_owned = 0;
        quick_inline = 0;
        /* the menu holds Canon's front buffer itself; giving it back
         * here made Canon's screen flash through the menu */
        if (!gui_menu_shown())
            give_back_canon_screen(1);
        return;
    }
    hide_since = 0;

    int first = !shoot_screen_owned || shoot_screen_redraw;
    shoot_screen_redraw = 0;
    if (!shoot_screen_owned)
    {
        hold_canon_screen();
        shoot_screen_owned = 1;
    }

    /* redraw only when something shown has changed (or every 2 s), to avoid flicker */
    static uint32_t last_sum = 0;
    static int last_draw = 0;
    char v[32];
    uint32_t sum = 5381 + shooting_mode * 31 + avail_shot * 17 + battery_level_bars * 7 + lens_info.ae + studio_night * 3
                 + (quick_inline ? 1000 + quick_sel : 0) + timer_left * 7919;
    for (int i = 0; i < (int) QUICK_COUNT; i++)
    {
        quick_value(i, v, sizeof(v));
        for (char * c = v; *c; c++)
            sum = sum * 33 + (unsigned char) *c;
    }
    int now = get_ms_clock();
    if (!first && sum == last_sum && now - last_draw < 2000)
        return;
    last_sum = sum;
    last_draw = now;

    struct studio_colors k = colors();
    load_fonts();
    BMP_LOCK(
        frame_begin();
        fill_rect(0, 0, 720, 480, k.bg);
        draw_shoot_layout(&k, quick_inline ? quick_sel : -1);
        frame_end();
    )
}

int studio_owns_screen(void)
{
    return shoot_screen_owned && !lv && !gui_menu_shown();
}

void studio_request_redraw(void)
{
    shoot_screen_redraw = 1;
}

int studio_on_menu_close(void)
{
    if (lv || !DISPLAY_IS_ON || gui_state != GUISTATE_IDLE)
        return 0;
    /* the menu still holds Canon's screen; keep holding it and draw ours */
    shoot_screen_owned = 1;
    shoot_screen_redraw = 1;
    studio_shoot_screen_tick(1);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Live View: Canon's overlay held, AF frame drawn by Magic Bulb      */
/* ------------------------------------------------------------------ */

static int lv_owned = 0;
static int lv_redraw = 0;

int studio_owns_lv(void)
{
    return lv_owned && lv && !gui_menu_shown();
}

#ifndef STUDIO_HOST
static int af_x = -1, af_y, af_w, af_h;

static void af_frame_outline(int x, int y, int w, int h, int color)
{
    for (int t = 0; t < 2; t++)
    {
        fill_rect(x + t, y + t, w - 2 * t, 1, color);
        fill_rect(x + t, y + h - 1 - t, w - 2 * t, 1, color);
        fill_rect(x + t, y + t, 1, h - 2 * t, color);
        fill_rect(x + w - 1 - t, y + t, 1, h - 2 * t, color);
    }
}

/* Canon drew the AF frame in its overlay; with that held, draw it here */
static void draw_af_frame(void)
{
    int cx, cy, w, h;
    get_afframe_pos(os.x_ex, os.y_ex, &cx, &cy);
    get_afframe_size(os.x_ex, os.y_ex, &w, &h);
    if (w < 8 || h < 8)
        w = h = 80;
    int x = os.x0 + cx - w / 2, y = os.y0 + cy - h / 2;
    x = COERCE(x, os.x0, os.x_max - w);
    y = COERCE(y, os.y0, os.y_max - h);

    if (x == af_x && y == af_y && w == af_w && h == af_h && !lv_redraw)
        return;
    BMP_LOCK(
        if (af_x >= 0)
            af_frame_outline(af_x, af_y, af_w, af_h, COLOR_EMPTY);
        af_frame_outline(x, y, w, h, COLOR_WHITE);
    )
    af_x = x; af_y = y; af_w = w; af_h = h;
}
#endif

void studio_lv_tick(int show)
{
    if (splash_showing)
        return;

    if (!show)
    {
        if (!lv_owned)
            return;
        lv_owned = 0;
        /* the menu holds Canon's front buffer itself */
        if (lv && !gui_menu_shown())
            give_back_canon_screen(1);
        return;
    }

    if (!lv_owned)
    {
        /* Canon's half-press bar and icons stay off screen from here on */
        hold_canon_screen();
        lv_owned = 1;
        lv_redraw = 1;
#ifndef STUDIO_HOST
        af_x = -1;
#endif
    }
#ifndef STUDIO_HOST
    draw_af_frame();
#endif
    lv_redraw = 0;
}

/* ------------------------------------------------------------------ */
/* self-timer                                                         */
/* ------------------------------------------------------------------ */

#define LV_TIMER_X 210
#define LV_TIMER_Y 110
#define LV_TIMER_W 300
#define LV_TIMER_H 220

static void timer_show(int left)
{
    timer_left = left;
    if (lv)
    {
        struct studio_colors k = colors();
        load_fonts();
        BMP_LOCK(
            if (left > 0)
                draw_countdown(&k, LV_TIMER_X, LV_TIMER_Y, LV_TIMER_W, LV_TIMER_H, left);
            else
                fill_rect(LV_TIMER_X, LV_TIMER_Y, LV_TIMER_W, LV_TIMER_H, COLOR_EMPTY);
        )
        if (left <= 0)
            redraw();   /* bring back the grid and the AF frame */
    }
    else
    {
        shoot_screen_redraw = 1;
        studio_shoot_screen_tick(1);
    }
}

/* started by a half-press: counts once the button is let go, then shoots.
 * A half-press during the count cancels it. */
static void timer_task(void * unused)
{
    while (get_halfshutter_pressed())
        msleep(20);

    int total = timer_seconds() * 1000;
    if (total <= 0)
        return;
    int t0 = get_ms_clock();
    int shown = -1;
    for (;;)
    {
        int left_ms = total - (get_ms_clock() - t0);
        if (left_ms <= 0)
            break;
        if (get_halfshutter_pressed() || gui_menu_shown())
        {
            timer_show(0);
            while (get_halfshutter_pressed())
                msleep(20);
            return;
        }
        int left = (left_ms + 999) / 1000;
        if (left != shown)
        {
            timer_show(left);
            shown = left;
        }
        msleep(20);
    }
    timer_show(0);
    /* focus was set by the half-press that started the timer */
    lens_take_picture(64, AF_DISABLE);
}

static void timer_start(void)
{
    if (timer_left > 0)
        return;
    timer_left = timer_seconds();   /* marks it running until the task shows the count */
    task_create("studio_timer", 0x1c, 0x1000, timer_task, 0);
}

/* ------------------------------------------------------------------ */
/* Live View bars                                                     */
/* ------------------------------------------------------------------ */

/* draws items[] spread across a bar; first one left-aligned, last one right-aligned */
static void draw_bar(int y, const char * const * names, const int * bright_in, const int * hl_in, int count, struct studio_colors * k)
{
    char vals[10][24];
    int widths[10], bright[10], hl[10], total = 0, n = 0;
    for (int i = 0; i < count && n < 10; i++)
    {
        char raw[24];
        lvinfo_get_value(names[i], raw, sizeof(raw));
        expand_symbols(raw, vals[n], sizeof(vals[n]));
        if (!vals[n][0])
            continue;
        widths[n] = string_width(FS, vals[n]);
        total += widths[n];
        bright[n] = bright_in[i];
        hl[n] = hl_in ? hl_in[i] : 0;
        n++;
    }

    fill_rect(0, y, 720, 36, COLOR_BLACK);
    if (n == 0)
        return;
    int gap = n > 1 ? MAX((720 - 32 - total) / (n - 1), 8) : 0;
    int x = 16;
    for (int i = 0; i < n; i++)
    {
        if (hl[i])
        {
            /* the setting the main dial changes */
            fill_round_rect(x - 6, y + 1, widths[i] + 12, 34, 8, k->accent);
            text(FS, x, y + 4, 720 - x, FONT_ALIGN_LEFT, k->on_cursor, k->accent, vals[i]);
        }
        else
            text(FS, x, y + 4, 720 - x, FONT_ALIGN_LEFT, bright[i] ? k->ink : k->dim, COLOR_BLACK, vals[i]);
        x += widths[i] + gap;
    }
}

/* what the main dial changes right now, from the mode and the Av button */
#define DIAL_SHUTTER  1
#define DIAL_APERTURE 2
#define DIAL_EC       4

static int dial_target(void)
{
    switch (shooting_mode)
    {
        case SHOOTMODE_M:  return av_held ? DIAL_APERTURE : DIAL_SHUTTER;
        case SHOOTMODE_TV: return av_held ? DIAL_EC : DIAL_SHUTTER;
        case SHOOTMODE_AV: return av_held ? DIAL_EC : DIAL_APERTURE;
        case SHOOTMODE_P:  return av_held ? DIAL_EC : DIAL_SHUTTER | DIAL_APERTURE;
        default:           return 0;
    }
}

void studio_draw_lv_bars(int top, int bottom)
{
    struct studio_colors k = colors();
    load_fonts();

    if (top)
    {
        static const char * const names[] = { "Clock", "Pic Quality", "Temperature", "Free space", "Battery" };
        int bright[] = { 0, 1, 0, 0, 1 };
        draw_bar(get_ml_topbar_pos(), names, bright, 0, COUNT(names), &k);
    }
    if (bottom)
    {
        static const char * const names[] = {
            "Mode", "Focal len", "Aperture", "Shutter", "ISO", "White Balance", "AF/MF", "Exposure Compensation",
        };
        int bright[] = { 1, 0, 1, 1, 1, 0, 0, 0 };
        int dial = dial_target();
        int hl[] = { 0, 0, !!(dial & DIAL_APERTURE), !!(dial & DIAL_SHUTTER), 0, 0, 0, !!(dial & DIAL_EC) };
        draw_bar(MIN(get_ml_bottombar_pos(), 480 - 36), names, bright, hl, COUNT(names), &k);
    }
}

/* shows the startup screen once the camera's own screen is up */
static void studio_splash_task()
{
    splash_showing = 1;

    /* Canon draws its INFO screen the moment the display turns on. Hold
     * its front buffer from the start (and keep holding it: Canon's start-up
     * may release it), with the logo already drawn, so the logo is the
     * first thing on the screen. */
    int drawn = 0;
    for (int t = 0; t < 6000 && !gui_menu_shown(); t += 20)
    {
        canon_gui_disable_front_buffer();
        if (!drawn)
        {
            BMP_LOCK( frame_begin(); studio_draw_splash(); frame_end(); )
            drawn = 1;
            screen_own_take();      /* the logo is copied over, so no flash */
        }
        screen_own_tick();
        if (DISPLAY_IS_ON && gui_state == GUISTATE_IDLE)
            break;
        msleep(20);
    }

    /* Canon may have cleared the overlay while starting; same pixels, so no flash */
    if (!gui_menu_shown())
        BMP_LOCK( frame_begin(); studio_draw_splash(); frame_end(); )

    for (int t = 0; t < 1500 && !gui_menu_shown(); t += 20)
    {
        canon_gui_disable_front_buffer();
        screen_own_tick();
        msleep(20);
    }

    splash_showing = 0;

    if (gui_menu_shown())
        return;

    /* in photo mode the shooting screen takes over without Canon's screen in between */
    if (!lv && display_idle())
    {
        shoot_screen_redraw = 1;
        studio_shoot_screen_tick(1);
    }
    else
    {
        give_back_canon_screen(1);
    }
}

/* Called with the shooting-screen ticks. Keeps Magic Bulb's buffer on
 * screen while one of its screens is up, and gives the screen back when
 * none is (playback, Canon's warnings, AF point selection, movie mode). */
void studio_screen_own_tick(void)
{
    if (splash_showing)
        return;

    if (shoot_screen_owned || lv_owned || gui_menu_shown())
        screen_own_tick();
    else
        screen_own_release();
}

static void studio_init()
{
    menu_add("Shoot",   studio_shoot_menu,   COUNT(studio_shoot_menu));
    menu_add("Expo",    studio_expo_menu,    COUNT(studio_expo_menu));
    menu_add("Focus",   studio_focus_menu,   COUNT(studio_focus_menu));
    menu_add("Display", studio_display_menu, COUNT(studio_display_menu));
}

INIT_FUNC(__FILE__, studio_init);

TASK_CREATE("splash_task", studio_splash_task, 0, 0x1e, 0x1000);
