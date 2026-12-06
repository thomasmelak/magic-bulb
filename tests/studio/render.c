#include <ctype.h>
/*
 * Off-camera renderer for Studio (src/studio.c).
 *
 * Builds studio.c on the host against small stubs, fills a few ML-style
 * menus with sample entries, presses keys and writes each screen as a
 * 720x480 PPM using the ML palette and the RBF fonts from data/fonts.
 *
 *   python3 tests/studio/render.py   (compiles this and writes PNGs)
 */

#include <stdarg.h>
#include <math.h>
#include "dryos.h"
#include "bmp.h"
#include "menu.h"
#include "property.h"
#include "gui.h"
#include "studio.h"
#include "lens.h"

/* ---------------- globals the stubs declare ---------------- */

int battery_level_bars = 2, avail_shot = 412, shooting_mode = 3, drive_mode = 0;
int metering_mode = 3, af_mode = 0, gui_state = 0, pic_quality = 0x3010000;
void prop_request_change(unsigned property, const void * addr, size_t len)
{
    int v = *(const int *) addr; (void) len;
    if (property == 0x80000002) metering_mode = v;
    if (property == 0x80000004) af_mode = v;
    if (property == 0x8000002f) pic_quality = v;
}
int halfshutter = 0, pictures = 0;
int get_halfshutter_pressed(void) { return halfshutter; }
int lens_take_picture(int wait, int af) { (void) wait; (void) af; pictures++; return 1; }
static void (*started_task)(void *) = 0;
void task_create(const char * name, int prio, int stack, void * entry, void * arg) { (void) name; (void) prio; (void) stack; (void) arg; started_task = (void (*)(void *)) entry; }
void display_on(void) {}
void display_off(void) {}
static int menu_open = 0;
const char * fonts_dir = "data/fonts";
const char * studio_fonts_dir = 0;

static int clock_ms = 0;
void msleep(int ms) { clock_ms += ms; }
void run_in_separate_task(void * routine, int argument) { (void) routine; (void) argument; }
void gui_stop_menu(void) { menu_open = 0; }
void gui_open_menu(void) { menu_open = 1; studio_on_menu_open(); }
int gui_menu_shown(void) { return menu_open; }
void redraw(void) {}

int get_ms_clock(void) { return clock_ms; }
int lv = 0;
int display_idle(void) { return 1; }
void fake_simple_button(int bgmt) { printf("fake button %d\n", bgmt); }
void lens_set_drivemode(int dm) { drive_mode = dm; }
char * get_shootmode_name_short(int mode) { (void) mode; return "M"; }

/* ---------------- framebuffer ---------------- */

static uint8_t fb[480][720];

void bmp_putpixel(int x, int y, uint8_t c)
{
    if (x >= 0 && x < 720 && y >= 0 && y < 480) fb[y][x] = c;
}

void bmp_fill(uint8_t c, int x, int y, int w, int h)
{
    for (int i = 0; i < h; i++)
        for (int j = 0; j < w; j++)
            bmp_putpixel(x + j, y + i, c);
}

void fill_circle(int x, int y, int r, int c)
{
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r) bmp_putpixel(x + dx, y + dy, c);
}

void draw_circle(int x, int y, int r, int c)
{
    for (int a = 0; a < 3600; a++)
    {
        double t = a * M_PI / 1800;
        bmp_putpixel(x + (int) lround(r * cos(t)), y + (int) lround(r * sin(t)), c);
    }
}

void draw_line(int x1, int y1, int x2, int y2, int c)
{
    int n = MAX(ABS(x2 - x1), ABS(y2 - y1));
    for (int i = 0; i <= n; i++)
        bmp_putpixel(x1 + (n ? (x2 - x1) * i / n : 0), y1 + (n ? (y2 - y1) * i / n : 0), c);
}

void draw_angled_line(int x, int y, int r, int ang, int c)
{
    double t = ang * M_PI / 1800;
    draw_line(x, y, x + (int) lround(r * cos(t)), y + (int) lround(r * sin(t)), c);
}

/* ---------------- RBF fonts ---------------- */

static font fonts[8];

