/** \file
 * Studio: the Magic Bulb interface that replaces the Canon and ML menus.
 *
 * Studio draws its own Home screen and tab pages, but the settings
 * themselves are still ML menu entries, so every ML feature and module
 * shows up without extra code. See doc/magic-bulb/menu-design.md.
 */

#ifndef _studio_h_
#define _studio_h_

struct event;

/* true when Studio replaces the classic ML menu */
int studio_is_active(void);

/* called by menu.c when the menu opens, to start on Home */
void studio_on_menu_open(void);

/* the menu is closing; returns 1 if the shooting screen took over the display */
int studio_on_menu_close(void);

/* the shooting screen is showing in place of Canon's (photo mode) */
int studio_owns_screen(void);

/* draw the shooting screen again on its next update */
void studio_request_redraw(void);

/* Live View: hold Canon's overlay (its half-press bar and icons) and draw
 * the AF frame instead; show = Live View is idle and on screen */
void studio_lv_tick(int show);

/* Canon's overlay is held in Live View */
int studio_owns_lv(void);

/* draws the whole Studio screen (called from the menu redraw, menu_sem not held) */
void studio_display(void);

/* key handler while Studio is on screen; returns 0 if the event was used */
int studio_handle_key(struct event * event);

/* key router outside the menu: MENU, Q, SET, DISP and the cross keys open Magic Bulb's screens */
int handle_studio_router(struct event * event);

/* Magic Bulb logo, s = height of the mark in pixels */
void studio_draw_logo(int cx, int cy, int s, int glass, int metal, int bg);

/* full-screen startup screen */
void studio_draw_splash(void);

/* photo mode: draws the shooting screen in place of Canon's INFO screen (show=0 gives it back) */
void studio_shoot_screen_tick(int show);

/* Live View top and bottom info bars */
void studio_draw_lv_bars(int top, int bottom);

/* platform hooks (the off-camera renderer has its own) */
void studio_palette_yuv(int i, int * y, int * u, int * v);
unsigned char * studio_read_file(const char * path, int * size);

/* keeps Magic Bulb's own screen buffer shown, or gives it back */
void studio_screen_own_tick(void);

#endif
