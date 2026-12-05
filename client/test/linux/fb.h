// Host-test shim: just enough of <linux/fb.h> to compile dash.c on macOS.
#pragma once
#include <stdint.h>
struct fb_bitfield { uint32_t offset, length, msb_right; };
struct fb_var_screeninfo { uint32_t xres, yres, xres_virtual, yres_virtual, xoffset, yoffset, bits_per_pixel, grayscale;
  struct fb_bitfield red, green, blue, transp; };
struct fb_fix_screeninfo { uint32_t smem_len, line_length; };
#define FBIOGET_VSCREENINFO 0x4600
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY 0x4606
#define FBIOBLANK 0x4611
#define FB_BLANK_UNBLANK 0