static int load_font_from(int id, const char * dir, const char * name)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.rbf", dir, name);
    FILE * f = fopen(path, "rb");
    if (!f) return 0;
    font * F = &fonts[id];
    if (fread(&F->hdr, sizeof(font_hdr), 1, f) != 1) exit(1);
    F->charCount = F->hdr.charLast - F->hdr.charFirst + 1;
    memset(F->wTable, 0, 256);
    fseek(f, F->hdr._wmapAddr, SEEK_SET);
    if (fread(&F->wTable[F->hdr.charFirst], 1, F->charCount, f) != (size_t) F->charCount) exit(1);
    F->cTable = malloc(F->charCount * F->hdr.charSize);
    fseek(f, F->hdr._cmapAddr, SEEK_SET);
    if (fread(F->cTable, F->hdr.charSize, F->charCount, f) != (size_t) F->charCount) exit(1);
    fclose(f);
    return 1;
}

static void load_font(int id, const char * name)
{
    if (!load_font_from(id, fonts_dir, name)) { printf("missing font %s\n", name); exit(1); }
}

/* Studio's fonts: slots 5 and 6, as on the camera after ML's five */
uint32_t font_by_name(char * file, uint32_t fg, uint32_t bg)
{
    int id = streq(file, "studio28") ? 5 : 6;
    if (!load_font_from(id, studio_fonts_dir ? studio_fonts_dir : fonts_dir, file))
        return FONT_CANON;
    return FONT_DYN(id, fg, bg);
}

static font * fnt(int spec) { return &fonts[FONT_ID(spec) % 8]; }

int bmp_string_width(int spec, const char * s)
{
    int w = 0;
    for (; *s; s++) w += (unsigned char) fnt(spec)->wTable[(unsigned char) *s];
    return w;
}

int bmp_strlen_clipped(int spec, const char * s, int maxlen)
{
    int w = 0, n = 0;
    while (s[n] && w + fnt(spec)->wTable[(unsigned char) s[n]] <= maxlen) w += fnt(spec)->wTable[(unsigned char) s[n++]];
    return n;
}

int bmp_printf(uint32_t spec, int x, int y, const char * fmt, ...)
{
    char buf[256];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    font * F = fnt(spec);
    int fg = spec & 0xFF, bg = (spec >> 8) & 0xFF;
    int h = F->hdr.height, cw = 8 * F->hdr.charSize / h, x0 = x;
    for (char * s = buf; *s; s++)
    {
        int ch = (unsigned char) *s, w = (unsigned char) F->wTable[ch];
        if (ch < F->hdr.charFirst || ch > F->hdr.charLast) continue;
        char * d = &F->cTable[(ch - F->hdr.charFirst) * F->hdr.charSize];
        for (int yy = 0; yy < h; yy++)
            for (int xx = 0; xx < w; xx++)
                bmp_putpixel(x + xx, y + yy, (d[yy * cw / 8 + xx / 8] & (1 << (xx % 8))) ? fg : bg);
        x += w;
    }
    return x - x0;
}

/* ---------------- a small ML-like menu model ---------------- */

static struct menu menus_storage[32];
static int menu_count = 0;
static struct menu * root = 0;

struct menu * menu_get_root() { return root; }

static struct menu * get_menu(const char * name, int submenu)
{
    for (struct menu * m = root; m; m = m->next)
        if (streq(m->name, name) && (m->icon == ICON_ML_SUBMENU) == !!submenu) return m;
    struct menu * m = &menus_storage[menu_count++];
    memset(m, 0, sizeof(*m));
    m->name = name;
    m->icon = submenu ? ICON_ML_SUBMENU : 1;
    struct menu ** p = &root;
    while (*p) p = &(*p)->next;
    *p = m;
    return m;
}

static void add_entries(struct menu * m, struct menu_entry * e, int count)
{
    for (int i = 0; i < count && !MENU_IS_EOL(&e[i]); i++)
    {
        struct menu_entry ** p = &m->children;
        while (*p) p = &(*p)->next;
        *p = &e[i];
        e[i].next = 0;
        e[i].parent_menu = m;
        if (e[i].children)
        {
            int n = 0;
            while (!MENU_IS_EOL(&e[i].children[n])) n++;
            add_entries(get_menu(e[i].name, 1), e[i].children, n);
        }
    }
}

void menu_add(const char * name, struct menu_entry * e, int count) { add_entries(get_menu(name, 0), e, count); }
void menu_studio_lock(void) {}
void menu_studio_unlock(void) {}

