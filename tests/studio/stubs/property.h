#pragma once
#include "propvalues.h"
#define AF_MODE_ONE_SHOT 0
#define AF_MODE_MANUAL_FOCUS 3
#define DRIVE_SINGLE 0
#define DRIVE_CONTINUOUS 1
#define DRIVE_SELFTIMER_REMOTE 0x10
#define DRIVE_SELFTIMER_2SEC 0x11
#define DRIVE_SELFTIMER_CONTINUOUS 7
#include <stddef.h>
#define PROP_METERING_MODE 0x80000002
#define PROP_AF_MODE       0x80000004
#define PROP_PIC_QUALITY   0x8000002f
#define PROP_PIC_QUALITY2  0x80000030
#define PROP_PIC_QUALITY3  0x80000031
#define PICQ_RAW                 0x4060000
#define PICQ_RAW_JPG_LARGE_FINE  0x3070000
#define PICQ_LARGE_FINE   0x3010000
#define PICQ_LARGE_COARSE 0x2010000
#define PICQ_MED_FINE     0x3010100
#define PICQ_MED_COARSE   0x2010100
#define PICQ_SMALL_FINE   0x3010200
#define PICQ_SMALL_COARSE 0x2010200
void prop_request_change(unsigned property, const void * addr, size_t len);
#define SHOOTMODE_M 3
#define SHOOTMODE_P 0
#define SHOOTMODE_TV 1
#define SHOOTMODE_AV 2
