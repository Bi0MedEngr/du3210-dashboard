// Host test of the Cyberpunk glitch: the picture is the same afterwards, nothing outside it is written,
// it comes as often as set, and never in another look. Pictures of one run go to OUT_PREFIX.
// cc -D_GNU_SOURCE -I. -Itest -fsanitize=address,undefined -o test/glitch_test test/glitch_test.c space3d.c viz.c glow.c orbit.c moon.c -lm -lpthread
// Usage: DASH_PRESENT=none glitch_test HOST PORT OUT_PREFIX < /dev/null
static void frame(int n);
#define GLITCH_TEST(n) frame(n)
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
static int fails, shots, changed_px;
static const char *out;
static uint8_t *orig;
static void check(const char *what, int ok) { printf("%-56s %s\n", what, ok ? "ok" : "FAIL"), fails += !ok; }
static void frame(int n) {
  char f[256];
  changed_px += memcmp(orig, fb.vis, fb.len) != 0;
  if (shots) snprintf(f, sizeof f, "%s%02d.ppm", out, n), dump(f);
}
int main(int argc, char **argv) {
  if (argc < 4) return 2;
  snprintf(host, sizeof host, "%s", argv[1]), snprintf(port, sizeof port, "%s", argv[2]), out = argv[3];
  setup(1600, 600, 32, 0);
  size_t n;
  int w, h, c, every = glitch_in("&skin=cyber"), same = 1, runs = 0;
  uint8_t *png = http_get("/?page=weather&wifi=1&games=1&photos=1&space=1&looks=1&glow=1&skin=cyber", &n), *rgb = png ? stbi_load_from_memory(png, (int)n, &w, &h, &c, 3) : NULL;
  if (!rgb) return printf("no page\n"), 1;
  blit_rgb(rgb, w, h);
  for (unsigned y = 0; y < fb.v.yres; y++) memset(fb.vis + (size_t)y * fb.f.line_length + 6400, 0xa5, 64);  // the rows' ends: not ours
  orig = malloc(fb.len), memcpy(orig, fb.vis, fb.len);
  for (int i = 0; i < 40; i++) {
    gl_seed = 1 + i * 7919u, shots = i == 3;
    runs += glitch_run(), same &= !memcmp(orig, fb.vis, fb.len);
  }
  check("40 runs, the picture as before after each", runs == 40 && same);
  check("and changed in between", changed_px > 200);
  check("once a minute unless set", every == 60 && glitch_in("&skin=cyber&glitch=15&bright=70") == 15 && !glitch_in("&skin=cyber&glitch=0"));
  check("not in another look", !glitch_in("&glitch=15") && !glitch_in("&skin=tron&glitch=15") && !glitch_in("&skin=cyber&font=neon&glitch=15"));
  int hits = 0, ok = 1;
  double last = 0;
  for (double t = 1000; t < 1000 + 60 * 1000; t += 0.5)
    if (glitch_due(60, t)) { if (hits++) ok &= t - last >= 29.5 && t - last <= 90.5; last = t; }
  printf("  %d in 1000 minutes\n", hits);
  check("about 1000 in 1000 minutes, 30 to 90 s apart", ok && hits > 950 && hits < 1050);
  hits = 0;
  for (double t = 1; t < 9999; t++) hits += glitch_due(0, t);
  check("never when off", !hits);
  return printf(fails ? "%d FAILED\n" : "all ok\n", fails), fails != 0;
}
