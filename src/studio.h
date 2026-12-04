/** \file
 * Studio: the magic-bulb interface that replaces the Canon and ML menus.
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

/* draws the whole Studio screen (called from the menu redraw, menu_sem not held) */
void studio_display(void);

/* key handler while Studio is on screen; returns 0 if the event was used */
int studio_handle_key(struct event * event);

/* key router outside the menu: MENU opens Studio, Trash opens Canon's menu */
int handle_studio_router(struct event * event);

#endif
