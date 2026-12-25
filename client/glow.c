// See glow.h. The same light as bloom() in raster.mjs: a copy at a quarter of the size, without what
// is dark, blurred close and wide, is added back. Where nearly everything is bright already (inside a
// yellow label) little is, so black letters stay black.
#include "glow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CELL 4
#define NEAR 1
#define FAR 4

static void box(const float *restrict src, float *restrict out, float *restrict tmp, float *restrict sum, int w, int h, int r) {  // a running average along both axes
  int row = w * 3;
  float k = 1.0f / (2 * r + 1);
  for (int y = 0; y < h; y++) {
    const float *a = src + (size_t)y * row;
    float *t = tmp + (size_t)y * row, s[3] = {0, 0, 0};
    for (int x = 0; x < r * 3 && x < row; x++) s[x % 3] += a[x];
    for (int x = 0; x < row; x += 3) {
      int i = x + r * 3, o = i - 6 * r - 3;
      if (i < row) s[0] += a[i], s[1] += a[i + 1], s[2] += a[i + 2];
      if (o >= 0) s[0] -= a[o], s[1] -= a[o + 1], s[2] -= a[o + 2];
      t[x] = s[0] * k, t[x + 1] = s[1] * k, t[x + 2] = s[2] * k;
    }
  }
  memset(sum, 0, sizeof *sum * row);
  for (int y = 0; y < r && y < h; y++)
    for (int i = 0; i < row; i++) sum[i] += tmp[(size_t)y * row + i];
  for (int y = 0; y < h; y++) {
    const float *add = y + r < h ? tmp + (size_t)(y + r) * row : NULL, *sub = y - r - 1 >= 0 ? tmp + (size_t)(y - r - 1) * row : NULL;
    float *o = out + (size_t)y * row;
    if (add) for (int i = 0; i < row; i++) sum[i] += add[i];
    if (sub) for (int i = 0; i < row; i++) sum[i] -= sub[i];
    for (int i = 0; i < row; i++) o[i] = sum[i] * k;
  }
}

int glow_add(uint8_t *dst, const uint8_t *src, int w, int h, const glow_box_t *skip, int nskip) {
  if (w < CELL || h < CELL) return 0;
  int cw = (w + CELL - 1) / CELL, ch = (h + CELL - 1) / CELL, n3 = cw * 3;
  size_t n = (size_t)cw * ch * 3;
  float *mem = malloc((n * 4 + n3 * 2 + 6) * sizeof *mem);
  if (!mem) return 0;
  float *s = mem, *a = s + n, *b = a + n, *t = b + n, *sum = t + n, *row = sum + n3;
  for (int j = 0; j < ch; j++) {
    int y0 = j * CELL, y1 = y0 + 2 < h ? y0 + 2 : y0;
    float *o = s + (size_t)j * n3;
    for (int i = 0; i < cw; i++, o += 3) {
      int xa = i * CELL + 1 < w ? i * CELL + 1 : w - 1, xb = i * CELL + 3 < w ? i * CELL + 3 : w - 1, r = 0, g = 0, bl = 0;
      const uint8_t *q[4] = {src + ((size_t)y0 * w + xa) * 3, src + ((size_t)y0 * w + xb) * 3, src + ((size_t)y1 * w + xa) * 3, src + ((size_t)y1 * w + xb) * 3};
      for (int k = 0; k < 4; k++)
        if (q[k][0] > 96 || q[k][1] > 96 || q[k][2] > 96) r += q[k][0], g += q[k][1], bl += q[k][2];
      o[0] = r * 0.25f, o[1] = g * 0.25f, o[2] = bl * 0.25f;
    }
  }
  for (int k = 0; k < nskip; k++) {
    int x0 = skip[k].x / CELL, x1 = (skip[k].x + skip[k].w + CELL - 1) / CELL, y0 = skip[k].y / CELL, y1 = (skip[k].y + skip[k].h + CELL - 1) / CELL;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cw) x1 = cw;
    for (int j = y0; x1 > x0 && j < y1 && j < ch; j++) memset(s + ((size_t)j * cw + x0) * 3, 0, (size_t)(x1 - x0) * 3 * sizeof *s);
  }
  box(s, a, t, sum, cw, ch, FAR), box(a, b, t, sum, cw, ch, FAR), box(s, a, t, sum, cw, ch, NEAR);
  for (size_t i = 0; i < n; i += 3) {
    float l = a[i] > a[i + 1] ? a[i] : a[i + 1];
    l = 1 - 1.35f / 255 * (l > a[i + 2] ? l : a[i + 2]);
    if (l < 0) l = 0;
    for (int c = 0; c < 3; c++) {
      float v = a[i + c] * 0.42f * l * l + b[i + c] * 0.7f * l - 3;  // -3: none of what would only show as stripes
      a[i + c] = v > 0 ? v : 0;
    }
  }
  static const float T[4] = {0.625f, 0.875f, 0.125f, 0.375f};  // the four pixels of a cell, between it and a neighbor
  for (int y = 0; y < h; y++) {
    int j0 = (y >> 2) - ((y & 3) < 2), j1 = j0 + 1 < ch ? j0 + 1 : ch - 1;
    const float *u = a + (size_t)(j0 < 0 ? 0 : j0) * n3, *v = a + (size_t)j1 * n3, f = T[y & 3];
    for (int i = 0; i < n3; i++) row[3 + i] = u[i] * (1 - f) + v[i] * f;
    for (int c = 0; c < 3; c++) row[c] = row[3 + c], row[3 + n3 + c] = row[n3 + c];
    uint8_t *d = dst + (size_t)y * w * 3;
    for (int i = 0; i < cw; i++) {
      const float *m = row + 3 + i * 3;
      if (m[-3] + m[-2] + m[-1] + m[0] + m[1] + m[2] + m[3] + m[4] + m[5] < 1) continue;
      for (int e = 0; e < 4 && i * CELL + e < w; e++) {
        const float *p = e < 2 ? m - 3 : m;
        uint8_t *o = d + (i * CELL + e) * 3;
        for (int c = 0; c < 3; c++) {
          int z = o[c] + (int)(p[c] * (1 - T[e]) + p[c + 3] * T[e]);
          o[c] = z > 255 ? 255 : z;
        }
      }
    }
  }
  free(mem);
  return 1;
}