void menu_studio_entry_info(struct menu_entry * e, struct menu_display_info * info)
{
    static char name[64], value[64], help[128], warning[128], rinfo[32], sn[16], sv[16];
    name[0] = value[0] = help[0] = warning[0] = rinfo[0] = 0;
    info->name = name; info->value = value; info->help = help; info->warning = warning;
    info->rinfo = rinfo; info->short_name = sn; info->short_value = sv;
    snprintf(name, sizeof(name), "%s", e->name);
    if (e->choices && IS_ML_PTR(e->priv)) snprintf(value, sizeof(value), "%s", e->choices[*(int *) e->priv - e->min]);
    else if (IS_ML_PTR(e->priv) && e->max == 1) snprintf(value, sizeof(value), "%s", *(int *) e->priv ? "ON" : "OFF");
    else if (IS_ML_PTR(e->priv)) snprintf(value, sizeof(value), "%d", *(int *) e->priv);
    if (e->update) e->update(e, info);
}

void menu_studio_entry_select(struct menu_entry * e, int mode)
{
    if (mode == 2) { if (e->select_Q) e->select_Q(e->priv, 1); return; }
    int d = mode == 1 ? -1 : 1;
    if (e->select) e->select(e->priv, d);
    else if (IS_ML_PTR(e->priv)) *(int *) e->priv = e->min + MOD(*(int *) e->priv - e->min + d, e->max - e->min + 1);
}

/* sample entries, named as in ML's 1100D menus */
static int v_iso = 3, v_ettr = 0, v_dual = 1, v_zebra = 1, v_peak = 1, v_hist = 2, v_crop = 1, v_interval = 0;
static int v_seq_frames = 20, v_seq_expo = 120, v_seq_dark = 2, v_fps = 0, v_bitrate = 1, v_bulb = 0;
static int v_global = 1, v_lvbright = 4;

static struct menu_entry astro_sub[] = {
    { .name = "Exposure", .priv = &v_seq_expo, .min = 1, .max = 3600, .help = "Length of each bulb frame." },
    { .name = "Frames", .priv = &v_seq_frames, .min = 1, .max = 999 },
    { .name = "Dark frames", .priv = &v_seq_dark, .min = 0, .max = 20 },
    MENU_EOL,
};

static struct menu_entry shoot[] = {
    { .name = "Intervalometer", .priv = &v_interval, .max = 1, .help = "Take pictures at fixed intervals." },
    { .name = "Bulb Timer", .priv = &v_bulb, .max = 1, .help = "For very long exposures." },
    { .name = "Bulb & Astro", .children = astro_sub, .help = "Star sequences and dark frames." },
};
static struct menu_entry expo[] = {
    { .name = "ISO", .priv = &v_iso, .max = 5, .choices = (const char *[]) { "100", "200", "400", "800", "1600", "3200" }, .help = "Higher ISO, brighter image, more noise." },
    { .name = "Auto ETTR", .priv = &v_ettr, .max = 1, .help = "As bright as possible without clipping." },
    { .name = "Dual ISO", .priv = &v_dual, .max = 1, .help = "Two ISOs in one RAW for more range." },
};
static struct menu_entry focus[] = {
    { .name = "Focus peaking", .priv = &v_peak, .max = 1, .help = "Outlines sharp edges in Live View." },
};
static struct menu_entry overlay[] = {
    { .name = "Global Draw", .priv = &v_global, .max = 1 },
    { .name = "Zebras", .priv = &v_zebra, .max = 1, .help = "Stripes over blown highlights." },
    { .name = "Histogram", .priv = &v_hist, .max = 2, .choices = (const char *[]) { "OFF", "JPEG", "RAW" } },
    { .name = "Cropmarks", .priv = &v_crop, .max = 3, .choices = (const char *[]) { "OFF", "thirds", "astro", "v239" }, .help = "Loaded from the card." },
};
static struct menu_entry display[] = {
    { .name = "LV brightness", .priv = &v_lvbright, .min = 1, .max = 7 },
};
static struct menu_entry movie[] = {
    { .name = "FPS override", .priv = &v_fps, .max = 1 },
    { .name = "Bit Rate", .priv = &v_bitrate, .max = 2, .choices = (const char *[]) { "CBR 1x", "CBR 1.4x", "VBR" } },
};



/* ---------------- shooting state for the shooting / Quick screens ---------------- */

struct lens_info lens_info = { .ae = 0 };
int lens_set_ae(int ae) { lens_info.ae = ae; return 1; }
void canon_gui_disable_front_buffer(void) {}
void canon_gui_enable_front_buffer(int also_redraw) { (void) also_redraw; }
void screen_own_take(void) {}
void screen_own_release(void) {}
void screen_own_tick(void) {}
int get_ml_topbar_pos(void) { return 0; }
int get_ml_bottombar_pos(void) { return 444; }

