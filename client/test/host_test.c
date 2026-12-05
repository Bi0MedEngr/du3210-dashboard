// Host test of dash.c logic (HTTP, PNG decode, pixel packing, rotation, layout, SD gate).
#define main dash_main
#include "../dash.c"
#undef main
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
int main(int argc, char **argv) {
  if (parse_url(argv[1])) return 1;
  load_layout();
  for (int i = 0; i < ntaps; i++) printf("tap %d,%d %dx%d -> %s\n", taps[i].x, taps[i].y, taps[i].w, taps[i].h, taps[i].page);
  printf("tap(100,30)=%s tap(100,200)=%s tap(100,590)=%s tap(800,300)=%s\n", tap_page(100, 30), tap_page(100, 200), tap_page(100, 590), tap_page(800, 300) ? "?" : "none");
  size_t n; uint8_t *png = http_get("/?page=weather", &n);
  int w, h, c; uint8_t *img = stbi_load_from_memory(png, (int)n, &w, &h, &c, 4);
  printf("png %zu bytes -> %dx%d\n", n, w, h);
  setup(1600, 600, 32, 0); blit_rgba(img, w, h); status_dot(1); dump("out_32_rot0.ppm");
  setup(600, 1600, 16, 90); blit_rgba(img, w, h); dump("out_16_rot90.ppm");
  char text[1024];
  for (int i = 2; i < argc; i++) {
    int r = img_cfg(argv[i], text, sizeof text);
    char v[32], b[128]; cfg_get(text, "version", v, sizeof v); cfg_get(text, "board", b, sizeof b);
    printf("img_cfg(%s)=%d version=%s board=%s\n", strrchr(argv[i], '/') + 1, r, v, b);
  }
  return 0;
}
