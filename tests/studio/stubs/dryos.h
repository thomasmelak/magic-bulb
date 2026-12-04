/* host stub for the Studio off-camera renderer */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define ABS(a) ((a) < 0 ? -(a) : (a))
#define COERCE(x,lo,hi) MAX(MIN((x),(hi)),(lo))
#define MOD(a,b) ((((a) % (b)) + (b)) % (b))
#define COUNT(x) ((int)(sizeof(x)/sizeof((x)[0])))
#define streq(a,b) (strcmp((a),(b)) == 0)
#define IS_ML_PTR(p) ((uintptr_t)(p) > 0x1000 && (intptr_t)(p) != -1)
#define INIT_FUNC(name, func) void (*studio_host_init)(void) = (void (*)(void)) func
void msleep(int ms);
#define TASK_CREATE(name, entry, arg, prio, stack) void (*studio_host_task)(void) = (void (*)(void)) entry
#define DISPLAY_IS_ON 1
void redraw(void);
int gui_menu_shown(void);
void run_in_separate_task(void * routine, int argument);
int get_ms_clock(void);
void task_create(const char * name, int prio, int stack, void * entry, void * arg);
