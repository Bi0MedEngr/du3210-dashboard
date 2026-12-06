// Fake framebuffer for host tests: setup() a w x h buffer, dump() it as a PPM.
static void dump(const char *name) {  // write the fake fb as a PPM, read back through pack()'s layout
  FILE *f = fopen(name, "wb");
  fprintf(f, "P6\n%u %u\n255\n", fb.v.xres, fb.v.yres);
  for (unsigned y = 0; y < fb.v.yres; y++)
    for (unsigned x = 0; x < fb.v.xres; x++) {
      uint8_t *d = fb.vis + (size_t)y * fb.f.line_length + (size_t)x * (fb.v.bits_per_pixel / 8);
      uint32_t p = fb.v.bits_per_pixel == 16 ? *(uint16_t *)d : *(uint32_t *)d;
      uint8_t c[3];
      struct fb_bitfield *bf[3] = {&fb.v.red, &fb.v.green, &fb.v.blue};
      for (int k = 0; k < 3; k++) c[k] = ((p >> bf[k]->offset) & ((1u << bf[k]->length) - 1)) << (8 - bf[k]->length);
      fwrite(c, 1, 3, f);
    }
  fclose(f);
}
static void setup(unsigned w, unsigned h, int bpp, int rot) {
  memset(&fb, 0, sizeof fb);
  fb.v.xres = w, fb.v.yres = h, fb.v.bits_per_pixel = bpp;
  if (bpp == 32) fb.v.red = (struct fb_bitfield){16, 8}, fb.v.green = (struct fb_bitfield){8, 8}, fb.v.blue = (struct fb_bitfield){0, 8}, fb.v.transp = (struct fb_bitfield){24, 8};
  else fb.v.red = (struct fb_bitfield){11, 5}, fb.v.green = (struct fb_bitfield){5, 6}, fb.v.blue = (struct fb_bitfield){0, 5};
  fb.f.line_length = w * bpp / 8 + 64;  // padded stride, like many drivers
  fb.len = (size_t)fb.f.line_length * h;
  fb.mem = fb.vis = calloc(1, fb.len);
  fb.rot = rot;
}