int glow_skips(const uint8_t *p, size_t n, glow_box_t *out, int max) {
  int k = 0;
  for (size_t i = 8; i + 12 <= n;) {
    size_t l = (size_t)p[i] << 24 | (size_t)p[i + 1] << 16 | (size_t)p[i + 2] << 8 | p[i + 3];
    if (l > n - i - 12 || !memcmp(p + i + 4, "IDAT", 4)) break;
    if (!memcmp(p + i + 4, "tEXt", 4) && l > 4 && l < 1024 && !memcmp(p + i + 8, "raw", 4)) {
      char b[1024];
      memcpy(b, p + i + 12, l - 4), b[l - 4] = 0;
      int used = 0;
      for (char *q = b; k < max && sscanf(q, "%d %d %d %d%n", &out[k].x, &out[k].y, &out[k].w, &out[k].h, &used) == 4; q += used)
        if (out[k].x >= 0 && out[k].y >= 0 && out[k].w > 0 && out[k].h > 0 && out[k].x < 4096 && out[k].y < 4096 && out[k].w < 4096 && out[k].h < 4096) k++;
    }
    i += l + 12;
  }
  return k;
}

void glow_halo(const uint8_t *a, int stride, int w, int h, int m, uint8_t *out, int ostride) {
  int W = w + 2 * m, H = h + 2 * m, r = m / 2, d = 2 * r + 1;
  int *u = calloc((size_t)W * H * 2, sizeof *u), *v = u ? u + (size_t)W * H : NULL;
  for (int y = 0; u && y < h; y++)
    for (int x = 0; x < w; x++) u[(size_t)(y + m) * W + x + m] = a[(size_t)y * stride + x] * 16;
  for (int pass = 0; u && pass < 4; pass++) {  // across, down, across, down
    int len = pass & 1 ? H : W, lines = pass & 1 ? W : H, step = pass & 1 ? W : 1, next = pass & 1 ? 1 : W;
    for (int l = 0; l < lines; l++) {
      const int *s = u + (size_t)l * next;
      int *o = v + (size_t)l * next, sum = 0;
      for (int i = 0; i < r && i < len; i++) sum += s[i * step];
      for (int i = 0; i < len; i++) {
        if (i + r < len) sum += s[(i + r) * step];
        if (i - r - 1 >= 0) sum -= s[(i - r - 1) * step];
        o[i * step] = sum / d;
      }
    }
    int *t = u;
    u = v, v = t;
  }
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) out[(size_t)y * ostride + x] = u ? (uint8_t)(u[(size_t)y * W + x] / 16) : 0;
  free(u);  // after an even number of passes u is the block again
}
