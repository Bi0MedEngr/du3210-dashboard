// The music visualizer (Music page, in the looks that ask for one). The sound plays on some other
// speaker, so there is nothing to listen to: the song's id sets a tempo, a drum pattern and a tune,
// and the position in the song says where in them we are. Drawn from scratch, no Winamp code.
#include "viz.h"
#include <math.h>
#include <string.h>
#define NB 19
static uint32_t hash(uint32_t a) { a ^= a >> 16, a *= 0x7feb352d, a ^= a >> 15, a *= 0x846ca68b; return a ^ a >> 16; }
static float rnd(uint32_t a, uint32_t b) { return (hash(a * 0x9e3779b9u + b) >> 8) / 16777216.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static struct {
  uint32_t seed;
  float bpm, tune[32];
  uint16_t kick;  // which sixteenths of a bar
  int bass[8];
  float bar[NB], peak[NB], fall[NB], loud;  // loud: 1 playing, eases to 0 when paused
  float wave[VIZ_MAXW * 3];
  double last;
  uint32_t a[(VIZ_MAXW / 2) * (VIZ_MAXH / 2)], b[(VIZ_MAXW / 2) * (VIZ_MAXH / 2)];  // the warp's picture, half size
  int warm, calm;  // calm: frames drawn since the music stopped
} z;
static struct { float kick, snare, hat, bass, tune, e, bb, tb, beat; } n;  // the music right now

void viz_song(const char *id) {
  uint32_t s = 2166136261u;
  for (; *id && *id != '.'; id++) s = (s ^ (uint8_t)*id) * 16777619u;  // ".s0r": shuffle and repeat, not the song
  if (s == z.seed && z.bpm > 0) return;
  static const uint16_t K[6] = {0x1111, 0x0101, 0x0141, 0x0911, 0x0509, 0x1111};
  static const int8_t SC[5] = {0, 2, 4, 7, 9};
  z.seed = s, z.bpm = 84 + 58 * rnd(s, 1), z.kick = K[hash(s + 2) % 6];
  int at = 2;
  for (int i = 0; i < 32; i++) {
    at += (int)(rnd(s, 40 + i) * 5) - 2, at = at < 0 ? 1 : at > 9 ? 8 : at;
    z.tune[i] = rnd(s, 80 + i) < 0.22f ? -1 : 5.5f + (SC[at % 5] + 12 * (at / 5)) * 0.42f;
  }
  for (int i = 0; i < 8; i++) z.bass[i] = 1 + hash(s + 20 + i / 2) % 3;
}
static void listen(int pos, int dur) {
  float beat = pos / 60000.0f * z.bpm, six = beat * 4, f = six - floorf(six);
  int k = (int)six, bar = k / 16, sec = bar / 8;
  n.beat = beat;
  n.e = 0.62f + 0.38f * rnd(z.seed, 200 + sec);
  if (sec && rnd(z.seed, 300 + sec) < 0.16f && bar % 8 < 4) n.e *= 0.6f;  // a quiet passage
  n.e *= clampf(0.25f + pos / 5000.0f, 0, 1) * clampf((dur - pos) / 4000.0f, 0, 1);
  n.kick = n.snare = n.hat = 0;
  for (int i = 0; i < 6; i++) {
    int q = k - i;
    if (q < 0) break;
    float d = i + f;
    if (z.kick >> (q % 16) & 1) n.kick = fmaxf(n.kick, expf(-d * 0.75f));
    if (q % 8 == 4) n.snare = fmaxf(n.snare, expf(-d * 0.8f));
    if (q % 2 == 0) n.hat = fmaxf(n.hat, expf(-d * 1.8f) * (q % 4 ? 1 : 0.6f));
  }
  n.bb = z.bass[k / 4 % 8], n.bass = expf(-(k % 4 + f) * 0.28f);
  int t = k / 2 % 32;
  n.tb = z.tune[t], n.tune = n.tb < 0 ? 0 : expf(-(k % 2 + f) * 0.55f) * (0.7f + 0.3f * rnd(z.seed, 500 + k / 2));
  if (n.tb < 0) n.tb = 8;
}
static float bump(float i, float c, float s) { float d = (i - c) / s; return expf(-d * d); }
static void bands(double t, float dt) {
  uint32_t tick = (uint32_t)(t * 16);
  float ft = (float)(t * 16 - floor(t * 16));
  for (int i = 0; i < NB; i++) {
    float v = n.kick * bump(i, 0.4f, 1.6f) + 0.75f * n.bass * bump(i, n.bb, 1.3f) + 0.8f * n.tune * (bump(i, n.tb, 1.0f) + 0.5f * bump(i, n.tb + 3.6f, 0.9f) + 0.25f * bump(i, n.tb + 6.5f, 1.0f)) +
              0.6f * n.snare * bump(i, 9, 4.5f) + 0.6f * n.hat * bump(i, 16.5f, 2.4f);
    float a = rnd(tick, i), b = rnd(tick + 1, i);
    v += (0.24f - 0.006f * i) * (a + (b - a) * ft) + 0.05f;
    v = clampf(v * n.e, 0, 1) * z.loud;
    z.bar[i] = v > z.bar[i] ? z.bar[i] + (v - z.bar[i]) * clampf(dt * 28, 0, 1) : fmaxf(v, z.bar[i] - dt * 1.9f);
    if (z.bar[i] >= z.peak[i]) z.peak[i] = z.bar[i], z.fall[i] = -0.35f;  // hangs a moment, then drops
    else z.fall[i] += dt * 1.1f, z.peak[i] = fmaxf(z.bar[i], z.peak[i] - fmaxf(0, z.fall[i]) * dt);
  }
}
static void waves(int m, double t) {  // one sweep of an oscilloscope, -1..1
  float p1 = (float)fmod(t * 5.1, 2 * M_PI), p2 = (float)fmod(t * 7.7, 2 * M_PI), p3 = (float)fmod(t * 11.3, 2 * M_PI);
  float w1 = 2 * (float)M_PI * (m / 330.0f), a = z.loud * n.e;
  uint32_t r = hash((uint32_t)(t * 30));
  for (int i = 0; i < m; i++) {
    float x = (float)i / m, q = rnd(r, i / 2) * 2 - 1;
    z.wave[i] = a * (0.55f * n.kick * sinf(w1 * 1.4f * x + p1) + 0.40f * n.bass * sinf(w1 * (2.2f + n.bb) * x + p2) + 0.34f * n.tune * sinf(w1 * (3 + n.tb * 1.3f) * x + p3) +
                     0.10f * sinf(w1 * 5.3f * x - p1) + (0.05f + 0.16f * n.snare + 0.10f * n.hat) * q);
  }
}

static uint32_t rgb(float r, float g, float b) { return (uint32_t)clampf(r, 0, 255) << 16 | (uint32_t)clampf(g, 0, 255) << 8 | (uint32_t)clampf(b, 0, 255); }
static uint32_t mix(uint32_t p, uint32_t q, int a) {  // a of 256
  return (((p & 0xff00ff) * (256 - a) + (q & 0xff00ff) * a) >> 8 & 0xff00ff) | (((p >> 8 & 255) * (256 - a) + (q >> 8 & 255) * a) & 0xff00);
}
static void draw_bars(uint32_t *px, int w, int h) {
  static const float C[5][3] = {{26, 140, 22}, {48, 214, 32}, {224, 220, 40}, {238, 150, 24}, {240, 50, 26}};
  int seg = 8, rows = h / seg, bw = (w + 4) / NB, x0 = (w - (bw * NB - 4)) / 2;
  for (int i = 0; i < NB; i++) {
    int lit = (int)(z.bar[i] * rows + 0.5f), pk = (int)(z.peak[i] * rows + 0.5f);
    if (pk >= rows) pk = rows - 1;
    for (int r = 0; r < rows; r++) {
      float u = (float)r / (rows - 1) * 3.999f, k = u - (int)u;
      const float *a = C[(int)u], *b = C[(int)u + 1];
      uint32_t c = r < lit ? rgb(a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k) : r == pk && pk > 0 ? 0xb4b8c4 : 0x0d140f;
      int y0 = h - 2 - (r + 1) * seg + 2;
      for (int y = y0 < 0 ? 0 : y0; y < y0 + seg - 2 && y < h; y++)
        for (int x = 0; x < bw - 4; x++) px[y * w + x0 + i * bw + x] = c;
    }
  }
}
// A curve as spans from one column to the next, th thick, softened at the edges.
static void curve(uint32_t *px, int w, int h, const float *v, int n0, float amp, float th, uint32_t c, int glow) {
  float mid = h / 2.0f, py = mid - v[0] * amp;
  for (int x = 0; x < w; x++) {
    float y = mid - v[x * n0 / w] * amp, a = fminf(y, py) - th / 2, b = fmaxf(y, py) + th / 2;
    int y0 = (int)floorf(a) - glow, y1 = (int)ceilf(b) + glow;
    for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < h; j++) {
      float in = clampf(fminf(j + 1 - a, b - j), 0, 1);
      if (glow && in < 1) { float d = j < a ? a - j : j + 1 - b; in = fmaxf(in, 0.30f * clampf(1 - d / glow, 0, 1)); }
      if (in > 0) px[j * w + x] = mix(px[j * w + x], c, (int)(in * 256));
    }
    py = y;
  }
}
// The one with the feedback: every frame is the last one, turned, zoomed, bent and a little darker,
// with the wave drawn on it anew.
static uint32_t hue(float h, float v) {
  float r = 0.5f + 0.5f * cosf(h), g = 0.5f + 0.5f * cosf(h - 2.094f), b = 0.5f + 0.5f * cosf(h + 2.094f);
  return rgb(255 * v * (0.12f + 0.88f * r), 255 * v * (0.12f + 0.88f * g), 255 * v * (0.12f + 0.88f * b));
}
static inline void add(uint32_t *p, uint32_t c, int a) {
  uint32_t q = *p, rb = (q & 0xff00ff) + ((c & 0xff00ff) * a >> 8 & 0xff00ff), g = (q & 0xff00) + ((c >> 8 & 255) * a & 0xff00);
  uint32_t o = rb & 0x1000100;
  rb |= o - (o >> 8);
  if (g & 0x10000) g = 0xff00;
  *p = (rb & 0xff00ff) | (g & 0xff00);
}
static void dot(int w, int h, float x, float y, uint32_t c, float a) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  if (xi < 0 || yi < 0 || xi >= w - 1 || yi >= h - 1) return;
  float fx = x - xi, fy = y - yi;
  uint32_t *p = z.a + yi * w + xi;
  a *= 256;
  add(p, c, (int)(a * (1 - fx) * (1 - fy))), add(p + 1, c, (int)(a * fx * (1 - fy))), add(p + w, c, (int)(a * (1 - fx) * fy)), add(p + w + 1, c, (int)(a * fx * fy));
}
static void seg(int w, int h, float x0, float y0, float x1, float y1, uint32_t c, float a) {
  int k = (int)(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1);
  for (int i = 0; i < k; i++) dot(w, h, x0 + (x1 - x0) * i / k, y0 + (y1 - y0) * i / k, c, a);
}
static void warp(uint32_t *px, int W, int H, double t, float dt) {
  int w = W / 2, h = H / 2;
  if (!z.warm) memset(z.a, 0, sizeof z.a), z.warm = 1;
  float part = n.beat / 32, mix2 = clampf((part - floorf(part)) * 12, 0, 1);  // a new way of moving every 8 bars
  float v[5], was[5];
  for (int s = 0; s < 2; s++) {
    uint32_t p = (uint32_t)part - (s && part >= 1);
    float *o = s ? was : v;
    o[0] = 0.978f + 0.030f * rnd(z.seed + p, 600), o[1] = 0.050f * (rnd(z.seed + p, 601) - 0.5f), o[2] = 0.004f + 0.010f * rnd(z.seed + p, 602), o[3] = 2 + 5 * rnd(z.seed + p, 603), o[4] = rnd(z.seed + p, 604);
  }
  for (int i = 0; i < 4; i++) v[i] = was[i] + (v[i] - was[i]) * mix2;
  float step = clampf(dt * 30, 0.4f, 2), zoom = powf(v[0] - 0.012f * n.kick * z.loud, step), rot = v[1] * step, bend = v[2] * step;
  enum { G = 11 };
  static float gx[G + 1][G + 1], gy[G + 1][G + 1];
  float cr = cosf(rot), sr = sinf(rot), tt = (float)fmod(t, 6283);
  for (int j = 0; j <= G; j++)
    for (int i = 0; i <= G; i++) {
      float x = (float)i / G - 0.5f, y = (float)j / G - 0.5f, rr = sqrtf(x * x + y * y), q = zoom - 0.02f * step * rr;
      float sx = (x * cr - y * sr) * q + bend * sinf(tt * 0.7f + y * v[3] * 3), sy = (x * sr + y * cr) * q + bend * cosf(tt * 0.6f + x * v[3] * 3);
      gx[j][i] = (sx + 0.5f) * w * 256, gy[j][i] = (sy + 0.5f) * h * 256;
    }
  int keep = (int)(256 * powf(0.962f, step));
  for (int y = 0; y < h; y++) {
    float gj = (float)y * G / h;
    int j = (int)gj;
    float fj = gj - j;
    uint32_t *o = z.b + y * w;
    for (int i = 0; i < G; i++) {
      int x0 = i * w / G, x1 = (i + 1) * w / G;
      float ax = gx[j][i] + (gx[j + 1][i] - gx[j][i]) * fj, bx = gx[j][i + 1] + (gx[j + 1][i + 1] - gx[j][i + 1]) * fj;
      float ay = gy[j][i] + (gy[j + 1][i] - gy[j][i]) * fj, by = gy[j][i + 1] + (gy[j + 1][i + 1] - gy[j][i + 1]) * fj;
      int u = (int)(ax * 256), du = (int)((bx - ax) * 256 / (x1 - x0)), q = (int)(ay * 256), dq = (int)((by - ay) * 256 / (x1 - x0));
      for (int x = x0; x < x1; x++, u += du, q += dq) {
        int sx = u >> 16, sy = q >> 16, fx = u >> 8 & 255, fy = q >> 8 & 255;
        if (sx < 0 || sy < 0 || sx >= w - 1 || sy >= h - 1) { o[x] = 0; continue; }
        const uint32_t *p = z.a + sy * w + sx;
        uint32_t rb0 = ((p[0] & 0xff00ff) * (256 - fx) + (p[1] & 0xff00ff) * fx) >> 8 & 0xff00ff, rb1 = ((p[w] & 0xff00ff) * (256 - fx) + (p[w + 1] & 0xff00ff) * fx) >> 8 & 0xff00ff;
        uint32_t g0 = ((p[0] >> 8 & 255) * (256 - fx) + (p[1] >> 8 & 255) * fx) >> 8, g1 = ((p[w] >> 8 & 255) * (256 - fx) + (p[w + 1] >> 8 & 255) * fx) >> 8;
        uint32_t rb = (rb0 * (256 - fy) + rb1 * fy) >> 8 & 0xff00ff, g = (g0 * (256 - fy) + g1 * fy) >> 8;
        o[x] = (rb * keep >> 8 & 0xff00ff) | (g * keep & 0xff00);
      }
    }
  }
  memcpy(z.a, z.b, (size_t)w * h * 4);
  float hh = rnd(z.seed, 7) * 6.28f + n.beat * 0.10f, r0 = h * (0.17f + 0.07f * n.kick * z.loud), cx = w * (0.5f + 0.11f * sinf(tt * 0.37f)), cy = h * (0.5f + 0.11f * cosf(tt * 0.29f)), pow1 = 0.34f + 0.46f * z.loud;
  int form = v[4] < 0.45f ? 0 : v[4] < 0.75f ? 1 : 2, m = 120;
  float lx = 0, ly = 0;
  for (int i = 0; i <= m; i++) {
    float a = 2 * (float)M_PI * i / m, s = z.wave[i % m], x, y;
    if (form == 1) x = w * (0.06f + 0.88f * i / m), y = h * 0.5f + s * h * 0.30f + h * 0.10f * sinf(tt * 0.5f);
    else {
      float ease = i > m - 14 ? (m - i) / 14.0f : 1;  // the ends of the ring meet
      float r = r0 + (s * ease + z.wave[0] * (1 - ease)) * h * 0.13f;
      if (form == 2) r *= 0.8f + 0.35f * cosf(a * (3 + (z.seed & 1) * 2) + tt * 0.8f);
      x = cx + r * cosf(a + tt * 0.3f), y = cy + r * sinf(a + tt * 0.3f);
    }
    if (i) seg(w, h, lx, ly, x, y, hue(hh + 1.1f * sinf(a), 1), pow1);
    lx = x, ly = y;
  }
  if (n.snare > 0.75f && z.loud > 0.5f)  // sparks on the backbeat
    for (int i = 0; i < 10; i++) {
      float a = 6.28f * rnd((uint32_t)n.beat + z.seed, 700 + i), r = h * (0.25f + 0.2f * rnd((uint32_t)n.beat, 720 + i));
      for (int k = 0; k < 4; k++) dot(w, h, cx + r * cosf(a) + (k & 1), cy + r * sinf(a) + (k >> 1), hue(hh + 3.1f, 1), 0.9f);
    }
  for (int y = 0; y < H; y++) {  // twice the size, smoothed
    int sy = y / 2 < h ? y / 2 : h - 1, sy1 = (y & 1) && sy < h - 1 ? sy + 1 : sy;
    const uint32_t *p = z.a + sy * w, *q = z.a + sy1 * w;
    uint32_t *o = px + y * W;
    for (int x = 0; x < w; x++) {
      uint32_t c = ((p[x] ^ q[x]) >> 1 & 0x7f7f7f) + (p[x] & q[x]), d = x < w - 1 ? ((p[x + 1] ^ q[x + 1]) >> 1 & 0x7f7f7f) + (p[x + 1] & q[x + 1]) : c;
      o[x * 2] = c, o[x * 2 + 1] = ((c ^ d) >> 1 & 0x7f7f7f) + (c & d);
    }
    if (W & 1) o[W - 1] = o[W - 2];
  }
}

