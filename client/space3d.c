// Software 3D for the Space page: the Earth as lit right now, the aurora forecast as standing
// rays, the magnetosphere shaped by the measured solar wind, the wind itself as particles, and
// the Sun with NASA's newest picture on it. Built with -O3 -ffast-math (build.sh): the sphere
// loops are NEON (the host tests need an ARM Mac).
// Distances are squeezed for display (squeeze()); directions, light and shapes are real.
#include "space3d.h"
#include <arm_neon.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ARM_FEATURE_SIMD32
#include <arm_acle.h>
#endif

typedef struct { float x, y, z; } v3;
static inline v3 V(float x, float y, float z) { return (v3){x, y, z}; }
static inline float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3 cross(v3 a, v3 b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline v3 add(v3 a, v3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline v3 mul(v3 a, float k) { return V(a.x * k, a.y * k, a.z * k); }
static inline v3 norm(v3 a) { return mul(a, 1 / sqrtf(dot(a, a) + 1e-12f)); }
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float SIN[1024];
static inline float fsin(float a) { return SIN[(int)(a * (1024 / 6.2831853f) + 1024 * 512) & 1023]; }  // to about 0.006
static float rnd(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return (*s >> 8) / 16777216.0f; }

// ---- pixels
static uint32_t *B;
static inline uint32_t addsat(uint32_t a, uint32_t b) {
#ifdef __ARM_FEATURE_SIMD32
  return __uqadd8(a, b);
#else
  uint32_t o = 0;
  for (int k = 0; k < 32; k += 8) {
    uint32_t v = ((a >> k) & 255) + ((b >> k) & 255);
    o |= (v > 255 ? 255 : v) << k;
  }
  return o;
#endif
}
static inline uint32_t scale8(uint32_t c, unsigned a) {  // a 0..256
  return (((c & 0xff00ff) * a >> 8) & 0xff00ff) | (((c >> 8 & 0xff) * a) & 0xff00);
}
static inline void glow(int x, int y, uint32_t c) {
  if ((unsigned)x < SP_W && (unsigned)y < SP_H) B[y * SP_W + x] = addsat(B[y * SP_W + x], c);
}
static void dot2(float x, float y, uint32_t c, float a) {  // additive, on a sub-pixel position
  int ix = (int)floorf(x), iy = (int)floorf(y);
  float fx = x - ix, fy = y - iy;
  a = clampf(a, 0, 1) * 256;
  glow(ix, iy, scale8(c, (unsigned)(a * (1 - fx) * (1 - fy)))), glow(ix + 1, iy, scale8(c, (unsigned)(a * fx * (1 - fy))));
  glow(ix, iy + 1, scale8(c, (unsigned)(a * (1 - fx) * fy))), glow(ix + 1, iy + 1, scale8(c, (unsigned)(a * fx * fy)));
}
static void line(float x0, float y0, float x1, float y1, uint32_t c, float a0, float a1) {  // additive, antialiased
  if ((x0 < 0 && x1 < 0) || (y0 < 0 && y1 < 0) || (x0 >= SP_W && x1 >= SP_W) || (y0 >= SP_H && y1 >= SP_H)) return;
  float dx = x1 - x0, dy = y1 - y0, m = fmaxf(fabsf(dx), fabsf(dy));
  if (m > 3000) return;
  int n = (int)m + 1, steep = fabsf(dy) > fabsf(dx);
  float k = 1.0f / n;
  for (int i = 0; i < n; i++) {
    float t = i * k, x = x0 + dx * t, y = y0 + dy * t, a = clampf(a0 + (a1 - a0) * t, 0, 1) * 256;
    if (steep) {
      int ix = (int)floorf(x);
      float f = x - ix;
      glow(ix, (int)y, scale8(c, (unsigned)(a * (1 - f)))), glow(ix + 1, (int)y, scale8(c, (unsigned)(a * f)));
    } else {
      int iy = (int)floorf(y);
      float f = y - iy;
      glow((int)x, iy, scale8(c, (unsigned)(a * (1 - f)))), glow((int)x, iy + 1, scale8(c, (unsigned)(a * f)));
    }
  }
}

static inline void mix(int x, int y, uint32_t c, unsigned a) {  // a 0..256
  if ((unsigned)x >= SP_W || (unsigned)y >= SP_H) return;
  uint32_t *p = &B[y * SP_W + x];
  *p = scale8(*p, 256 - a) + scale8(c, a);
}
static void solid(float x0, float y0, float x1, float y1, uint32_t c, float a, float w) {  // covering, not adding: to read over daylight
  if ((x0 < 0 && x1 < 0) || (y0 < 0 && y1 < 0) || (x0 >= SP_W && x1 >= SP_W) || (y0 >= SP_H && y1 >= SP_H)) return;
  float dx = x1 - x0, dy = y1 - y0, m = fmaxf(fabsf(dx), fabsf(dy)), h = w * 0.5f;
  if (m > 3000) return;
  int n = (int)m + 1, steep = fabsf(dy) > fabsf(dx);
  float k = 1.0f / n, st = sqrtf(dx * dx + dy * dy + 1e-6f) / (m + 1e-3f);
  h *= st;
  for (int i = 0; i < n; i++) {
    float x = x0 + dx * i * k, y = y0 + dy * i * k, u = steep ? x : y;
    for (int q = (int)floorf(u - h); q <= (int)floorf(u + h); q++) {
      float cov = fminf(q + 1, u + h) - fmaxf(q, u - h);
      if (cov > 0) mix(steep ? q : (int)x, steep ? (int)y : q, c, (unsigned)(cov * a * 256));
    }
  }
}
static void quad(const float *q, uint32_t c, float a) {  // four screen points, convex
  float y0 = 1e9f, y1 = -1e9f;
  for (int i = 0; i < 4; i++) y0 = fminf(y0, q[i * 2 + 1]), y1 = fmaxf(y1, q[i * 2 + 1]);
  for (int y = (int)clampf(floorf(y0), 0, SP_H); y < clampf(ceilf(y1), 0, SP_H); y++) {
    float l = 1e9f, r = -1e9f, yc = clampf(y + 0.5f, y0, y1);
    for (int i = 0; i < 4; i++) {
      const float *p = q + i * 2, *n = q + (i + 1) % 4 * 2;
      if ((p[1] <= yc) == (n[1] <= yc)) continue;
      float x = p[0] + (n[0] - p[0]) * (yc - p[1]) / (n[1] - p[1]);
      l = fminf(l, x), r = fmaxf(r, x);
    }
    float v = fminf(y + 1, y1) - fmaxf(y, y0);
    for (int x = (int)clampf(floorf(l), 0, SP_W); x < clampf(ceilf(r), 0, SP_W); x++) mix(x, y, c, (unsigned)(256 * a * clampf(v, 0, 1) * clampf(fminf(x + 1, r) - fmaxf(x, l), 0, 1)));
  }
}

// ---- camera
#define FOCAL 950.0f
static v3 CP, CF, CR, CU;  // position, forward, right, up
static void camera(const sp_cam_t *c) {
  float cp = cosf(c->pitch);
  v3 d = V(cp * cosf(c->yaw), cp * sinf(c->yaw), sinf(c->pitch));
  CP = add(V(c->tx, c->ty, c->tz), mul(d, c->dist));
  CF = mul(d, -1);
  v3 u = V(c->ux, c->uy, c->uz);
  CR = norm(cross(CF, dot(u, u) > 0.01f ? u : V(0, 0, 1)));
  CU = cross(CR, CF);
}
static inline int proj(v3 p, float *sx, float *sy) {
  v3 q = add(p, mul(CP, -1));
  float z = dot(q, CF);
  if (z < 0.15f) return 0;
  float k = FOCAL / z;
  *sx = SP_W * 0.5f + dot(q, CR) * k, *sy = SP_H * 0.5f - dot(q, CU) * k;
  return 1;
}
static inline int behind_sphere(v3 p, v3 c, float r) {  // hidden from the camera by a sphere?
  v3 d = add(p, mul(CP, -1)), o = add(c, mul(CP, -1));
  float dd = dot(d, d), t = dot(o, d) / dd;
  if (t <= 0 || t >= 1) return 0;
  v3 m = add(mul(d, t), mul(o, -1));
  return dot(m, m) < r * r;
}
int sp_project(float x, float y, float z, float *sx, float *sy) {
  return proj(V(x, y, z), sx, sy) && !behind_sphere(V(x, y, z), V(0, 0, 0), 1);
}

// ---- textures
uint32_t *sp_earth_tex(const uint8_t *d, const uint8_t *g) {
  uint32_t *o = malloc((size_t)SP_OCT * SP_OCT * 4);
  for (int i = 0; o && i < SP_OCT * SP_OCT; i++) o[i] = (uint32_t)g[i] << 24 | (uint32_t)d[i * 3] << 16 | (uint32_t)d[i * 3 + 1] << 8 | d[i * 3 + 2];
  return o;
}
#define SUN_DISC 0.3965f  // the disc's radius in SDO's "latest" pictures, as a part of their width
uint32_t *sp_moon_tex(const uint8_t *d, const uint8_t *g) {
  const int n = SP_MOON, h = n / 2;
  uint32_t *o = malloc((size_t)(n * n + h * h) * 4), *q = o + n * n;
  for (int i = 0; o && i < n * n; i++) o[i] = (uint32_t)g[i] << 24 | (uint32_t)d[i * 3] << 16 | (uint32_t)d[i * 3 + 1] << 8 | d[i * 3 + 2];
  for (int i = 0; o && i < h * h; i++) {  // for when it is small
    const uint32_t *a = o + (i / h * 2) * n + i % h * 2;
    q[i] = 0;
    for (int k = 0; k < 32; k += 8) q[i] |= ((a[0] >> k & 255) + (a[1] >> k & 255) + (a[n] >> k & 255) + (a[n + 1] >> k & 255) + 2) / 4 << k;
  }
  return o;
}
int sp_sun_tex(const uint8_t *rgb, int n, sp_sun_t *s) {
  int N = SP_SUN_OCT;
  s->n = n, s->oct = malloc((size_t)N * N * 4), s->img = malloc((size_t)n * n * 4);
  if (!s->oct || !s->img) return free(s->oct), free(s->img), memset(s, 0, sizeof *s), 0;
  for (int i = 0; i < n * n; i++) {
    int y = i / n;
    // the caption in the bottom left corner is not part of the Sun
    s->img[i] = y > n * 0.945f && i % n < n * 0.55f ? 0 : (uint32_t)rgb[i * 3] << 16 | (uint32_t)rgb[i * 3 + 1] << 8 | rgb[i * 3 + 2];
  }
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float u = (i + 0.5f) / N * 2 - 1, v = (j + 0.5f) / N * 2 - 1, z = 1 - fabsf(u) - fabsf(v), x = u, y = v;
      if (z < 0) x = (1 - fabsf(v)) * (u < 0 ? -1 : 1), y = (1 - fabsf(u)) * (v < 0 ? -1 : 1);
      v3 p = norm(V(x, y, z));
      // Seen from the Earth (looking to +X): west is -y, north up. The far side mirrors the near one.
      float R = SUN_DISC * n * 0.985f, px = n * 0.5f - p.y * R - 0.5f, py = n * 0.5f - p.z * R - 0.5f;
      int ix = (int)px, iy = (int)py;
      float fx = px - ix, fy = py - iy;
      uint32_t o = 0;
      for (int k = 0; k < 3; k++) {
        const uint8_t *q = rgb + (iy * n + ix) * 3 + k;
        float a = (q[0] * (1 - fx) + q[3] * fx) * (1 - fy) + (q[n * 3] * (1 - fx) + q[n * 3 + 3] * fx) * fy;
        o = o << 8 | (uint32_t)a;
      }
      s->oct[j * N + i] = o;
    }
  return 1;
}

// NOAA's OVATION grid, "[lon, lat, percent]" for every degree, to rays standing on the oval.
sp_ray_t *sp_aurora_parse(const char *s, long len, int *count, int *peak) {
  const char *e = s + len, *p = memchr(s, '[', len);
  int cap = 24000, n = 0;
  sp_ray_t *r = malloc(cap * sizeof *r);
  uint32_t seed = 7;
  *peak = 0, *count = 0;
  if (!r) return NULL;
  const char *c = p;  // skip the header's own bracket ("Data Format": "[Longitude, ...")
  while (c && c < e && !(c[1] == '[')) c = memchr(c + 1, '[', e - c - 1);
  if (!c) return free(r), NULL;
  c++;
  int seen = 0;
  while (c < e && *c == '[') {
    int v[3] = {0};
    c++;
    for (int k = 0; k < 3 && c < e; k++) {
      int neg = 0, d = 0;
      while (c < e && (*c == ' ' || *c == ',')) c++;
      if (c < e && *c == '-') neg = 1, c++;
      while (c < e && *c >= '0' && *c <= '9') d = d * 10 + (*c++ - '0');
      if (c < e && *c == '.') for (c++; c < e && *c >= '0' && *c <= '9';) c++;
      v[k] = neg ? -d : d;
    }
    while (c < e && *c != '[') c++;
    seen++;
    if (v[2] > *peak && v[2] <= 100) *peak = v[2];
    if (v[2] < 3 || abs(v[1]) < 35 || abs(v[1]) > 89) continue;
    int m = abs(v[1]) < 76 ? 2 : 1;  // longitudes crowd toward the pole
    for (int k = 0; k < m && n < cap; k++) {
      float lon = (v[0] + rnd(&seed)) * (float)M_PI / 180, lat = (v[1] + rnd(&seed) - 0.5f) * (float)M_PI / 180;
      float a = clampf(v[2] / 60.0f, 0, 1);
      r[n++] = (sp_ray_t){cosf(lat) * cosf(lon), cosf(lat) * sinf(lon), sinf(lat), 0.10f + 0.75f * powf(a, 0.7f), 0.035f + 0.085f * powf(a, 0.5f) * (0.6f + 0.8f * rnd(&seed)), lon * 9};
    }
  }
  if (seen < 60000) return free(r), NULL;  // cut off, or another format
  *count = n;
  return r;
}

// ---- the world: attitude, magnetosphere
void sp_subsolar(double ut, double *lat, double *lon) {  // good to ~0.01 deg (Astronomical Almanac's low-precision Sun)
  double r = M_PI / 180, n = ut / 86400.0 + 2440587.5 - 2451545.0;
  double L = fmod(280.460 + 0.9856474 * n, 360), g = fmod(357.528 + 0.9856003 * n, 360) * r;
  double l = (L + 1.915 * sin(g) + 0.020 * sin(2 * g)) * r, ob = (23.439 - 0.0000004 * n) * r;
  double ra = atan2(cos(ob) * sin(l), cos(l)), dec = asin(sin(ob) * sin(l));
  double gmst = fmod(280.46061837 + 360.98564736629 * n, 360);
  *lat = dec / r;
  *lon = fmod(ra / r - gmst + 540 + 720, 360) - 180;
}
static v3 EX, EY, EZ;  // the Earth-fixed axes (lon 0, lon 90 E, north) in the world
static v3 MX, MY, MZ;  // the dipole's, MZ to the north geomagnetic pole
static v3 e2w(float x, float y, float z) { return add(add(mul(EX, x), mul(EY, y)), mul(EZ, z)); }
static float mp_r0 = 10, mp_al = 0.58f, mp_bz, mp_v = 400, mp_n = 5, mp_x = 1e-7f;
static float squeeze(float r) { return 1 + (r - 1) * 0.2f; }
static float shue(float ct) { return mp_r0 * powf(2 / (1 + ct + 0.02f), mp_al); }  // ct: cosine of the angle from the Sun
#define TAB 96
#define TAB_X0 -9.0f
#define TAB_X1 5.0f
static float half[TAB];  // the magnetopause's half width at x, world units
#define NLINE 36
#define NPT 44
static v3 fl[NLINE][NPT];
static uint8_t fl_l[NLINE];
float sp_yaw_of(float lon_deg) {  // the camera yaw that looks down on a longitude
  v3 p = e2w(cosf(lon_deg * (float)M_PI / 180), sinf(lon_deg * (float)M_PI / 180), 0);
  return atan2f(p.y, p.x);
}
double sp_standoff(void) { return mp_r0; }
float sp_nose(void) { return squeeze(mp_r0); }
void sp_attitude(double ut) {
  double slat, slon;
  sp_subsolar(ut, &slat, &slon);
  float d = slat * M_PI / 180, l = slon * M_PI / 180;
  v3 ax = V(sinf(d), 0, cosf(d)), a = V(cosf(d), 0, -sinf(d)), b = V(0, 1, 0);  // a: the equator below the Sun, b: 90 deg east of it
  EZ = ax;
  EX = add(mul(a, cosf(-l)), mul(b, sinf(-l)));
  EY = cross(EZ, EX);
}
void sp_e2w(const float e[3], float o[3]) {
  v3 p = e2w(e[0], e[1], e[2]);
  o[0] = p.x, o[1] = p.y, o[2] = p.z;
}
void sp_dir(float lat, float lon, float o[3]) {
  float r = (float)M_PI / 180, c = cosf(lat * r);
  o[0] = c * cosf(lon * r), o[1] = c * sinf(lon * r), o[2] = sinf(lat * r);
}
void sp_world(double ut, const sp_wx_t *wx) {
  sp_attitude(ut);
  float pl = 80.8f * M_PI / 180, po = -72.8f * M_PI / 180;
  MZ = e2w(cosf(pl) * cosf(po), cosf(pl) * sinf(po), sinf(pl));
  MY = norm(cross(MZ, V(1, 0, 0)));
  MX = cross(MY, MZ);
  // Magnetopause: Shue et al. 1998, from the wind's pressure and Bz.
  mp_v = clampf(wx->speed, 200, 1500), mp_n = clampf(wx->density, 0.1f, 80), mp_bz = clampf(wx->bz, -30, 30), mp_x = wx->xray;
  float pd = 1.6726e-6f * mp_n * mp_v * mp_v;
  mp_r0 = clampf((10.22f + 1.29f * tanhf(0.184f * (mp_bz + 8.14f))) * powf(pd, -1 / 6.6f), 5, 15);
  mp_al = clampf((0.58f - 0.007f * mp_bz) * (1 + 0.024f * logf(pd)), 0.4f, 0.8f);
  memset(half, 0, sizeof half);
  float px = squeeze(mp_r0), pw = 0;
  for (int i = 1; i <= 400; i++) {
    float th = i * 2.9f / 400, r = squeeze(shue(cosf(th))), x = r * cosf(th), w = r * sinf(th);
    for (int k = 0; k < TAB; k++) {
      float tx = TAB_X0 + (TAB_X1 - TAB_X0) * k / (TAB - 1);
      if (tx <= px && tx > x) half[k] = pw + (w - pw) * (px - tx) / (px - x + 1e-6f);
    }
    px = x, pw = w;
  }
  const float L[3] = {3.2f, 6.2f, mp_r0 * 1.08f};  // the outermost reach the magnetopause
  for (int i = 0; i < NLINE; i++) {
    int s = i % 3;
    float ph = (i / 3 + (s == 1 ? 0.5f : 0)) * 2 * M_PI / (NLINE / 3), lam = acosf(sqrtf(1 / L[s]));
    fl_l[i] = s;
    for (int k = 0; k < NPT; k++) {
      float q = -lam + 2 * lam * k / (NPT - 1), c = cosf(q), r = L[s] * c * c;
      v3 u = add(add(mul(MX, c * cosf(ph)), mul(MY, c * sinf(ph))), mul(MZ, sinf(q)));
      float cap = 0.93f * shue(u.x), rr = r / powf(1 + powf(r / cap, 6), 1 / 6.0f);  // pressed in on the day side
      v3 p = mul(u, squeeze(rr));
      if (p.x < 0) p.x *= 1 + 0.55f * -p.x * (0.4f + 0.3f * s), p.z *= 1 - 0.05f * clampf(-p.x, 0, 6);  // drawn out into the tail
      fl[i][k] = p;
    }
  }
}

// ---- spheres. Per pixel: the ray's hit point (as a unit normal), light, one texel. Four pixels
// at a time in NEON, because the compiler won't vectorize square roots and divisions on ARMv7.
typedef float32x4_t f4;
#define F4(x) vdupq_n_f32(x)
#define MLA(a, b, c) vmlaq_f32(a, b, c)
static inline f4 rsq(f4 a) {  // 1/sqrt, to about 16 bits: plenty for a 1024 texture
  f4 e = vrsqrteq_f32(a);
  return vmulq_f32(e, vrsqrtsq_f32(vmulq_f32(a, e), e));
}
static inline f4 rcp(f4 a) { f4 e = vrecpeq_f32(a); return vmulq_f32(e, vrecpsq_f32(a, e)); }
static inline f4 clamp01(f4 a) { return vminq_f32(vmaxq_f32(a, F4(0)), F4(1)); }
static int sphere_box(v3 c, float r, float grow, int *x0, int *y0, int *x1, int *y1, float *sx, float *sy, float *rp) {
  v3 o = add(c, mul(CP, -1));
  float z = dot(o, CF), d2 = dot(o, o);
  if (z < r * 0.5f || d2 < r * r * 1.05f || !proj(c, sx, sy)) return 0;
  *rp = FOCAL * r / sqrtf(d2 - r * r);
  // Off axis a sphere's outline is an ellipse stretched away from the center: pad for it.
  float off = hypotf(*sx - SP_W * 0.5f, *sy - SP_H * 0.5f) / FOCAL, R = *rp * grow * (1 + 0.6f * off * off) + *rp * off * r / z + 2;
  *x0 = (int)clampf(*sx - R, 0, SP_W), *x1 = (int)clampf(*sx + R + 1, 0, SP_W);
  *y0 = (int)clampf(*sy - R, 0, SP_H), *y1 = (int)clampf(*sy + R + 1, 0, SP_H);
  return *x0 < *x1 && *y0 < *y1;
}
typedef struct { v3 o, b, s; float C, k, ir; } ray_t;  // one row's rays against one sphere
static ray_t row_ray(v3 c, float r, float rp, int y) {
  ray_t R;
  R.o = add(CP, mul(c, -1)), R.s = mul(CR, 1 / FOCAL), R.ir = 1 / r;
  R.b = add(add(CF, mul(CU, (SP_H * 0.5f - y - 0.5f) / FOCAL)), mul(R.s, 0.5f - SP_W * 0.5f));  // at x = 0
  R.C = dot(R.o, R.o) - r * r, R.k = FOCAL * FOCAL / (2 * rp * R.C);
  return R;
}
// The pixels of a row the sphere covers, [*a, *b), from the quadratic; 0 = none.
static int row_span(const ray_t *R, int x0, int x1, int *a, int *b) {
  float A = dot(R->s, R->s), Bq = dot(R->b, R->s), D = dot(R->b, R->b), H = dot(R->o, R->b), G = dot(R->o, R->s);
  float qa = G * G - A * R->C, qb = H * G - Bq * R->C, qc = H * H - D * R->C, d = qb * qb - qa * qc;  // (H+Gx)^2 - |b+sx|^2 C > 0
  if (qa >= 0 || d <= 0) return 0;
  d = sqrtf(d);
  float l = (-qb + d) / qa, r = (-qb - d) / qa;
  *a = (int)clampf(ceilf(l), x0, x1), *b = (int)clampf(floorf(r) + 1, x0, x1);
  return *a < *b;
}
typedef struct { f4 x, y, z, v, cov; } hit_t;  // normal, cosine to the viewer, coverage
static inline hit_t hit4(const ray_t *R, f4 q) {
  f4 dx = MLA(F4(R->b.x), F4(R->s.x), q), dy = MLA(F4(R->b.y), F4(R->s.y), q), dz = MLA(F4(R->b.z), F4(R->s.z), q);
  f4 a = MLA(MLA(vmulq_f32(dx, dx), dy, dy), dz, dz), h = MLA(MLA(vmulq_n_f32(dx, R->o.x), dy, F4(R->o.y)), dz, F4(R->o.z));
  f4 D = vmaxq_f32(vmlsq_f32(vmulq_f32(h, h), a, F4(R->C)), F4(1e-7f)), w = vmulq_f32(D, rsq(D)), ia = rcp(a);
  f4 t = vmulq_f32(vnegq_f32(vaddq_f32(h, w)), ia), ir = F4(R->ir);
  hit_t o;
  o.x = vmulq_f32(MLA(F4(R->o.x), t, dx), ir), o.y = vmulq_f32(MLA(F4(R->o.y), t, dy), ir), o.z = vmulq_f32(MLA(F4(R->o.z), t, dz), ir);
  o.v = vmulq_f32(vmulq_f32(w, ir), rsq(a)), o.cov = clamp01(vmulq_n_f32(D, R->k));
  return o;
}
static inline __attribute__((always_inline)) uint32x4_t texel4xy(const uint32_t *tex, int n, const v3 *m, const hit_t *p, f4 *px, f4 *py) {  // octahedral lookup
  f4 x = MLA(MLA(vmulq_n_f32(p->x, m[0].x), p->y, F4(m[0].y)), p->z, F4(m[0].z));
  f4 y = MLA(MLA(vmulq_n_f32(p->x, m[1].x), p->y, F4(m[1].y)), p->z, F4(m[1].z));
  f4 z = MLA(MLA(vmulq_n_f32(p->x, m[2].x), p->y, F4(m[2].y)), p->z, F4(m[2].z));
  f4 s = rcp(vaddq_f32(vaddq_f32(vabsq_f32(x), vabsq_f32(y)), vabsq_f32(z))), u = vmulq_f32(x, s), v = vmulq_f32(y, s), one = F4(1);
  *px = x, *py = y;
  uint32x4_t sg = vdupq_n_u32(0x80000000u), lo = vcltq_f32(z, F4(0));
  f4 fu = vbslq_f32(sg, u, vsubq_f32(one, vabsq_f32(v))), fv = vbslq_f32(sg, v, vsubq_f32(one, vabsq_f32(u)));
  u = vbslq_f32(lo, fu, u), v = vbslq_f32(lo, fv, v);
  f4 hn = F4(n * 0.5f), top = F4(n - 1);
  int32x4_t iu = vcvtq_s32_f32(vminq_f32(vmaxq_f32(MLA(hn, u, hn), F4(0)), top)), iv = vcvtq_s32_f32(vminq_f32(vmaxq_f32(MLA(hn, v, hn), F4(0)), top));
  int32x4_t ix = vmlaq_n_s32(iu, iv, n);
  uint32x4_t o = vdupq_n_u32(tex[vgetq_lane_s32(ix, 0)]);
  o = vsetq_lane_u32(tex[vgetq_lane_s32(ix, 1)], o, 1), o = vsetq_lane_u32(tex[vgetq_lane_s32(ix, 2)], o, 2);
  return vsetq_lane_u32(tex[vgetq_lane_s32(ix, 3)], o, 3);
}
static inline uint32x4_t texel4(const uint32_t *tex, int n, const v3 *m, const hit_t *p) {
  f4 x, y;
  return texel4xy(tex, n, m, p, &x, &y);
}
static inline f4 chan(uint32x4_t t, int sh) { return vcvtq_f32_u32(vandq_u32(vshlq_u32(t, vdupq_n_s32(-sh)), vdupq_n_u32(255))); }
static inline uint32x4_t pack4(f4 r, f4 g, f4 b) {
  f4 m = F4(255);
  uint32x4_t R = vcvtq_u32_f32(vminq_f32(r, m)), G = vcvtq_u32_f32(vminq_f32(g, m)), Bl = vcvtq_u32_f32(vminq_f32(b, m));
  return vsliq_n_u32(vsliq_n_u32(Bl, G, 8), R, 16);
}
static inline uint32x4_t blend4(uint32x4_t bg, f4 r, f4 g, f4 b, f4 a) {
  f4 m = F4(255), ia = vsubq_f32(F4(1), a);
  return pack4(MLA(vmulq_f32(vminq_f32(r, m), a), chan(bg, 16), ia), MLA(vmulq_f32(vminq_f32(g, m), a), chan(bg, 8), ia), MLA(vmulq_f32(vminq_f32(b, m), a), chan(bg, 0), ia));
}
#define LUNA_RELIEF 2.0f  // the Moon's mountains, this much steeper than they are
#define LUNA_FLAT 0.5f    // how much of its light it throws straight back
#define LUNA_LIN 0.5f     // the rest is lifted toward the eye's own curve
#define LUNA_GAIN 1.2f
static const float IOTA[4] = {0, 1, 2, 3};
typedef struct { const uint32_t *tex; int n; v3 m[3]; float gain, ey, ez, umb, ik, dark; } shade_t;  // from ey: a shadow along x
typedef struct { f4 r, g, b; } rgb_t;
static inline __attribute__((always_inline)) rgb_t earth(const shade_t *S, const hit_t *p, int ecl) {
  uint32x4_t t = texel4(S->tex, S->n, S->m, p);
  f4 one = F4(1), d = clamp01(vmulq_n_f32(vaddq_f32(p->x, F4(0.14f)), 3.2f)), f = vsubq_f32(one, p->v);
  d = vmulq_f32(vmulq_f32(d, d), vsubq_f32(F4(3), vaddq_f32(d, d)));  // 1 = day
  f4 l = vmulq_f32(MLA(F4(0.16f), vmaxq_f32(p->x, F4(0)), F4(1.2f)), d);
  if (ecl) {
    f4 y = vsubq_f32(p->y, F4(S->ey)), z = vsubq_f32(p->z, F4(S->ez)), q = MLA(MLA(F4(1e-9f), y, y), z, z);
    f4 s = clamp01(vmulq_n_f32(vsubq_f32(vmulq_f32(q, rsq(q)), F4(S->umb)), S->ik));
    l = vmulq_f32(l, MLA(F4(S->dark), s, F4(1 - S->dark)));
  }
  f4 rim = vmulq_f32(vmulq_f32(vmulq_f32(f, f), f), MLA(F4(0.10f), d, F4(0.85f)));
  f4 lights = vmulq_f32(chan(t, 24), vmulq_n_f32(vsubq_f32(one, d), 1.15f));
  // The night side keeps a little moonlight, bluish.
  return (rgb_t){MLA(MLA(lights, chan(t, 16), vaddq_f32(l, F4(0.040f))), rim, F4(85)),
                 MLA(MLA(vmulq_n_f32(lights, 0.78f), chan(t, 8), vaddq_f32(l, F4(0.055f))), rim, F4(155)),
                 MLA(MLA(MLA(F4(7), lights, F4(0.42f)), chan(t, 0), vaddq_f32(l, F4(0.095f))), rim, F4(255))};
}
static inline __attribute__((always_inline)) rgb_t shade_earth(const shade_t *S, const hit_t *p) { return earth(S, p, 0); }
static inline __attribute__((always_inline)) rgb_t shade_earth_ecl(const shade_t *S, const hit_t *p) { return earth(S, p, 1); }
// The Moon. Lit from +x like the Earth, with a little earthshine; or full, dipping into the Earth's
// shadow (ey, ez: the shadow's axis from its center, in Moon radii).
static inline __attribute__((always_inline)) rgb_t shade_moon(const shade_t *S, const hit_t *p) {
  uint32x4_t t = texel4(S->tex, S->n, S->m, p);
  f4 l = MLA(F4(0.07f), clamp01(vmulq_n_f32(vaddq_f32(p->x, F4(0.03f)), 2.2f)), F4(1.05f));
  return (rgb_t){vmulq_f32(chan(t, 16), l), vmulq_f32(chan(t, 8), l), MLA(F4(3), chan(t, 0), l)};
}
static inline __attribute__((always_inline)) rgb_t shade_moon_ecl(const shade_t *S, const hit_t *p) {
  uint32x4_t t = texel4(S->tex, S->n, S->m, p);
  f4 y = vsubq_f32(p->y, F4(S->ey)), z = vsubq_f32(p->z, F4(S->ez)), q = MLA(MLA(F4(1e-9f), y, y), z, z), d = vmulq_f32(q, rsq(q));
  f4 in = clamp01(vmulq_n_f32(vsubq_f32(F4(S->umb), d), 3.0f)), f = clamp01(vmulq_n_f32(vsubq_f32(d, F4(S->umb)), S->ik));  // in the umbra; how far out of the penumbra
  f4 w = vmulq_f32(MLA(F4(0.42f), f, F4(0.68f)), vsubq_f32(F4(1), in)), c = vmulq_f32(in, MLA(F4(0.34f), clamp01(vmulq_n_f32(d, 1 / S->umb)), F4(0.42f)));
  return (rgb_t){vmulq_f32(chan(t, 16), MLA(w, c, F4(1.0f))), vmulq_f32(chan(t, 8), MLA(w, c, F4(0.36f))), vmulq_f32(chan(t, 0), MLA(w, c, F4(0.20f)))};
}
static inline __attribute__((always_inline)) rgb_t shade_sun(const shade_t *S, const hit_t *p) {
  uint32x4_t s = texel4(S->tex, S->n, S->m, p);
  f4 f = vsubq_f32(F4(1), p->v), e = vmulq_n_f32(vmulq_f32(vmulq_f32(f, f), f), 70), l = F4(S->gain);
  return (rgb_t){MLA(e, chan(s, 16), l), MLA(vmulq_n_f32(e, 0.6f), chan(s, 8), l), MLA(vmulq_n_f32(e, 0.2f), chan(s, 0), l)};
}
// Pixels [a, b) of a row; the edge ones (first and last few) blend by coverage.
#define SPAN(NAME, SHADE)                                                                 \
  static void NAME(uint32_t *o, const ray_t *R, int a, int b, int la, int lb, const shade_t *S) { \
    f4 iota = vld1q_f32(IOTA);                                                            \
    for (int x = a; x < b; x += 4) {                                                      \
      hit_t p = hit4(R, vaddq_f32(F4(x), iota));                                          \
      rgb_t c = SHADE(S, &p);                                                             \
      if (x >= la + 3 && x + 4 <= lb - 3 && x + 4 <= b) { vst1q_u32(o + x, pack4(c.r, c.g, c.b)); continue; } \
      uint32_t tmp[4], *q = o + x;                                                        \
      int k = b - x;                                                                      \
      if (k < 4) memcpy(tmp, q, k * 4), q = tmp;                                          \
      vst1q_u32(q, blend4(vld1q_u32(q), c.r, c.g, c.b, p.cov));                           \
      if (k < 4) memcpy(o + x, tmp, k * 4);                                               \
    }                                                                                     \
  }
SPAN(span_earth, shade_earth)
SPAN(span_earth_ecl, shade_earth_ecl)
SPAN(span_moon, shade_moon)
SPAN(span_moon_ecl, shade_moon_ecl)
SPAN(span_sun, shade_sun)
typedef void (*span_fn)(uint32_t *, const ray_t *, int, int, int, int, const shade_t *);
static int spa[SP_H], spb[SP_H];  // each row's covered pixels, after sphere_rows()
// Big spheres: every second row is computed and the ones between are their average (the rim stays exact).
static void sphere_rows(v3 c, float r, float rp, int x0, int y0, int x1, int y1, span_fn fn, const shade_t *S, int half_rows) {
  for (int pass = 0; pass <= half_rows; pass++)
    for (int y = y0 + pass; y < y1; y += 1 + half_rows) {
      ray_t R = row_ray(c, r, rp, y);
      int a = 0, b = 0;
      if (!row_span(&R, x0, x1, &a, &b)) a = b = 0;
      spa[y] = a, spb[y] = b;
      if (a >= b) continue;
      uint32_t *o = B + y * SP_W;
      if (pass && y + 1 < y1) {
        int ia = a > spa[y - 1] ? a : spa[y - 1], ib = b < spb[y - 1] ? b : spb[y - 1];
        ia = (ia > spa[y + 1] ? ia : spa[y + 1]) + 4, ib = (ib < spb[y + 1] ? ib : spb[y + 1]) - 4;
        if (ib - ia >= 32) {
          ib = ia + ((ib - ia) & ~7);
          const uint8_t *u = (uint8_t *)(o - SP_W + ia), *d = (uint8_t *)(o + SP_W + ia);
          uint8_t *q = (uint8_t *)(o + ia);
          for (int i = 0; i < (ib - ia) * 4; i += 16) vst1q_u8(q + i, vhaddq_u8(vld1q_u8(u + i), vld1q_u8(d + i)));
          fn(o, &R, a, ia, a, b, S), fn(o, &R, ib, b, a, b, S);
          continue;
        }
      }
      fn(o, &R, a, b, a, b, S);
    }
}
static void ecl_at(const sp_ecl_t *e, float h, float *x, float *y) {
  *x = e->x[0] + h * (e->x[1] + h * (e->x[2] + h * e->x[3])), *y = e->y[0] + h * (e->y[1] + h * (e->y[2] + h * e->y[3]));
}
static void draw_earth(const uint32_t *tex, const sp_scene_t *sc) {
  static uint32_t plain[4] = {0x20365c, 0x20365c, 0x20365c, 0x20365c};
  int x0, y0, x1, y1;
  float sx, sy, rp;
  v3 c = V(0, 0, 0);
  if (!sphere_box(c, 1, 1.09f, &x0, &y0, &x1, &y1, &sx, &sy, &rp)) return;
  shade_t S = {tex ? tex : plain, tex ? SP_OCT : 2, {EX, EY, EZ}, 1};
  float ir2 = 1 / (rp * rp), irp = 1 / rp, lx = CR.x * irp, ly = CU.x * irp;
  // The air first: a thin glow outside the limb, bright where the Sun is up.
  for (int y = y0; y < y1; y++) {
    ray_t R = row_ray(c, 1, rp, y);
    int a = 0, b = 0, in = row_span(&R, x0, x1, &a, &b);
    uint32_t *o = B + y * SP_W;
    float dy = y + 0.5f - sy, dy2 = dy * dy;
    if (fabsf(dy) > rp - 5) in = 0;  // the top and bottom rows are all rim: glow under the whole row
    for (int side = 0; side < 2; side++) {
      int f = side ? (in ? b - 2 : x1) : x0, e = side ? x1 : in ? a + 2 : x1;
      for (int x = f < x0 ? x0 : f; x < e && x < x1; x++) {
        float dx = x + 0.5f - sx, h = ((dx * dx + dy2) * ir2 - 1) * 5.5f;
        if (h > 1 || h < -0.4f) continue;
        h = h < 0 ? 0 : h;
        float s = clampf((dx * lx - dy * ly - 0.15f * CF.x + 0.45f) * 1.05f, 0, 1), g = (1 - h) * (1 - h) * (0.10f + 0.75f * s * s * (3 - 2 * s));
        o[x] = addsat(o[x], (uint32_t)(70 * g) << 16 | (uint32_t)(150 * g) << 8 | (uint32_t)(255 * g));
      }
    }
  }
  int ecl = sc && sc->ecl && sc->ecl->sun;
  if (ecl) {
    float u = sc->ecl->umb - 0.0044f;  // the cone where it meets the ground, not the Earth's center
    ecl_at(sc->ecl, sc->ecl_h, &S.ey, &S.ez);
    S.umb = fabsf(u), S.ik = 1 / (sc->ecl->pen - S.umb), S.dark = u < 0 ? 0.02f : 0.22f;
  }
  sphere_rows(c, 1, rp, x0, y0, x1, y1, ecl ? span_earth_ecl : span_earth, &S, rp > 110);
}
static void draw_sun(const sp_sun_t *sun, double t) {
  static uint32_t plain[4] = {0xb06a18, 0xb06a18, 0xb06a18, 0xb06a18};
  int x0, y0, x1, y1;
  float sx, sy, rp;
  v3 c = V(SP_SUN_X, 0, 0);
  if (!sphere_box(c, SP_SUN_R, 1.5f, &x0, &y0, &x1, &y1, &sx, &sy, &rp)) return;
  // The picture shows the side we see from the Earth. Turn it most of the way to the camera, so
  // the invented far side stays out of sight, and let it sway to read as a ball.
  float yaw = atan2f(CP.y, CP.x - SP_SUN_X) - (float)M_PI;
  while (yaw < -(float)M_PI) yaw += 2 * (float)M_PI;
  while (yaw > (float)M_PI) yaw -= 2 * (float)M_PI;
  yaw = yaw * 0.88f + 0.20f * sinf(t * 0.13f);
  v3 m[3] = {V(cosf(yaw), sinf(yaw), 0), V(-sinf(yaw), cosf(yaw), 0), V(0, 0, 1)};
  float flare = clampf((log10f(mp_x > 1e-9f ? mp_x : 1e-9f) + 7) / 3, 0, 1);  // B class 0 ... X class 1
  float pulse = 1 + (0.03f + 0.10f * flare) * sinf(t * 1.7f), ir2 = 1 / (rp * rp), base = (62 + 80 * flare) * pulse;
  uint32_t halo[128];
  uint8_t edge[128];  // both by q = (distance / radius) squared, 1 to 2.25
  for (int i = 0; i < 128; i++) {
    float q = i * 1.25f / 128, g = clampf((1.25f - q) * 0.8f, 0, 1);
    g = g * g * g * base;
    halo[i] = (uint32_t)g << 16 | (uint32_t)(g * 0.52f) << 8 | (uint32_t)(g * 0.14f);
    edge[i] = (uint8_t)(clampf(1 - q * 1.6f, 0, 1) * 235);
  }
  int n = sun ? sun->n : 0;
  shade_t S = {sun ? sun->oct : plain, sun ? SP_SUN_OCT : 2, {m[0], m[1], m[2]}, 1.12f * pulse};
  float ik = n * SUN_DISC / rp;
  int istep = (int)(ik * 65536);
  for (int y = y0; y < y1; y++) {
    ray_t R = row_ray(c, SP_SUN_R, rp, y);
    int a = 0, b = 0, in = row_span(&R, x0, x1, &a, &b);
    float dy = y + 0.5f - sy, dy2 = dy * dy;
    if (fabsf(dy) > rp - 5) in = 0;  // the top and bottom rows are all rim: glow under the whole row
    int iy = (int)(dy * ik + n * 0.5f), rowok = n && iy >= 0 && iy < n;
    const uint32_t *img = rowok ? sun->img + iy * n : NULL;
    uint32_t *o = B + y * SP_W;
    for (int side = 0; side < 2; side++) {
      int f = side ? (in ? b - 2 : x1) : x0, e = side ? x1 : in ? a + 2 : x1;
      f = f < x0 ? x0 : f, e = e > x1 ? x1 : e;
      int ix = (int)(((f + 0.5f - sx) * ik + n * 0.5f) * 65536);
      for (int x = f; x < e; x++, ix += istep) {
        float dx = x + 0.5f - sx;
        int q = (int)(((dx * dx + dy2) * ir2 - 1) * (128 / 1.25f));
        if (q > 127) continue;
        q = q < 0 ? 0 : q;
        uint32_t g = halo[q];
        if (img && edge[q] && (unsigned)(ix >> 16) < (unsigned)n) g = addsat(g, scale8(img[ix >> 16], edge[q]));  // the corona in the picture itself
        o[x] = addsat(o[x], g);
      }
    }
  }
  sphere_rows(c, SP_SUN_R, rp, x0, y0, x1, y1, span_sun, &S, 1);
}

// ---- stars, wind, field, aurora
#define NSTAR 420
static void draw_stars(double t) {
  static v3 s[NSTAR];
  static float m[NSTAR];
  static int made;
  if (!made) {
    uint32_t seed = 42;
    for (int i = 0; i < NSTAR; i++) {
      float z = rnd(&seed) * 2 - 1, a = rnd(&seed) * 6.2832f, r = sqrtf(1 - z * z);
      s[i] = V(r * cosf(a), r * sinf(a), z), m[i] = powf(rnd(&seed), 5) * 0.85f + 0.12f;
    }
    made = 1;
  }
  float ft = fmod(t * 2, 2 * M_PI);
  for (int i = 0; i < NSTAR; i++) {
    float z = dot(s[i], CF);
    if (z < 0.2f) continue;
    float k = FOCAL / z, x = SP_W * 0.5f + dot(s[i], CR) * k, y = SP_H * 0.5f - dot(s[i], CU) * k;
    if (x < 1 || y < 1 || x > SP_W - 2 || y > SP_H - 2) continue;
    float a = m[i] * (0.85f + 0.15f * fsin(ft + i));
    dot2(x, y, i % 7 == 0 ? 0xffd9b0 : i % 5 == 0 ? 0xb0ccff : 0xe8eeff, a);
    if (m[i] > 0.6f) dot2(x + 1, y, 0x8090b0, a * 0.5f), dot2(x - 1, y, 0x8090b0, a * 0.5f), dot2(x, y + 1, 0x8090b0, a * 0.5f), dot2(x, y - 1, 0x8090b0, a * 0.5f);
  }
}
#define NWIND 900
static v3 wind_at(float u, float b, float ca, float sa) {  // u 0..1: from the Sun to past the Earth
  float x0 = SP_SUN_X - SP_SUN_R * 0.8f, x = x0 + (TAB_X0 + 1.5f - x0) * u, k = (x - TAB_X0) * (TAB - 1) / (TAB_X1 - TAB_X0), h = 0;
  if (k >= 0 && k < TAB - 1) {
    int i = (int)k;
    h = half[i] + (half[i + 1] - half[i]) * (k - i);
  }
  // The flow parts a little before the magnetopause's nose (the bow shock) and closes around it.
  float nose = squeeze(mp_r0), e = smooth(nose + 1.3f, nose - 0.4f, x);
  float w = b * (0.55f + 0.45f * smooth(0, 0.45f, u));
  if (h < e * 1.1f) h = e * 1.1f;
  w = sqrtf(w * w + h * h * 1.12f);
  return V(x, w * ca, w * sa);
}
static float WX = 1;  // the wind's and the field lines' brightness
static void draw_wind(double t, int near) {  // near 0: what's behind the Earth, 1: in front
  static struct { float ph, b, ca, sa, v; } w[NWIND];
  static int made;
  if (!made) {
    uint32_t s = 99;
    for (int i = 0; i < NWIND; i++) {
      float a = rnd(&s) * 6.2832f;
      w[i].ph = rnd(&s), w[i].b = 3.3f * sqrtf(rnd(&s)), w[i].ca = cosf(a), w[i].sa = sinf(a), w[i].v = 0.8f + 0.4f * rnd(&s);
    }
    made = 1;
  }
  int n = (int)clampf(320 + 60 * mp_n, 340, NWIND);  // more particles in a denser wind
  static double run, last;
  if (!near) {
    double dt = t - last;
    if (dt > 0 && dt < 1) run += dt * mp_v / 400 * 0.105;  // faster in a faster wind
    last = t;
  }
  float len = 0.006f + 0.010f * mp_v / 400;
  for (int i = 0; i < n; i++) {
    float u = (float)fmod(w[i].ph + run * w[i].v, 1), x0, y0, x1, y1;
    v3 p = wind_at(u, w[i].b, w[i].ca, w[i].sa);
    if ((dot(add(p, mul(CP, -1)), CF) < -dot(CP, CF)) != near) continue;
    v3 q = wind_at(u > len ? u - len : 0, w[i].b, w[i].ca, w[i].sa);
    if (!proj(p, &x0, &y0) || !proj(q, &x1, &y1)) continue;
    if (!near && behind_sphere(p, V(0, 0, 0), 1)) continue;
    if (behind_sphere(p, V(SP_SUN_X, 0, 0), SP_SUN_R)) continue;
    float a = smooth(0, 0.06f, u) * smooth(1, 0.8f, u) * 0.75f * WX, k = clampf(u * 1.7f, 0, 1);
    uint32_t c = (uint32_t)(255 - 90 * k) << 16 | (uint32_t)(176 + 30 * k) << 8 | (uint32_t)(84 + 171 * k);
    line(x0, y0, x1, y1, c, a, 0);
    dot2(x0, y0, c, a);
  }
}
static void draw_field(double t, int near) {
  float s = clampf(-mp_bz / 10, 0, 1), nn = clampf(mp_bz / 10, 0, 1);  // southward Bz: energy gets in, the lines run hot
  uint32_t c = (uint32_t)(64 + 191 * s) << 16 | (uint32_t)(150 - 60 * s + 40 * nn) << 8 | (uint32_t)(255 - 195 * s);
  float zE = -dot(CP, CF), ft = fmod(t * 2.2, 2 * M_PI);
  for (int i = 0; i < NLINE; i++) {
    float px = 0, py = 0, pa = 0;
    int ok = 0;
    for (int k = 0; k < NPT; k++) {
      v3 p = fl[i][k];
      float x, y, a = 0;
      int in = proj(p, &x, &y);
      if (in) {
        float z = dot(add(p, mul(CP, -1)), CF);
        int f = z < zE;
        float w = 0.5f + 0.5f * fsin((float)k * 0.29f - ft + i * 1.7f);
        a = (f == near) && (f || !behind_sphere(p, V(0, 0, 0), 1)) ? (0.17f + 0.50f * w * w * w) * (fl_l[i] == 2 ? 0.75f : 1) * clampf(1.5f - (z - zE) * 0.12f, 0.35f, 1.5f) * smooth(0.8f, 2.4f, z) * WX : 0;  // not right past the lens
      }
      if (ok && in && (a > 0 || pa > 0)) line(px, py, x, y, c, pa, a);
      px = x, py = y, pa = a, ok = in;
    }
  }
}
static void draw_aurora(const sp_ray_t *r, int n, double t) {
  static const uint32_t ramp[6] = {0x30ff78, 0x38ff88, 0x30e890, 0x40b0a0, 0x7060b0, 0x903880};
  float dist = sqrtf(dot(CP, CP)), px = FOCAL / dist;  // pixels per world unit at the Earth
  int wide = px > 200;
  float t1 = fmod(t * 0.9, 2 * M_PI), t2 = fmod(t * 0.5, 2 * M_PI), gain = wide ? 165 : 120;
  v3 cE = V(dot(CP, EX), dot(CP, EY), dot(CP, EZ));  // the camera, Earth-fixed: most rays are culled before any work
  for (int i = 0; i < n; i++) {
    float f = r[i].x * cE.x + r[i].y * cE.y + r[i].z * cE.z, h = r[i].h;
    if (f < 0.88f) continue;  // well behind the limb
    v3 b = e2w(r[i].x, r[i].y, r[i].z);
    float x0, y0, x1, y1;
    float flick = 0.62f + 0.38f * fsin(r[i].ph + t1 + 1.3f * fsin(r[i].ph * 0.37f - t2));
    float day = smooth(0.45f, -0.05f, b.x);  // sunlight drowns it
    float a = r[i].a * flick * (0.25f + 0.75f * day);
    h *= 0.75f + 0.5f * flick;
    if (a < 0.02f || !proj(mul(b, 1.008f), &x0, &y0) || !proj(mul(b, 1 + h), &x1, &y1)) continue;
    int m = (int)(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1), hid = f < 1.0f;
    if (m > 90) m = 90;
    float im = 1.0f / m, dx = (x1 - x0) * im, dy = (y1 - y0) * im;
    for (int k = 0; k < m; k++, x0 += dx, y0 += dy) {
      float q = k * im;
      if (hid && behind_sphere(mul(b, 1.008f + (h - 0.008f) * q), V(0, 0, 0), 1)) continue;
      uint32_t c = scale8(ramp[(int)(q * 6)], (unsigned)(a * (1 - q) * (1 - 0.5f * q) * gain));
      int ix = (int)x0, iy = (int)y0;
      glow(ix, iy, c);
      if (wide) glow(ix + 1, iy, c);
    }
  }
}

// ---- eclipses
#define NPATH 200
static float ecl_p[NPATH][3];
static int ecl_n;
double sp_ecl_half(const sp_ecl_t *e) {
  float r = e->sun ? 0.99f + e->pen : e->pen + 0.2725f, x, y;
  for (double h = 3.2; h > 0; h -= 0.02) {
    ecl_at(e, h, &x, &y);
    if (x * x + y * y < r * r) return h;
  }
  return 1;
}
void sp_ecl_path(const sp_ecl_t *e) {
  v3 kx = EX, ky = EY, kz = EZ;
  ecl_n = 0;
  for (int i = 0; e->sun && i < NPATH; i++) {
    float h = (i - NPATH / 2) * 6.0f / NPATH, y, z;
    ecl_at(e, h, &y, &z);
    float q = 1 - y * y - z * z;
    if (q <= 0) continue;
    sp_attitude(e->t + h * 3600);
    v3 p = V(sqrtf(q), y, z);
    ecl_p[ecl_n][0] = dot(p, EX), ecl_p[ecl_n][1] = dot(p, EY), ecl_p[ecl_n++][2] = dot(p, EZ);
  }
  EX = kx, EY = ky, EZ = kz;
}
static void ring(v3 c, v3 u, v3 v, float r, uint32_t col, float a, float w) {  // w 0: glowing, else covering, that wide
  float px = 0, py = 0, x, y;
  int ok = 0, n = 72;
  for (int i = 0; i <= n; i++) {
    float t = i * 6.2831853f / n;
    int in = proj(add(c, add(mul(u, r * fsin(t + 1.5707963f)), mul(v, r * fsin(t)))), &x, &y);
    if (ok && in) w > 0 ? solid(px, py, x, y, col, a, w) : line(px, py, x, y, col, a, a);
    px = x, py = y, ok = in;
  }
}
static void draw_moon(const sp_scene_t *sc) {
  static uint32_t plain[4] = {0x807d78, 0x807d78, 0x807d78, 0x807d78};
  const sp_ecl_t *e = sc->ecl;
  int x0, y0, x1, y1, sun = e->sun;
  float sx, sy, rp, y, z, r = SP_MOON_R;
  ecl_at(e, sc->ecl_h, &y, &z);
  v3 c = V(sun ? SP_MOON_X : SP_LUNAR_X, y, z);
  if (!sun) {  // the Earth's shadow where the Moon crosses it
    v3 o = V(SP_LUNAR_X, 0, 0);
    ring(o, V(0, 1, 0), V(0, 0, 1), e->pen, 0x7d8db0, 0.35f, 0);
    ring(o, V(0, 1, 0), V(0, 0, 1), e->umb, 0xd8603a, 0.75f, 0);
  }
  if (!sphere_box(c, r, 1.02f, &x0, &y0, &x1, &y1, &sx, &sy, &rp)) return;
  float s = sun ? -1 : 1;  // its near side faces the Earth
  shade_t S = {sc->moon ? sc->moon + SP_MOON * SP_MOON : plain, sc->moon ? SP_MOON / 2 : 2, {V(s, 0, 0), V(0, s, 0), V(0, 0, 1)}, 1, -y / r, -z / r, e->umb / r, r / (e->pen - e->umb), 0};
  sphere_rows(c, r, rp, x0, y0, x1, y1, sun ? span_moon : span_moon_ecl, &S, 0);
}
static void draw_cone(const sp_scene_t *sc) {  // from the Moon's edge to its shadow's edge on the Earth
  const sp_ecl_t *e = sc->ecl;
  float y, z, a, b, c, d;
  ecl_at(e, sc->ecl_h, &y, &z);
  float u = fabsf(e->umb - 0.0044f);
  for (int k = 0; k < 48; k++) {
    float t = k * 6.2831853f / 48, cy = fsin(t + 1.5707963f), cz = fsin(t);
    for (int in = 0; in < 2; in++) {
      float R = in ? u : e->pen, py = y + cy * R, pz = z + cz * R, q = 1 - py * py - pz * pz;
      if (in && k % 6) continue;
      v3 p = V(q > 0 ? sqrtf(q) * 1.002f : 0, py, pz), m = V(SP_MOON_X, y + cy * 0.2725f, z + cz * 0.2725f);
      if (!proj(m, &a, &b) || !proj(p, &c, &d)) continue;
      if (q <= 0 && in) continue;
      line(a, b, c, d, in ? 0xffb24a : 0x6f86b8, in ? 0.40f : 0.13f, in ? 0.40f : 0.05f);
    }
  }
}
static int front(v3 p) { return dot(p, CP) > dot(p, p); }  // on the near side of the ground
static void draw_path(void) {
  float px = 0, py = 0, x, y;
  int ok = 0;
  for (int i = 0; i < ecl_n; i++) {
    v3 p = mul(e2w(ecl_p[i][0], ecl_p[i][1], ecl_p[i][2]), 1.003f);
    int in = front(p) && proj(p, &x, &y);
    if (ok && in) solid(px, py, x, y, 0xffb24a, 0.85f, 2.2f);
    px = x, py = y, ok = in;
  }
}

// ---- the Moon by itself, lit as it is at the time, with its mountains and craters
typedef struct { const uint32_t *tex; int n; v3 m[3], sun, sm; float shine; } luna_t;  // sm: the Sun by the Moon's own axes
static inline __attribute__((always_inline)) rgb_t shade_luna(const luna_t *L, const hit_t *p) {
  f4 x, y, one = F4(1);
  uint32x4_t t = texel4xy(L->tex, L->n, L->m, p, &x, &y);
  f4 up = MLA(MLA(vmulq_n_f32(p->x, L->sun.x), p->y, F4(L->sun.y)), p->z, F4(L->sun.z));  // how high the Sun stands there (sine)
  f4 e = vmulq_f32(vsubq_f32(vmulq_n_f32(x, L->sm.y), vmulq_n_f32(y, L->sm.x)), rsq(MLA(MLA(F4(1e-5f), x, x), y, y)));  // and how far to the east
  f4 h = vmlsq_f32(up, vmulq_n_f32(vsubq_f32(chan(t, 24), F4(128)), LUNA_RELIEF * 0.5f / 127), e);
  h = vmulq_f32(clamp01(h), clamp01(vmulq_n_f32(vaddq_f32(up, F4(0.07f)), 8)));  // peaks catch the light a little past the day's edge
  // Moon dust throws light back where it came from: a full Moon hardly darkens to its edge.
  f4 l = MLA(vmulq_n_f32(h, 1 - LUNA_FLAT), vmulq_n_f32(h, 2 * LUNA_FLAT), rcp(vaddq_f32(vaddq_f32(h, p->v), F4(0.03f))));
  l = vmulq_n_f32(MLA(vmulq_n_f32(l, LUNA_LIN), vmulq_f32(l, rsq(vaddq_f32(l, F4(1e-4f)))), F4(1 - LUNA_LIN)), LUNA_GAIN);
  f4 s = vmulq_n_f32(vsubq_f32(one, clamp01(vmulq_n_f32(l, 3))), L->shine);
  return (rgb_t){vmulq_f32(chan(t, 16), MLA(l, s, F4(0.60f))), vmulq_f32(chan(t, 8), MLA(l, s, F4(0.80f))), vmulq_f32(chan(t, 0), MLA(l, s, F4(1.15f)))};
}
static void draw_luna(const sp_scene_t *sc) {
  static uint32_t plain[4] = {0x80807d78, 0x80807d78, 0x80807d78, 0x80807d78};
  const sp_luna_t *l = sc->luna;
  luna_t L = {sc->moon ? sc->moon : plain, sc->moon ? SP_MOON : 2};
  v3 c = V(l->pos[0], l->pos[1], l->pos[2]);
  int x0, y0, x1, y1;
  float sx, sy, rp;
  if (!sphere_box(c, SP_MOON_R, 1.02f, &x0, &y0, &x1, &y1, &sx, &sy, &rp)) return;
  for (int k = 0; k < 3; k++) L.m[k] = V(l->axis[k][0], l->axis[k][1], l->axis[k][2]);
  L.sun = V(l->sun[0], l->sun[1], l->sun[2]), L.sm = V(dot(L.sun, L.m[0]), dot(L.sun, L.m[1]), dot(L.sun, L.m[2])), L.shine = 0.05f + 0.17f * l->shine;
  f4 iota = vld1q_f32(IOTA), q1 = F4(-0.25f), q2 = F4(0.25f), half = F4(0.5f);
  for (int y = y0; y < y1; y++) {  // two samples a pixel, on a diagonal: small craters would twinkle
    ray_t R = row_ray(c, SP_MOON_R, rp, y), R1 = R, R2 = R;
    v3 d = mul(CU, 0.25f / FOCAL);
    int a, b;
    if (!row_span(&R, x0, x1, &a, &b)) continue;
    R1.b = add(R.b, d), R2.b = add(R.b, mul(d, -1));
    uint32_t *o = B + y * SP_W;
    for (int x = a; x < b; x += 4) {
      f4 xx = vaddq_f32(F4(x), iota);
      hit_t h1 = l->quick ? hit4(&R, xx) : hit4(&R1, vaddq_f32(xx, q1)), h2 = l->quick ? h1 : hit4(&R2, vaddq_f32(xx, q2));
      rgb_t c1 = shade_luna(&L, &h1), c2 = l->quick ? c1 : shade_luna(&L, &h2);
      f4 r = vmulq_f32(vaddq_f32(c1.r, c2.r), half), g = vmulq_f32(vaddq_f32(c1.g, c2.g), half), bl = vmulq_f32(vaddq_f32(c1.b, c2.b), half);
      if (x >= a + 3 && x + 4 <= b - 3) { vst1q_u32(o + x, pack4(r, g, bl)); continue; }
      uint32_t tmp[4], *q = o + x;
      int k = b - x;
      if (k < 4) memcpy(tmp, q, k * 4), q = tmp;
      vst1q_u32(q, blend4(vld1q_u32(q), r, g, bl, vmulq_f32(vaddq_f32(h1.cov, h2.cov), half)));
      if (k < 4) memcpy(o + x, tmp, k * 4);
    }
  }
}
int sp_moon_spot(const sp_luna_t *l, float lat, float lon, float *sx, float *sy, float *lit) {
  float d[3], n[3];
  sp_dir(lat, lon, d);
  for (int i = 0; i < 3; i++) n[i] = l->axis[0][i] * d[0] + l->axis[1][i] * d[1] + l->axis[2][i] * d[2];
  v3 N = V(n[0], n[1], n[2]), p = add(V(l->pos[0], l->pos[1], l->pos[2]), mul(N, SP_MOON_R));
  *lit = n[0] * l->sun[0] + n[1] * l->sun[1] + n[2] * l->sun[2];
  return dot(N, norm(add(CP, mul(p, -1)))) > 0.18f && proj(p, sx, sy);
}

void sp_leader(float x0, float y0, float x1, float y1, uint32_t c) {
  float dx = x1 - x0, dy = y1 - y0, n = sqrtf(dx * dx + dy * dy) + 1e-3f, e = clampf(n - 6, 0, n) / n, px = x1 + 5.5f, py = y1;
  solid(x0, y0 + 1.2f, x0 + dx * e, y0 + dy * e + 1.2f, 0x050a18, 0.45f, 2.2f), solid(x0, y0, x0 + dx * e, y0 + dy * e, c, 0.95f, 1.5f);  // a dark edge: to read over a full Moon
  for (int i = 1; i <= 20; i++) {
    float a = i * 6.2831853f / 20, x = x1 + 5.5f * fsin(a + 1.5707963f), y = y1 + 5.5f * fsin(a);
    solid(px, py + 1, x, y + 1, 0x050a18, 0.45f, 2.4f), solid(px, py, x, y, c, 1, 1.8f), px = x, py = y;
  }
}

// ---- meteors: a stream from the radiant, as wide as the Earth, burning where it meets the air
static void draw_meteors(const sp_scene_t *sc, double t, int near) {
  int n = (int)clampf(130 + sc->zhr * 1.4f, 130, 320);
  uint32_t s = 5;
  v3 D = e2w(sc->rad[0], sc->rad[1], sc->rad[2]), u = norm(cross(D, fabsf(D.z) < 0.9f ? V(0, 0, 1) : V(1, 0, 0))), v = cross(D, u);
  for (int i = 0; i < n; i++) {
    float a = rnd(&s) * 6.2831853f, b = i % 5 < 3 ? 0.97f * sqrtf(rnd(&s)) : 0.97f + 0.8f * rnd(&s), ph = rnd(&s), sp = 0.8f + 0.4f * rnd(&s), big = rnd(&s);
    float end = b < 0.98f ? sqrtf(1 - b * b) : -3.2f, from = 4.6f, f = (float)fmod(ph + t * 0.17 * sp, 1) * (from + 3.2f), h = from - f;
    v3 off = add(mul(u, b * fsin(a + 1.5707963f)), mul(v, b * fsin(a)));
    float x0, y0, x1, y1;
    if (h < end - 0.25f) continue;  // burnt up
    float burn = b < 0.98f ? clampf(1 - (h - end) / 0.65f, 0, 1) : 0, len = 0.10f + 0.42f * burn;
    if (h < end) h = end;
    v3 p = add(off, mul(D, h)), q = add(off, mul(D, h + len));
    if ((dot(add(p, mul(CP, -1)), CF) < -dot(CP, CF)) != near) continue;
    if (!near && behind_sphere(p, V(0, 0, 0), 1)) continue;
    if (near && burn > 0 && !front(mul(p, 1.0f))) continue;
    if (!proj(p, &x0, &y0) || !proj(q, &x1, &y1)) continue;
    float k = smooth(from, from - 1.2f, h) * smooth(-3.2f, -1.6f, h);
    if (burn > 0) {
      float g = burn * (0.8f + 0.7f * big);
      line(x0, y0, x1, y1, 0xc8ffe0, g, 0), line(x0 + 1, y0, x1 + 1, y1, 0x9fe8ff, g * 0.7f, 0);
      dot2(x0, y0, 0xffffff, g), dot2(x0 + 1, y0, 0xffffff, g * 0.7f), dot2(x0, y0 + 1, 0xffffff, g * 0.7f);
    } else {
      line(x0, y0, x1, y1, 0xb9a88c, 0.42f * k, 0), dot2(x0, y0, 0xe8dcc4, (0.45f + 0.4f * big) * k);
    }
  }
}

// ---- the space station, much too big (it is 109 m wide): its orbit, and the thing itself
static void draw_orbit(const sp_scene_t *sc, int near) {
  float px = 0, py = 0, pa = 0, x, y;
  int ok = 0, n = sc->norbit;
  for (int i = 0; i < n; i++) {
    v3 p = e2w(sc->orbit[i][0], sc->orbit[i][1], sc->orbit[i][2]);
    int f = dot(add(p, mul(CP, -1)), CF) < -dot(CP, CF), in = proj(p, &x, &y);
    float k = (float)i / (n - 1), a = f == near && (near || !behind_sphere(p, V(0, 0, 0), 1)) ? (k < 0.5f ? 0.10f + 0.6f * k : 0.75f) : 0;  // behind it faint, ahead bright
    if (near && !front(p) && behind_sphere(p, V(0, 0, 0), 1)) a = 0;
    if (ok && in && (a > 0 && pa > 0)) solid(px, py, x, y, k < 0.5f ? 0x6fa8d8 : 0x6fe3ff, a, 1.7f);
    px = x, py = y, pa = a, ok = in;
  }
}
static void slab(v3 o, v3 u, v3 v, float u0, float u1, float v0, float v1, uint32_t c) {
  float q[8];
  const float s[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
  for (int i = 0; i < 4; i++)
    if (!proj(add(o, add(mul(u, s[i][0]), mul(v, s[i][1]))), q + i * 2, q + i * 2 + 1)) return;
  quad(q, c, 1);
}
static void bar(v3 o, v3 d, float a, float b, uint32_t c, float w) {
  float x0, y0, x1, y1;
  if (proj(add(o, mul(d, a)), &x0, &y0) && proj(add(o, mul(d, b)), &x1, &y1)) solid(x0, y0, x1, y1, c, 1, w * FOCAL / dot(add(o, mul(CP, -1)), CF));
}
static uint32_t lamp(uint32_t c, int lit) { return lit ? c : scale8(c, 95); }
static void draw_station(const sp_scene_t *sc) {
  v3 p = e2w(sc->iss[0], sc->iss[1], sc->iss[2]), up = norm(p), f = e2w(sc->fwd[0], sc->fwd[1], sc->fwd[2]), x;
  if (behind_sphere(p, V(0, 0, 0), 1)) return;
  f = norm(add(f, mul(up, -dot(f, up)))), x = cross(f, up);
  int L = sc->lit;
  float gx, gy, sx, sy;
  if (proj(mul(up, 1.002f), &gx, &gy) && proj(p, &sx, &sy)) {  // the point right below it
    v3 a = norm(cross(up, V(0, 0, 1))), b = cross(up, a);
    solid(gx, gy, sx, sy, 0x6fe3ff, 0.45f, 1.2f);
    ring(mul(up, 1.002f), a, b, 0.022f, 0x6fe3ff, 0.9f, 1.6f);
  }
  p = mul(p, 1.02f);
  v3 tilt = norm(add(up, mul(f, 0.55f)));  // the wings lean to the Sun: also keeps them from going edge-on
  v3 w = norm(cross(x, tilt));
  for (int side = -1; side <= 1; side += 2)
    for (int k = 0; k < 2; k++) {  // four pairs of wings
      v3 o = add(p, mul(x, side * (0.098f + k * 0.047f)));
      for (int d = -1; d <= 1; d += 2)
        for (int h = 0; h < 2; h++) {
          float a = h ? 0.0015f : -0.0165f;
          slab(o, x, w, a, a + 0.015f, d > 0 ? 0.008f : -0.088f, d > 0 ? 0.088f : -0.008f, lamp(h ? 0xd08a2c : 0xb87420, L));
        }
      for (int c = 1; c < 5; c++)
        for (int d = -1; d <= 1; d += 2) bar(add(o, mul(w, d * (0.008f + c * 0.016f))), x, -0.0165f, 0.0165f, lamp(0x6b4214, L), 0.0012f);
    }
  bar(p, x, -0.165f, 0.165f, lamp(0xd6dce6, L), 0.0085f);  // the truss
  for (int d = -1; d <= 1; d += 2) slab(add(p, mul(x, d * 0.040f)), x, w, -0.010f, 0.010f, 0.006f, 0.052f, lamp(0xf4f6fa, L));  // radiators
  bar(p, f, -0.060f, 0.055f, lamp(0xf2f4f8, L), 0.019f);  // the modules
  bar(add(p, mul(f, 0.034f)), x, -0.030f, 0.030f, lamp(0xe2e6ee, L), 0.015f);
  bar(add(p, mul(f, -0.030f)), up, -0.026f, 0.006f, lamp(0xcfd5e0, L), 0.013f);
}

// ---- launch sites
static void draw_pads(const sp_scene_t *sc, double t) {
  float x, y, x1, y1;
  for (int i = 0; i < sc->npad; i++) {
    v3 b = e2w(sc->pads[i][0], sc->pads[i][1], sc->pads[i][2]), p = mul(b, 1.003f);
    if (!front(p)) continue;
    v3 u = norm(cross(b, V(0, 0, 1))), v = cross(b, u);
    if (i != sc->pad) { ring(p, u, v, 0.014f, 0xffffff, 0.85f, 2.0f); continue; }
    for (int k = 0; k < 3; k++) {  // rings going out from the pad
      float q = (float)fmod(t * 0.45 + k / 3.0, 1);
      ring(p, u, v, 0.02f + 0.13f * q, 0xffb24a, 0.9f * (1 - q), 2.2f);
    }
    if (proj(p, &x, &y) && proj(mul(b, 1.9f), &x1, &y1)) line(x, y, x1, y1, 0xffc070, 0.55f, 0), line(x + 1, y, x1 + 1, y1, 0xffc070, 0.35f, 0);
    if (sc->up < 0) continue;  // it has left
    v3 r = norm(cross(CF, b)), o = mul(b, 1.004f + sc->up);  // the rocket turns its flat side to us
    float H = 0.21f, w = 0.013f, f = 0.75f + 0.25f * fsin(fmod(t * 23, 2 * M_PI));
    if (sc->up > 0) {
      for (int k = 0; k < 5; k++) {
        float a = -0.012f - k * 0.022f, s = (0.011f - k * 0.0018f) * f;
        slab(o, r, b, -s, s, a - 0.022f, a, k < 2 ? 0xfff2c0 : k < 4 ? 0xffb040 : 0xc85a20);
      }
      if (proj(o, &x1, &y1)) line(x, y, x1, y1, 0xc8d0e0, 0.10f, 0.7f), line(x + 1, y, x1 + 1, y1, 0xc8d0e0, 0.10f, 0.7f);
    }
    slab(o, r, b, -w, w, 0, H * 0.78f, 0xf2f5fa), slab(o, r, b, w * 0.25f, w, 0, H * 0.78f, 0xb4bccb);  // the shaded side
    slab(o, r, b, -w, w, H * 0.50f, H * 0.54f, 0x2b3448);
    for (int k = 0; k < 6; k++) {
      float a = w * sqrtf(1 - k / 6.0f), c = w * sqrtf(1 - (k + 1) / 6.0f + 0.02f);
      slab(o, r, b, -(a + c) / 2, (a + c) / 2, H * (0.78f + k * 0.035f), H * (0.78f + (k + 1) * 0.035f), 0xe6eaf2);
    }
    slab(o, r, b, -w * 1.9f, -w, 0, H * 0.11f, 0xd05a3a), slab(o, r, b, w, w * 1.9f, 0, H * 0.11f, 0xb04628);
  }
}
static void draw_home(const sp_scene_t *sc) {
  v3 b = e2w(sc->home[0], sc->home[1], sc->home[2]), p = mul(b, 1.003f), u = norm(cross(b, V(0, 0, 1)));
  if (front(p)) ring(p, u, cross(b, u), 0.012f, 0x6bff9a, 1, 2.4f);
}

#ifdef SP_PROF
#include <time.h>
double sp_prof[9];
static void P(int k) {
  static double last;
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  double n = ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
  if (k) sp_prof[k] += n - last;
  last = n;
}
#else
#define P(k)
#endif
void sp_render(uint32_t *buf, const sp_cam_t *cam, double t, const uint32_t *earth, const sp_sun_t *sun, const sp_ray_t *rays, int nrays, const sp_scene_t *sc) {
  static const sp_scene_t none = {.wx = 1};
  if (!sc) sc = &none;
  if (!SIN[256])
    for (int i = 0; i < 1024; i++) SIN[i] = sinf(i * 6.2831853f / 1024);
  B = buf, WX = sc->wx;
  camera(cam);
  for (int y = 0; y < SP_H; y++) {  // deep blue, a touch lighter low down
    int k = y * 10 / SP_H;
    uint32_t c = (uint32_t)(4 + k / 3) << 16 | (uint32_t)(7 + k / 2) << 8 | (uint32_t)(17 + k);
    for (int x = 0; x < SP_W; x++) buf[y * SP_W + x] = c;
  }
  P(0);
  draw_stars(t);
  if (sc->luna) return draw_earth(earth, NULL), draw_luna(sc);
  float zs = dot(add(V(SP_SUN_X, 0, 0), mul(CP, -1)), CF), ze = -dot(CP, CF);
  int sun_back = zs > ze, wx = WX > 0.02f, ecl = sc->ecl != NULL;
  int moon_back = ecl && dot(add(V(sc->ecl->sun ? SP_MOON_X : SP_LUNAR_X, 0, 0), mul(CP, -1)), CF) > ze;
  P(1);
  if (sun_back) draw_sun(sun, t);
  P(2);
  if (wx) draw_wind(t, 0);
  P(3);
  if (wx) draw_field(t, 0);
  if (sc->zhr) draw_meteors(sc, t, 0);
  if (sc->norbit) draw_orbit(sc, 0);
  if (moon_back) draw_moon(sc);
  P(4);
  draw_earth(earth, sc);
  P(5);
  if (rays) draw_aurora(rays, nrays, t);
  P(6);
  if (ecl && sc->ecl->sun) draw_path(), draw_cone(sc);
  if (ecl && !moon_back) draw_moon(sc);
  if (sc->has_home) draw_home(sc);
  if (sc->npad) draw_pads(sc, t);
  if (sc->norbit) draw_orbit(sc, 1), draw_station(sc);
  if (sc->zhr) draw_meteors(sc, t, 1);
  if (!sun_back) draw_sun(sun, t);
  if (wx) draw_field(t, 1);
  P(7);
  if (wx) draw_wind(t, 1);
  P(8);
}
