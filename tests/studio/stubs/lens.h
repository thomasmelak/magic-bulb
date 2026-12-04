#pragma once
void lens_set_drivemode(int dm);
struct lens_info { int ae; };
extern struct lens_info lens_info;
int lens_set_ae(int ae);
#define AF_DISABLE 0
int lens_take_picture(int wait_to_finish, int allow_af);
int get_halfshutter_pressed(void);