int viz_frame(uint32_t *px, const uint32_t *bg, int w, int h, int kind, int mode, const uint8_t *ink, int pos_ms, int dur_ms, int playing, double t) {
  float dt = clampf((float)(t - z.last), 0.001f, 0.1f);
  if (w > VIZ_MAXW * 3 || (kind == VIZ_FULL && (w > VIZ_MAXW || h > VIZ_MAXH))) return 0;
  z.last = t;
  z.loud = playing ? fminf(1, z.loud + dt * 3) : fmaxf(0, z.loud - dt * 2.2f);
  if (mode != VIZ_WARP || kind != VIZ_FULL) z.warm = z.calm = 0;
  listen(pos_ms, dur_ms), bands(t, dt), waves(kind == VIZ_FULL && mode == VIZ_WARP ? 120 : w, t);
  float top = 0;
  for (int i = 0; i < NB; i++) top = fmaxf(top, z.peak[i]);
  if (kind == VIZ_FULL && mode == VIZ_WARP) {
    z.calm = playing || z.loud > 0 ? 0 : z.calm + 1;
    warp(px, w, h, t, dt);
    return z.calm < 45;  // a glowing ring is left
  }
  memcpy(px, bg, (size_t)w * h * 4);
  if (kind == VIZ_FULL && mode == VIZ_BARS) draw_bars(px, w, h);
  else if (kind == VIZ_FULL) curve(px, w, h, z.wave, w, h * 0.42f, 3, 0xe8ecf4, 5);
  else curve(px, w, h, z.wave, w, h * 0.52f, 2.2f, (uint32_t)ink[0] << 16 | ink[1] << 8 | ink[2], 4);
  return playing || z.loud > 0 || (kind == VIZ_FULL && mode == VIZ_BARS && top > 0.004f);
}
