#pragma once
#include "../../../platform/1100D.105/gui.h"
struct event { int type, param; void * obj; int arg; };
#define FAKE_BTN -123456
#define IS_FAKE(e) ((e)->arg == FAKE_BTN)
void gui_stop_menu(void); void gui_open_menu(void); int gui_menu_shown(void);
void fake_simple_button(int bgmt);
