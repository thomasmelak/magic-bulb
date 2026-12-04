#pragma once
void lens_set_drivemode(int dm);
struct lens_info { int ae; };
extern struct lens_info lens_info;
int lens_set_ae(int ae);
