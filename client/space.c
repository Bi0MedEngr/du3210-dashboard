// The Space page (included by dash.c): live space weather in 3D, drawn on the device by
// space3d.c into the box the page PNG leaves empty. The Worker only passes data along:
//   /space.txt         "wind KM/S PER_CM3 BZ", "kp K", "xray W/M2"
//   /space/day.jpg, /space/night.jpg   Earth textures (tools/space_earth.py)
//   /space/sun.jpg     NASA SDO's newest picture of the Sun
//   /space/aurora      NOAA's OVATION aurora grid (900 KB of JSON; parsed here)
//   /space/sky.txt     launches, the station's orbit, meteor showers, eclipses (space_sky.c)
//   /space/places.png, .txt   what's under the station (tools/space_places.py)
//   /space/moon.jpg, /space/relief.jpg   the Moon's color and mountains (tools/space_moon.py)
// Drag to look around; the buttons pick the view, and it stays there (setting "spview").
#include "space3d.h"
#include "orbit.h"
#include "moon.h"

#define SPX 218  // the box on the page; must match SPACE in dashboard.mjs
#define SPY 18
#define SP_CHIP_W 135  // seven across the box
#define SP_CHIP_H 46

static inline uint32_t sp_over(uint32_t bg, const uint8_t *c, int a);
static void sp_text(face_t *f, int x, int base, const char *s, const uint8_t *c);
static void sp_caption(int x, int base, const char *s, const uint8_t *c);
static struct {  // fetch thread -> main thread, guarded by mu
  uint32_t *earth;
  sp_sun_t sun;
  sp_ray_t *rays;
  int nrays, peak, have_earth;
  sp_wx_t wx;
  unsigned wxgen, skygen;
  struct sky *sky;
  uint32_t *moon;
  uint8_t *places;
  char *names;
  int view, have_moon, have_places;  // view: what's on screen, to fetch that first
  double due[9];
} si = {.wx = {400, 5, 0, 2, 1e-7f}};
static struct {  // main thread only
  uint32_t *buf, *earth;
  sp_sun_t sun;
  sp_ray_t *rays;
  int nrays, peak, view, active, moved, sx, sy, drawn, have_wx, frames;
  unsigned wxgen;
  uint32_t *moon;
  sp_wx_t wx;
  sp_cam_t cam;
  float yaw, pitch, yaw0, pitch0;  // the finger's turn, on top of the view's own camera
  double t0, last, world_at, view_at, touched, fps_at, busy;
  int luna;  // the last frame was the Moon's own view
} sc = {.touched = -1e9};
#include "space_sky.c"
struct sky { sky_t k; };