void lvinfo_get_value(const char * name, char * buf, int size)
{
    static const char * const values[][2] = {
        { "Shutter", "3.2\"" }, { "Aperture", "\x81" "5.6" }, { "ISO", "\x80" "100" },
        { "White Balance", "AutoWB" }, { "Pic Quality", "RAW+L" }, { "ALO/HTP", "" },
        { "Free space", "25.8GB" }, { "Clock", "20:32" }, { "Temperature", "58\x83" "C" },
        { "Battery", "75%" }, { "Mode", "M" }, { "Focal len", "20mm" }, { "AF/MF", "MF" },
        { "Exposure Compensation", "" },
    };
    buf[0] = 0;
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); i++)
        if (strcmp(values[i][0], name) == 0)
            snprintf(buf, size, "%s", values[i][1]);
}

/* ---------------- palette and files (camera hooks) ---------------- */

/* approximate RGB of the palette entries Studio uses; anything else is magenta */
static void palette_rgb(int i, int * r, int * g, int * b)
{
    static const struct { int i, r, g, b; } fixed[] = {
        { 0x01, 255, 255, 255 }, { 0x02, 0, 0, 0 }, { 0x03, 0, 0, 0 },
        { 0x05, 0, 255, 255 }, { 0x06, 0, 255, 0 }, { 0x07, 0, 160, 0 },
        { 0x08, 224, 32, 32 }, { 0x09, 128, 160, 255 }, { 0x0B, 0, 0, 255 },
        { 0x0C, 122, 20, 20 }, { 0x0E, 255, 0, 255 }, { 0x0F, 255, 255, 0 },
        { 0x13, 255, 106, 19 }, { 21, 0, 90, 0 }, { 22, 0, 60, 0 },
        { 23, 128, 53, 10 }, { 24, 0, 100, 100 }, { 25, 0, 60, 60 },
    };
    for (unsigned k = 0; k < sizeof(fixed) / sizeof(fixed[0]); k++)
        if (fixed[k].i == i) { *r = fixed[k].r; *g = fixed[k].g; *b = fixed[k].b; return; }
    if (i >= 38 && i <= 79)
    {
        int v = (int) lround((i - 38) * 100.0 / 41 * 255 / 100);
        *r = *g = *b = v;
        return;
    }
    *r = 255; *g = 0; *b = 255;
}

void studio_palette_yuv(int i, int * y, int * u, int * v)
{
    int r, g, b;
    palette_rgb(i, &r, &g, &b);
    if (r == 255 && g == 0 && b == 255 && i != 0x0E) { *y = 1000; *u = *v = 1000; return; }
    *y = (int) lround(0.299 * r + 0.587 * g + 0.114 * b);
    *u = (int) lround(-0.169 * r - 0.331 * g + 0.5 * b);
    *v = (int) lround(0.5 * r - 0.419 * g - 0.081 * b);
}

/* "ML/FONTS/STUDIO28.MBF" -> data/fonts/studio28.mbf (or $STUDIO_FONTS) */
unsigned char * studio_read_file(const char * path, int * size)
{
    const char * base = strrchr(path, '/');
    base = base ? base + 1 : path;
    char name[64], full[512];
    int n = 0;
    for (; base[n] && n < 63; n++) name[n] = tolower((unsigned char) base[n]);
    name[n] = 0;
    snprintf(full, sizeof(full), "%s/%s", getenv("STUDIO_FONTS") ? getenv("STUDIO_FONTS") : "data/fonts", name);
    FILE * f = fopen(full, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); *size = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char * d = malloc(*size);
    if (fread(d, 1, *size, f) != (size_t) *size) { fclose(f); free(d); return 0; }
    fclose(f);
    return d;
}

static void save_palette(const char * out)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/palette.bin", out);
    FILE * f = fopen(path, "wb");
    for (int i = 0; i < 256; i++)
    {
        int r, g, b;
        palette_rgb(i, &r, &g, &b);
        fputc(r, f); fputc(g, f); fputc(b, f);
    }
    fclose(f);
}

/* ---------------- driver ---------------- */

static void save(const char * path)
{
    FILE * f = fopen(path, "wb");
    fprintf(f, "P5\n720 480\n255\n");
    fwrite(fb, 1, sizeof(fb), f);
    fclose(f);
}

