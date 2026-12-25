// Host test and pictures of the visualizer.
// cc -O2 -Iclient -fsanitize=address,undefined -o viz_test client/test/viz_test.c client/viz.c -lm && ./viz_test OUT_PREFIX
#include "../viz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void ppm(const char *pre, const char *name, const uint32_t *p, int w, int h) {
  char f[300];
  snprintf(f, sizeof f, "%s%s.ppm", pre, name);
  FILE *o = fopen(f, "wb");
  fprintf(o, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) fputc(p[i] >> 16, o), fputc(p[i] >> 8, o), fputc(p[i], o);
  fclose(o);
}
int main(int argc, char **argv) {
  static uint32_t bg[1000 * 60 + VIZ_MAXW * VIZ_MAXH], px[1000 * 60 + VIZ_MAXW * VIZ_MAXH], was[VIZ_MAXW * VIZ_MAXH];
  static const uint8_t ink[3] = {77, 255, 160};
  int fails = 0;
  const char *ids[] = {"4uLU6hMCjMI75M1A2tKUQC.s0o", "7ouMYWpwJ422jRcDASZB7P.s1c", "-", ""};
  double t = 1000;
  for (int s = 0; s < 4; s++) {
    viz_song(ids[s]);
    for (int mode = 0; mode < VIZ_MODES; mode++) {
      for (int k = 0; k < 130; k++, t += 1 / 30.0) viz_frame(px, bg, 330, 324, VIZ_FULL, mode, ink, 60000 + k * 33, 240000, 1, t);
      if (s < 2 && argc > 1) { char nm[20]; snprintf(nm, sizeof nm, "s%d_m%d", s, mode), ppm(argv[1], nm, px, 330, 324); }
      long sum = 0;
      for (int i = 0; i < 330 * 324; i++) sum += px[i] != 0;
      if (sum < 300) fails++, printf("FAIL %d/%d: an empty picture\n", s, mode);
      int k = 0;  // paused: comes to rest, and stays
      while (viz_frame(px, bg, 330, 324, VIZ_FULL, mode, ink, 64000, 240000, 0, t) && ++k < 300) t += 1 / 30.0;
      if (k >= 300 || k < 5) fails++, printf("FAIL %d/%d: rest after %d frames\n", s, mode, k);
      if (mode != VIZ_WARP) {
        memcpy(was, px, 330 * 324 * 4), t += 1 / 30.0, viz_frame(px, bg, 330, 324, VIZ_FULL, mode, ink, 64000, 240000, 0, t);
        if (memcmp(was, px, 330 * 324 * 4)) fails++, printf("FAIL %d/%d: moves at rest\n", s, mode);
      }
    }
  }
  viz_song(ids[0]);
  for (int k = 0; k < 40; k++, t += 1 / 30.0) viz_frame(px, bg, 812, 40, VIZ_WAVE, 0, ink, 60000 + k * 33, 240000, 1, t);
  if (argc > 1) ppm(argv[1], "strip", px, 812, 40);
  for (int p = 0; p < 9000000; p += 77777) viz_frame(px, bg, 330, 324, VIZ_FULL, p / 77777 % 3, ink, p, p % 2 ? 0 : 9000000, 1, t += 0.7);  // odd places
  printf("viz: %d failures\n", fails);
  return fails != 0;
}
