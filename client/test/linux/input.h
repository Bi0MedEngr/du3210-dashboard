#pragma once
#include <stdint.h>
#include <sys/time.h>
struct input_event { struct timeval time; uint16_t type, code; int32_t value; };
struct input_absinfo { int32_t value, minimum, maximum, fuzz, flat, resolution; };
#define EV_SYN 0
#define SYN_REPORT 0
#define EV_KEY 1
#define EV_ABS 3
#define BTN_TOUCH 0x14a
#define KEY_VOLUMEUP 115
#define KEY_POWER 116
#define ABS_X 0
#define ABS_Y 1
#define ABS_MT_POSITION_X 0x35
#define ABS_MT_POSITION_Y 0x36
#define ABS_MT_TRACKING_ID 0x39
#define EVIOCGNAME(len) 0
#define EVIOCGABS(abs) 0