static void key(int param)
{
    struct event e = { .param = param };
    studio_handle_key(&e);
}

extern void (*studio_host_init)(void);

static void key_router(int param)
{
    struct event e = { .param = param };
    handle_studio_router(&e);
}

int main(int argc, char ** argv)
{
    const char * out = argc > 1 ? argv[1] : ".";
    studio_fonts_dir = getenv("STUDIO_FONTS");
    char path[512];
    save_palette(out);
    load_font(0, "term12"); load_font(1, "term20"); load_font(2, "argnor23");
    load_font(3, "argnor28"); load_font(4, "argnor32");

    menu_add("Shoot", shoot, COUNT(shoot));
    menu_add("Expo", expo, COUNT(expo));
    menu_add("Focus", focus, COUNT(focus));
    menu_add("Overlay", overlay, COUNT(overlay));
    menu_add("Display", display, COUNT(display));
    menu_add("Movie", movie, COUNT(movie));
    studio_host_init();

    /* the router: MENU in shooting mode opens Studio */
    struct event menu_press = { .param = BGMT_MENU };
    if (handle_studio_router(&menu_press) != 0 || !gui_menu_shown()) { printf("FAIL: MENU did not open Studio\n"); return 1; }
    studio_on_menu_open();

    studio_draw_splash(); snprintf(path, sizeof(path), "%s/startup.pgm", out); save(path);
    studio_display(); snprintf(path, sizeof(path), "%s/home.pgm", out); save(path);
    key(BGMT_PRESS_RIGHT);
    studio_display(); snprintf(path, sizeof(path), "%s/home-exposure.pgm", out); save(path);
    key(BGMT_PRESS_SET);
    studio_display(); snprintf(path, sizeof(path), "%s/exposure.pgm", out); save(path);
    key(BGMT_PRESS_DOWN);  /* Metering is pinned first, ISO is next */
    key(BGMT_WHEEL_RIGHT);
    studio_display(); snprintf(path, sizeof(path), "%s/exposure-iso-changed.pgm", out); save(path);
    if (v_iso != 4) { printf("FAIL: dial did not change ISO (%d)\n", v_iso); return 1; }
    key(BGMT_MENU); key(BGMT_PRESS_LEFT); key(BGMT_PRESS_SET);
    key(BGMT_PRESS_DOWN); key(BGMT_PRESS_DOWN);
    studio_display(); snprintf(path, sizeof(path), "%s/shoot.pgm", out); save(path);
    key(BGMT_PRESS_UP); key(BGMT_PRESS_UP);
    key(BGMT_WHEEL_RIGHT);
    if (drive_mode != 1) { printf("FAIL: drive mode not changed (%d)\n", drive_mode); return 1; }
    key(BGMT_PRESS_DOWN); key(BGMT_PRESS_DOWN); key(BGMT_PRESS_DOWN); key(BGMT_PRESS_SET);
    studio_display(); snprintf(path, sizeof(path), "%s/shoot-astro.pgm", out); save(path);
    key(BGMT_MENU); key(BGMT_MENU);
    key(BGMT_PRESS_DOWN); key(BGMT_PRESS_SET);
    studio_display(); snprintf(path, sizeof(path), "%s/display.pgm", out); save(path);
    key(BGMT_PRESS_SET);   /* Night red (pinned first) ON */
    studio_display(); snprintf(path, sizeof(path), "%s/display-night.pgm", out); save(path);
    key(BGMT_MENU);
    studio_display(); snprintf(path, sizeof(path), "%s/home-night.pgm", out); save(path);
    key(BGMT_PRESS_SET);
    key(BGMT_PRESS_SET);   /* Night red OFF again */
    key(BGMT_MENU);
    key(BGMT_MENU);
    if (gui_menu_shown()) { printf("FAIL: MENU on Home did not close Studio\n"); return 1; }

    /* shooting screen (Canon's INFO screen replaced) */
    studio_shoot_screen_tick(1); snprintf(path, sizeof(path), "%s/shooting.pgm", out); save(path);

    /* photo mode: Q puts the Quick cursor on the shooting screen, no menu
     * (and so no Canon menu underneath) */
    struct event q_inline = { .param = BGMT_Q };
    if (handle_studio_router(&q_inline) != 0 || gui_menu_shown()) { printf("FAIL: Q in photo mode opened a menu\n"); return 1; }
    key_router(BGMT_PRESS_RIGHT);
    key_router(BGMT_WHEEL_RIGHT);
    snprintf(path, sizeof(path), "%s/quick-inline.pgm", out); save(path);
    key_router(BGMT_Q);
    if (handle_studio_router(&q_inline) != 0) { printf("FAIL: Q did not reopen Quick\n"); return 1; }
    key_router(BGMT_MENU);

    /* leaving photo mode gives the screen back; the menu-based Quick is used there */
    lv = 1; studio_shoot_screen_tick(0); lv = 0;

    /* Quick screen: Q opens it, right moves, the dial changes the value */
    struct event q_press = { .param = BGMT_Q };
    if (handle_studio_router(&q_press) != 0 || !gui_menu_shown()) { printf("FAIL: Q did not open Quick\n"); return 1; }
    key(BGMT_PRESS_RIGHT); key(BGMT_PRESS_DOWN);   /* -> exposure scale */
    key(BGMT_WHEEL_RIGHT); key(BGMT_WHEEL_RIGHT);
    if (lens_info.ae != 5) { printf("FAIL: dial did not set +2/3 EV (ae=%d)\n", lens_info.ae); return 1; }
    studio_display(); snprintf(path, sizeof(path), "%s/quick-ec.pgm", out); save(path);
    key(BGMT_PRESS_DOWN);                           /* -> first chip row */
    studio_display(); snprintf(path, sizeof(path), "%s/quick-wb.pgm", out); save(path);
    key(BGMT_Q);
    if (gui_menu_shown()) { printf("FAIL: Q did not close Quick\n"); return 1; }

    /* Live View bars over a grey stand-in for the image */
    memset(fb, 50, sizeof(fb));
    studio_draw_lv_bars(1, 1); snprintf(path, sizeof(path), "%s/lv-bars.pgm", out); save(path);

    /* no route into Canon's menu: Trash passes through untouched */
    struct event trash = { .param = BGMT_TRASH };
    if (handle_studio_router(&trash) != 1) { printf("FAIL: Trash was taken by the router\n"); return 1; }

    /* cross keys in photo mode open the Quick screen on that setting */
    struct event up = { .param = BGMT_PRESS_UP };
    if (handle_studio_router(&up) != 0 || !gui_menu_shown()) { printf("FAIL: up did not open Quick\n"); return 1; }
    key(BGMT_Q);
    struct event right = { .param = BGMT_PRESS_RIGHT };
    handle_studio_router(&right);
    /* Focus is selected: SET changes it here, never opens Canon's Q screen */
    key(BGMT_PRESS_SET);
    if (af_mode != 1) { printf("FAIL: SET did not change AF mode (%d)\n", af_mode); return 1; }
    key(BGMT_PRESS_LEFT);                           /* -> Metering */
    key(BGMT_WHEEL_RIGHT);
    if (metering_mode != 4) { printf("FAIL: dial did not change metering (%d)\n", metering_mode); return 1; }
    key(BGMT_PRESS_LEFT); key(BGMT_PRESS_LEFT);     /* -> Quality */
    key(BGMT_WHEEL_LEFT);
    if (pic_quality != 0x4060000) { printf("FAIL: dial did not change quality (%x)\n", pic_quality); return 1; }
    /* unknown values are left alone */
    pic_quality = 0x1234;
    key(BGMT_WHEEL_RIGHT);
    if (pic_quality != 0x1234) { printf("FAIL: unknown quality was overwritten\n"); return 1; }
    key(BGMT_Q);

    /* custom self-timer: half-press starts it, the count shows, then it shoots */
    drive_mode = 0;
    studio_shoot_screen_tick(1);
    key_router(BGMT_PRESS_LEFT);               /* Quick on Drive */
    for (int i = 0; i < 4; i++) key_router(BGMT_WHEEL_RIGHT);   /* Single -> custom timer (30 s) */
    key_router(BGMT_Q);
    key_router(BGMT_PRESS_HALFSHUTTER);
    if (!started_task) { printf("FAIL: half-press did not start the timer\n"); return 1; }
    studio_shoot_screen_tick(1);
    snprintf(path, sizeof(path), "%s/timer.pgm", out); save(path);
    started_task(0);   /* runs to the end: msleep advances nothing, so step the clock in msleep */
    if (pictures != 1) { printf("FAIL: timer did not take a picture (%d)\n", pictures); return 1; }

    printf("OK\n");
    return 0;
}
