/** \file
 * Magic Bulb owns the screen.
 *
 * Canon's GUI and Magic Bulb used to share one bitmap overlay. Holding
 * Canon's front buffer hid most of Canon's drawing, but Canon still got
 * through when the display was re-initialised, on mode changes and on
 * some redraws.
 *
 * Here Magic Bulb gets a bitmap buffer of its own and the display is
 * pointed at it. Canon's GUI keeps running and drawing into its own
 * buffers, which are simply not shown. Canon's calls that set the
 * displayed bitmap address are intercepted while Magic Bulb owns the
 * screen, so Canon can't point the display back at its buffers.
 *
 * If the hook can't be installed or the buffer can't be allocated,
 * nothing changes and the front-buffer hold works as before.
 */
#ifndef _screen_own_h_
#define _screen_own_h_

#include <stdint.h>

/* take the screen: copy what is shown into Magic Bulb's buffer, then show that buffer */
void screen_own_take(void);

/* give the screen back to Canon's buffers */
void screen_own_release(void);

/* Magic Bulb's buffer is on screen */
int screen_own_active(void);

/* start of Magic Bulb's 960x540 buffer while it is on screen, else 0 */
uint8_t *screen_own_vram(void);

/* call often (every GUI tick): puts Magic Bulb's buffer back if something moved the display */
void screen_own_tick(void);

#endif
