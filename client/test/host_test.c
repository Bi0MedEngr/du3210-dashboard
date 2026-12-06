// Host test of dash.c logic (HTTP, PNG decode, pixel packing, rotation, layout, SD gate).
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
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