// ---- fetch thread
enum { SF_WX = 1, SF_EARTH, SF_SUN, SF_AURORA, SF_SKY, SF_MOON, SF_PLACES };
static int space_step(double t) {  // the next thing to fetch, or 0; call with mu held
  const double *d = si.due;
  if (t >= d[SF_WX]) return SF_WX;
  if (!si.have_earth && t >= d[SF_EARTH]) return SF_EARTH;
  if (si.view >= V_OWN && t >= d[SF_SKY]) return SF_SKY;
  if (si.view == V_ISS && !si.have_places && t >= d[SF_PLACES]) return SF_PLACES;
  if ((si.view == V_ECLIPSE || si.view == V_MOON) && !si.have_moon && t >= d[SF_MOON]) return SF_MOON;
  if (t >= d[SF_SUN]) return SF_SUN;
  if (t >= d[SF_AURORA]) return SF_AURORA;
  return t >= d[SF_SKY] ? SF_SKY : 0;
}
static void space_fetch(int step) {
  double t = now_s();
  pthread_mutex_lock(&mu);
  si.due[step] = t + 25;  // until this succeeds
  pthread_mutex_unlock(&mu);
  size_t n = 0;
  int w, h, c, w2, h2;
  if (step == SF_WX) {
    char *b = (char *)http_get("/space.txt", &n);
    if (!b) return;
    b = realloc(b, n + 1), b[n] = 0;
    sp_wx_t x = si.wx;  // only this thread writes it
    char *save = NULL;
    for (char *l = strtok_r(b, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
      float a, d, z;
      if (sscanf(l, "wind %f %f %f", &a, &d, &z) == 3) x.speed = a, x.density = d, x.bz = z;
      else if (sscanf(l, "kp %f", &a) == 1) x.kp = a;
      else if (sscanf(l, "xray %f", &a) == 1) x.xray = a;
    }
    free(b);
    pthread_mutex_lock(&mu);
    si.wx = x, si.wxgen++, si.due[SF_WX] = now_s() + 120;
    pthread_mutex_unlock(&mu);
  } else if (step == SF_EARTH) {
    uint8_t *j = http_get("/space/day.jpg", &n), *d = j ? stbi_load_from_memory(j, (int)n, &w, &h, &c, 3) : NULL;
    free(j);
    j = d ? http_get("/space/night.jpg", &n) : NULL;
    uint8_t *g = j ? stbi_load_from_memory(j, (int)n, &w2, &h2, &c, 1) : NULL;
    free(j);
    uint32_t *e = d && g && w == SP_OCT && h == SP_OCT && w2 == SP_OCT && h2 == SP_OCT ? sp_earth_tex(d, g) : NULL;
    free(d), free(g);
    if (!e) return logf_("space: no Earth texture");
    pthread_mutex_lock(&mu);
    free(si.earth), si.earth = e, si.have_earth = 1;
    pthread_mutex_unlock(&mu);
  } else if (step == SF_SUN) {
    uint8_t *j = http_get("/space/sun.jpg", &n), *d = j ? stbi_load_from_memory(j, (int)n, &w, &h, &c, 3) : NULL;
    free(j);
    sp_sun_t s = {0};
    int ok = d && w == h && w >= 256 && w <= 1024 && sp_sun_tex(d, w, &s);
    free(d);
    if (!ok) return logf_("space: no Sun picture");
    pthread_mutex_lock(&mu);
    free(si.sun.oct), free(si.sun.img), si.sun = s, si.due[SF_SUN] = now_s() + 900;
    pthread_mutex_unlock(&mu);
  } else if (step == SF_SKY) {
    char *b = (char *)http_get("/space/sky.txt", &n);
    struct sky *k = b ? calloc(1, sizeof *k) : NULL;
    if (b) b = realloc(b, n + 1), b[n] = 0;
    int ok = k && sky_parse(b, &k->k);
    free(b);
    if (!ok) return free(k), logf_("space: no sky data");
    static pass_t pass;  // worked out once, until it is over or the orbit changes
    static char of[72];
    static int found;
    double u = sky_utc(), next = 600;
    if (k->k.has_orb && k->k.has_home && u) {
      if (strcmp(of, k->k.tle) || !found || pass.end < u) {
        double a = now_s();
        found = orbit_pass(&k->k.orb, u, 10, k->k.lat, k->k.lon, 25, &pass), snprintf(of, sizeof of, "%s", k->k.tle);
        logf_("space: station pass %s, %.2f s to find", found ? "found" : "none in 10 days", now_s() - a);
      }
      k->k.pass = pass, k->k.pass_ok = found;
      if (found && pass.end - u < next) next = pass.end - u + 5;
    }
    for (int i = 0; i < k->k.nl; i++)
      if (fabs(k->k.l[i].t - u) < 2400) next = next < 120 ? next : 120;  // around a launch, look often
    pthread_mutex_lock(&mu);
    free(si.sky), si.sky = k, si.due[SF_SKY] = now_s() + next;
    pthread_mutex_unlock(&mu);
  } else if (step == SF_MOON) {
    uint8_t *j = http_get("/space/moon.jpg", &n), *d = j ? stbi_load_from_memory(j, (int)n, &w, &h, &c, 3) : NULL;
    free(j);
    j = d ? http_get("/space/relief.jpg", &n) : NULL;
    uint8_t *g = j ? stbi_load_from_memory(j, (int)n, &w2, &h2, &c, 1) : NULL;
    free(j);
    uint32_t *m = d && g && w == SP_MOON && h == SP_MOON && w2 == SP_MOON && h2 == SP_MOON ? sp_moon_tex(d, g) : NULL;
    free(d), free(g);
    if (!m) return logf_("space: no Moon texture");
    pthread_mutex_lock(&mu);
    free(si.moon), si.moon = m, si.have_moon = 1;
    pthread_mutex_unlock(&mu);
  } else if (step == SF_PLACES) {
    uint8_t *j = http_get("/space/places.png", &n), *g = j ? stbi_load_from_memory(j, (int)n, &w, &h, &c, 1) : NULL;
    free(j);
    char *b = g ? (char *)http_get("/space/places.txt", &n) : NULL;
    if (!b || w != 720 || h != 360) return free(b), free(g), logf_("space: no place names");
    b = realloc(b, n + 1), b[n] = 0;
    pthread_mutex_lock(&mu);
    free(si.places), free(si.names), si.places = g, si.names = b, si.have_places = 1;
    pthread_mutex_unlock(&mu);
  } else {
    char *b = (char *)http_get("/space/aurora", &n);
    int nr = 0, pk = 0;
    sp_ray_t *r = b ? sp_aurora_parse(b, (long)n, &nr, &pk) : NULL;
    free(b);
    if (!r) return logf_("space: no aurora grid");
    pthread_mutex_lock(&mu);
    free(si.rays), si.rays = r, si.nrays = nr, si.peak = pk, si.due[SF_AURORA] = now_s() + 600;
    pthread_mutex_unlock(&mu);
  }
}

// ---- main thread
static void space_free(void) {  // ~10 MB back (a game is starting); fetched again on the next visit
  pthread_mutex_lock(&mu);
  free(si.earth), free(si.sun.oct), free(si.sun.img), free(si.rays), free(si.moon), free(si.places), free(si.names);
  si.earth = si.moon = NULL, si.rays = NULL, si.places = NULL, si.names = NULL, memset(&si.sun, 0, sizeof si.sun);
  si.have_earth = si.have_moon = si.have_places = 0, si.due[SF_EARTH] = si.due[SF_SUN] = si.due[SF_AURORA] = si.due[SF_MOON] = si.due[SF_PLACES] = 0;
  pthread_mutex_unlock(&mu);
  free(sc.buf), free(sc.earth), free(sc.sun.oct), free(sc.sun.img), free(sc.rays);
  free(sc.moon), free(sk.pan), free(sk.places), free(sk.names);
  sc.buf = sc.earth = sc.moon = sk.pan = NULL, sc.rays = NULL, sc.nrays = 0, memset(&sc.sun, 0, sizeof sc.sun);
  sk.places = NULL, sk.names = NULL, sk.nnames = 0, sk.pan_at = 0;
}
static void space_adopt(void) {
  pthread_mutex_lock(&mu);
  if (si.earth) free(sc.earth), sc.earth = si.earth, si.earth = NULL;
  if (si.sun.oct) free(sc.sun.oct), free(sc.sun.img), sc.sun = si.sun, memset(&si.sun, 0, sizeof si.sun);
  if (si.rays) free(sc.rays), sc.rays = si.rays, sc.nrays = si.nrays, sc.peak = si.peak, si.rays = NULL;
  if (si.wxgen != sc.wxgen) sc.wx = si.wx, sc.wxgen = si.wxgen, sc.have_wx = 1, sc.world_at = 0;
  if (si.moon) free(sc.moon), sc.moon = si.moon, si.moon = NULL;
  if (si.places) {
    free(sk.places), free(sk.names), sk.places = si.places, sk.names = si.names, si.places = NULL, si.names = NULL, sk.nnames = 0;
    for (char *c = strtok(sk.names, "\r\n"); c && sk.nnames < 256; c = strtok(NULL, "\r\n")) sk.name[sk.nnames++] = c;
  }
  struct sky *k = si.sky;
  si.sky = NULL, si.view = sc.view;
  double utc = clk_utc ? clk_utc + (now_s() - clk_at) : 0;
  pthread_mutex_unlock(&mu);
  if (k) sky_adopt(&k->k), free(k);
  double t = now_s();
  if (!sc.world_at || t - sc.world_at > 30) sp_world(utc ? utc : 1.8e9, sc.have_wx ? &sc.wx : &si.wx), sc.world_at = t;
}

static inline uint32_t sp_over(uint32_t bg, const uint8_t *c, int a) {  // a 0..255
  uint32_t o = 0;
  for (int k = 0; k < 3; k++) {
    int b = bg >> (16 - 8 * k) & 255;
    o = o << 8 | (uint32_t)(b + ((c[k] - b) * a + 127) / 255);
  }
  return o;
}
static inline void sp_glow(uint32_t *p, const uint8_t *c, int a) {
  if (a < 6) return;  // too faint to see, and most of a letter's box
  uint32_t v = *p, r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255, m = r > g ? r : g;
  int k = 256 - (int)(m > b ? m : b) * 347 / 256;
  if (k <= 0) return;
  uint32_t f = (uint32_t)(a * k * 206) >> 16;  // 4/5 of it, to 256
  r += c[0] * f >> 8, g += c[1] * f >> 8, b += c[2] * f >> 8;
  *p = (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}
static void sp_text(face_t *f, int x, int base, const char *s, const uint8_t *c) {
  if (!f->a) face_load(f);
  const uint8_t *hl = glows && bright(c) ? halo_of(f) : NULL;
  int hx = x;
  for (const char *q = s; hl && *q; q++) {
    int i = glyph_of((unsigned char)*q);
    const ui_glyph_t *g = &f->d->g[i];
    for (int y = 0; *q != ' ' && y < f->d->h + 2 * HALO; y++)
      for (int k = 0; k < g->w + 2 * HALO; k++) {
        int px = hx + g->l + k - HALO, py = base - f->d->base + y - HALO;
        if (px >= 0 && py >= 0 && px < tx_w && py < tx_h) sp_glow(&tx_buf[py * tx_w + px], c, hl[(size_t)y * f->hw + g->x + i * 2 * HALO + k]);
      }
    hx += g->adv;
  }
  for (; f->a && *s; s++) {
    const ui_glyph_t *g = &f->d->g[glyph_of((unsigned char)*s)];
    for (int y = 0; *s != ' ' && y < f->d->h; y++)
      for (int k = 0; k < g->w; k++) {
        int px = x + g->l + k, py = base - f->d->base + y, a = f->a[(size_t)y * f->aw + g->x + k];
        if (a && px >= 0 && py >= 0 && px < tx_w && py < tx_h) tx_buf[py * tx_w + px] = sp_over(tx_buf[py * tx_w + px], c, a);
      }
    x += g->adv;
  }
}
static void sp_caption(int x, int base, const char *s, const uint8_t *c) {  // on a dark pill, to read over the Sun
  static const uint8_t bg[3] = {6, 10, 24};
  int w = text_w(&F_r20, s) + 24, h = 34, x0 = x - 12, y0 = base - 24;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int px = x0 + i, py = y0 + j, e = i < 17 ? i : i >= w - 17 ? w - 1 - i : 17;
      if (px < 0 || py < 0 || px >= SP_W || py >= SP_H) continue;
      double a = e >= 17 ? 1 : clampd(17.5 - hypot(17 - e - 0.5, j + 0.5 - 17), 0, 1);
      if (a > 0) sc.buf[py * SP_W + px] = sp_over(sc.buf[py * SP_W + px], bg, (int)(a * 165));
    }
  sp_text(&F_r20, x, base, s, c);
}
static int sp_chip_x(int i) { return 19 + i * (SP_CHIP_W + 10); }
#define SP_CHIP_Y (SP_H - SP_CHIP_H - 18)
static void sp_overlay(void) {
  const uint8_t *acc = ACC, *ink = INK;
  static uint8_t in[SP_CHIP_H][SP_CHIP_W], rim[SP_CHIP_H][SP_CHIP_W];
  static int made = 99;
  if (made != corner(14)) {
    made = corner(14);
    for (int y = 0; y < SP_CHIP_H; y++)
      for (int x = 0; x < SP_CHIP_W; x++) {
        double d = sd_rrect(x + 0.5f, y + 0.5f, 1, 1, SP_CHIP_W - 2, SP_CHIP_H - 2, made);
        in[y][x] = (uint8_t)(clampd(0.5 - d, 0, 1) * 215), rim[y][x] = (uint8_t)(clampd(1.25 - fabs(d), 0, 1) * 255);
      }
  }
  tx_to(sc.buf, SP_W, SP_H);
  for (int i = 0; i < NVIEW; i++) {
    int x0 = sp_chip_x(i), on = sc.view == i, solid = skin->blocks;
    const uint8_t *fill = solid ? on ? acc : i & 1 ? SUB : FAINT : on ? ACCDIM : CARD, *line = solid ? fill : on ? acc : skin->edge2;
    if (skin->light) {
      for (int y = 0; y < SP_CHIP_H; y++)
        for (int x = 0; x < SP_CHIP_W; x++) {
          int k = win_px(x / 2, y / 2, SP_CHIP_W / 2, SP_CHIP_H / 2, on, on);
          if (k >= 0) sc.buf[(SP_CHIP_Y + y) * SP_W + (x0 & ~1) + x] = (uint32_t)WIN[k][0] << 16 | WIN[k][1] << 8 | WIN[k][2];
        }
      sp_text(&F_r20, (x0 + (SP_CHIP_W - text_w(&F_r20, SP_VIEW[i])) / 2) & ~1, SP_CHIP_Y + 30, SP_VIEW[i], on ? WIN[2] : INK);
      continue;
    }
    for (int y = -14; glows && on && y < SP_CHIP_H + 14; y++)
      for (int x = -14; x < SP_CHIP_W + 14; x++) {
        double d = sd_rrect(x + 0.5f, y + 0.5f, 1, 1, SP_CHIP_W - 2, SP_CHIP_H - 2, made);
        if (d > 0 && x0 + x >= 0) sp_glow(&sc.buf[(SP_CHIP_Y + y) * SP_W + x0 + x], line, ring_glow(d));
      }
    for (int y = 0; y < SP_CHIP_H; y++)
      for (int x = 0; x < SP_CHIP_W; x++) {
        uint32_t *p = &sc.buf[(SP_CHIP_Y + y) * SP_W + x0 + x];
        if (in[y][x]) *p = sp_over(*p, fill, solid && in[y][x] == 215 ? 255 : in[y][x]);
        if (rim[y][x]) *p = sp_over(*p, line, rim[y][x]);
      }
    sp_text(&F_r20, x0 + (SP_CHIP_W - text_w(&F_r20, SP_VIEW[i])) / 2, SP_CHIP_Y + (solid ? 32 : 30), SP_VIEW[i], solid ? BG0 : on ? acc : ink);
  }
  char s[96] = "";
  if (sc.view == V_OVER && sc.have_wx) snprintf(s, sizeof s, "The wind leaving the Sun now gets here in %.1f days", 149.6e6 / clampd(sc.wx.speed, 200, 1500) / 86400);
  else if (sc.view == V_AURORA && sc.rays) snprintf(s, sizeof s, "Aurora forecast from NOAA, best odds %d%%", sc.peak);
  else sky_caption(sc.view, sky_utc(), s, sizeof s);
  if (*s) sp_caption(32, 44, s, S_INK);
  if (sc.view >= V_OWN) sky_labels(sc.view);
  float x, y;
  if (sc.view == 0 && sc.have_wx && sp_project(sp_nose(), 0, 0, &x, &y) && x > 20 && x < SP_W - 20) {  // how far out the shield holds
    int mi = (int)((sp_standoff() - 1) * SP_RE_MI / 1000 + 0.5);  // above the ground
    snprintf(s, sizeof s, "Magnetic shield: %d,000 miles out", mi);
    int w = text_w(&F_r20, s), tx = (int)clampd(x - w / 2, 16, SP_W - w - 16), ty = (int)clampd(y - 170, 96, SP_H - 120);
    for (int k = ty + 12; k < (int)y - 4; k++)
      if (k >= 0 && k < SP_H) sc.buf[k * SP_W + (int)x] = sp_over(sc.buf[k * SP_W + (int)x], S_SUB, 110);
    for (int j = -3; j <= 3; j++)
      for (int i = -3; i <= 3; i++)
        if (i * i + j * j <= 10 && y + j >= 0 && y + j < SP_H) sc.buf[((int)y + j) * SP_W + (int)x + i] = 0xf2f6ff;
    sp_caption(tx, ty, s, S_INK);
  }
}

static void space_bg(const uint8_t *rgb, int w, int h) {  // the page's own background, for the panel; call with mu held
  for (int y = 0; rgb && w > 1280 && y < 600 && y < h; y++) {
    const uint8_t *p = rgb + ((size_t)y * w + (skin->panel ? skin->panel : 1278)) * 3;
    if (skin->glow) p = skin->bg0;  // the page there has light from the letters around it
    sk.bg[y] = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
  }
  sk.pan_at = 0;
}
static void space_paint(int panel) {  // the last frame, into the box on the page (rounded corners); and the panel
  if (!sc.buf || !sc.drawn) return;
  for (int y = 0; panel && sc.view >= V_OWN && sk.pan && y < SP_H; y++)
    for (int x = 0; x < PAN_W; x++)
      if (PAN_X + x < 1526 || SPY + y >= 74) {  // not the cog
        uint32_t c = sk.pan[y * PAN_W + x];
        plot(PAN_X + x, SPY + y, pack(c >> 16, c >> 8, c));
      }
  if (panel && sc.view >= V_OWN && skin->glow)  // the light of the title that was there, around the panel
    for (int y = 0; y < 84; y++)
      for (int x = PAN_X - 10; x < (y < SPY ? 1526 : PAN_X); x++) plot(x, y, pack(skin->bg0[0], skin->bg0[1], skin->bg0[2]));
  const struct fb_var_screeninfo *v = &fb.v;
  int fast = fb.rot == 0 && v->bits_per_pixel == 32 && g2d_swizzle <= 0 && v->red.offset == 16 && v->green.offset == 8 && v->blue.offset == 0 &&
             v->red.length == 8 && SPX + SP_W <= (int)v->xres && SPY + SP_H <= (int)v->yres;
  uint32_t al = v->transp.length ? ((1u << v->transp.length) - 1) << v->transp.offset : 0;
  const int r = skin->light ? 0 : 16;
  for (int y = 0; y < SP_H; y++) {
    int in = 0;
    if (y < r || y >= SP_H - r) {
      double dy = (y < r ? r - y : y - (SP_H - r) + 1) - 0.5;
      in = (int)(r - sqrt((double)r * r - dy * dy) + 0.5);
    }
    const uint32_t *s = sc.buf + y * SP_W;
    if (skin->tube) {
      static uint32_t green[SP_W];
      const uint32_t *lut = TUBE_ROW(SPY + y);
      for (int x = in; x < SP_W - in; x++) green[x] = lut[LUMA(s[x] >> 16 & 255, s[x] >> 8 & 255, s[x] & 255)];
      s = green;
    }
    if (fast) {
      uint32_t *d = (uint32_t *)(fb.vis + (size_t)(SPY + y) * fb.f.line_length) + SPX;
      if (sw_dim >= 256) for (int x = in; x < SP_W - in; x++) d[x] = s[x] | al;
      else for (int x = in; x < SP_W - in; x++) d[x] = (((s[x] & 0xff00ff) * sw_dim >> 8 & 0xff00ff) | ((s[x] >> 8 & 255) * sw_dim & 0xff00)) | al;
    } else {
      for (int x = in; x < SP_W - in; x++) plot(SPX + x, SPY + y, pack(s[x] >> 16, s[x] >> 8, s[x]));
    }
  }
}

static float sp_wrap(float a) { return remainderf(a, 2 * (float)M_PI); }
static void space_view(int v, double t) { sc.view = v, sc.view_at = t, sc.yaw = sc.pitch = 0, sc.world_at = 0, sk.pan_at = 0; }
static int space_saved(void) {  // the view picked last time
  pthread_mutex_lock(&mu);
  const char *p = strstr(settings_q, "&spview=");
  int v = p && p[8] >= '0' && p[8] < '0' + NVIEW ? p[8] - '0' : 0;
  pthread_mutex_unlock(&mu);
  return v;
}
static void space_frame(void) {  // renders and shows one frame; takes mu only briefly
  double t = now_s();
  if (!sc.buf && !(sc.buf = malloc((size_t)SP_W * SP_H * 4))) return;
  space_adopt();
  double utc = sky_utc();
  double dt = t - sc.last;
  int fresh = !sc.last || dt > 2;  // just opened: start on the view picked last, no flight
  if (fresh) sc.t0 = t, sc.fps_at = t, sc.frames = 0, sc.busy = 0, space_view(space_saved(), t);
  sc.last = t, dt = clampd(dt, 0, 0.25);
  double s = t - sc.t0;
  if (!sc.active && t - sc.touched > 25) sc.yaw *= exp(-dt * 0.8), sc.pitch *= exp(-dt * 0.8);  // drift back
  sp_cam_t g;
  sk.s.zhr = sk.s.norbit = sk.s.npad = sk.s.has_home = 0, sk.s.ecl = NULL, sk.s.luna = NULL;
  if (sc.view >= V_OWN) sky_scene(sc.view, utc, s, t - sc.view_at, &g);
  else if (sc.view == V_OVER) g = (sp_cam_t){2.26f + 0.20f * sin(s * 0.11), 0.25f + 0.07f * sin(s * 0.083), 10.4f, 3.95f, 0, 0, 0, 0, 1};
  else {  // the aurora: over North America, but never far from the night side, where the aurora shows
    float y = sp_wrap(sp_yaw_of(-95) - (float)M_PI);
    g = (sp_cam_t){(float)M_PI + (float)clampd(y, -1.3, 1.3) + 0.30f * sin(s * 0.09), 0.92f + 0.08f * sin(s * 0.07), 3.6f, 0, 0, 0.12f, 0, 0, 1};
  }
  float turn = g.uz < 0 ? -1 : 1;  // "up" points south at a southern launch site: a drag still follows the finger
  int luna = sk.s.luna != NULL, cut = fresh || luna != sc.luna;  // to and from the Moon's view: a cut, not a flight
  float k = 1 - exp(-dt * (sc.active ? 12 : 1.7));
  if (luna) {  // there the camera moves with the Moon, however fast its days go by; only the finger's turn is eased
    if (cut) sk.ty = sc.yaw, sk.tp = sc.pitch;
    sk.ty += (sc.yaw - sk.ty) * k, sk.tp += (sc.pitch - sk.tp) * k;
    g.yaw += sk.ty, g.pitch = clampd(g.pitch + sk.tp, -1.4, 1.4);
  } else g.yaw += sc.yaw * turn, g.pitch = clampd(g.pitch + sc.pitch * turn, -1.4, 1.4);
  sc.luna = luna, sk.luna.quick = sk.moving || sc.active;
  if (cut) sc.cam = g, sc.cam.dist = g.dist * 1.25f, sk.s.wx = sc.view < V_OWN;
  sk.s.wx += ((sc.view < V_OWN) - sk.s.wx) * (1 - exp(-dt * 3.5));
  float far = sc.cam.dist + (g.dist - sc.cam.dist) * k;
  if (luna) sc.cam = g, k = 0;
  sc.cam.yaw += sp_wrap(g.yaw - sc.cam.yaw) * k, sc.cam.pitch += (g.pitch - sc.cam.pitch) * k, sc.cam.dist = far;
  sc.cam.tx += (g.tx - sc.cam.tx) * k, sc.cam.ty += (g.ty - sc.cam.ty) * k, sc.cam.tz += (g.tz - sc.cam.tz) * k;
  sc.cam.ux += (g.ux - sc.cam.ux) * k, sc.cam.uy += (g.uy - sc.cam.uy) * k, sc.cam.uz += (g.uz - sc.cam.uz) * k;
  sk.s.moon = sc.moon;
  // The aurora is a forecast for now: not for the Earth on the day of an eclipse.
  sp_render(sc.buf, &sc.cam, s, sc.earth, sc.sun.oct ? &sc.sun : NULL, sc.view == V_ECLIPSE ? NULL : sc.rays, sc.nrays, &sk.s);
  sp_overlay();
  sc.drawn = 1;
  int panel = sky_panel(sc.view, utc);
  space_paint(panel);
  sc.busy += now_s() - t;
  if (fb.rot == 0) present_rect[0] = SPX, present_rect[1] = SPY, present_rect[2] = panel ? PAN_X + PAN_W - SPX : SP_W, present_rect[3] = SP_H;
  present();
  if (++sc.frames == 300) {
    double n = now_s();
    logf_("space: %.1f fps, %.0f ms drawing", sc.frames / (n - sc.fps_at), sc.busy / sc.frames * 1000);
    sc.fps_at = n, sc.frames = 0, sc.busy = 0;
  }
}
static int space_touch(int ev, int x, int y) {  // 1 = the scene took it; 2 = and the page itself must be drawn again
  double t = now_s();
  if (ev & TOUCH_DOWN) sk.row = sky_row(sc.view, x, y);
  if (sk.row >= 0) {  // a launch, shower or eclipse in the list
    if (ev & TOUCH_UP) {
      if (sky_row(sc.view, x, y) == sk.row && sk.row != sk.pick[sc.view]) {
        sky_pick(sc.view, sk.row), sc.view_at = t, sc.yaw = sc.pitch = 0, sk.pan_at = 0;
        logf_("space: %s %d", SP_VIEW[sc.view], sk.row);
      }
      sk.row = -1;
    }
    return 1;
  }
  x -= SPX, y -= SPY;
  if (ev & TOUCH_DOWN) {
    sc.active = x >= 0 && y >= 0 && x < SP_W && y < SP_H, sc.moved = 0;
    sc.sx = x, sc.sy = y, sc.yaw0 = sc.yaw, sc.pitch0 = sc.pitch;
  }
  if (!sc.active) return 0;
  sc.touched = t;
  if (ev & TOUCH_MOVE) {
    if (!sc.moved && (abs(x - sc.sx) > 12 || abs(y - sc.sy) > 12)) sc.moved = 1;
    if (sc.moved) sc.yaw = sc.yaw0 - (x - sc.sx) * 0.006f, sc.pitch = clampd(sc.pitch0 + (y - sc.sy) * 0.005f, -2.3, 2.3);
  }
  if (!(ev & TOUCH_UP)) return 1;
  sc.active = 0;
  if (sc.moved) return 1;
  for (int v = 0; v < NVIEW; v++) {
    if (x < sp_chip_x(v) - 5 || x >= sp_chip_x(v) + SP_CHIP_W + 5 || y < SP_CHIP_Y - 10 || v == sc.view) continue;
    int page = sc.view >= V_OWN && v < V_OWN;  // back to the page's own panel
    char kv[16];
    space_view(v, t), logf_("space view %s", SP_VIEW[v]);
    snprintf(kv, sizeof kv, "spview=%d", v);
    pthread_mutex_lock(&mu);
    if (settings_put(kv)) settings_save();
    pthread_mutex_unlock(&mu);
    return page ? 2 : 1;
  }
  return 1;
}
