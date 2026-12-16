// Photo screensaver: after "saver" minutes without a touch (Settings > Photos; 0 = off) the
// main thread runs saver_run(), which shows the pictures in SD dash/photos in shuffled order
// until the screen is touched. The pictures arrive ready-made, 1600x600 JPEGs (the Mac lays
// them out; see photos/sync.py outside this repo). Included by dash.c.
#define PHOTOS_DIR "/mnt/extsd/dash/photos"
#define SV_MAX 1500
#define SV_FADE 1.2  // seconds
static const char *photos_dir(void) { const char *d = getenv("DASH_PHOTOS"); return d ? d : PHOTOS_DIR; }

static int saver_min(void) {  // call with mu held (reads settings_q)
  const char *p = strstr(settings_q, "&saver=");
  int m = p ? atoi(p + 7) : 5;
  return m < 0 || m > 600 ? 5 : m;
}

static double sv_hold(void) {  // seconds a slide stays up: the "slide" setting
  const char *h = getenv("DASH_SAVER_HOLD");
  if (h) return atof(h);
  pthread_mutex_lock(&mu);
  const char *p = strstr(settings_q, "&slide=");
  int s = p ? atoi(p + 7) : 15;
  pthread_mutex_unlock(&mu);
  return s < 3 || s > 3600 ? 15 : s;
}

static char (*sv_name)[48];
static int sv_n, sv_i;
static int sv_scan(void) {  // the folder, shuffled; keeps the last shown picture from coming first
  char last[48] = "";
  if (sv_n) snprintf(last, sizeof last, "%s", sv_name[sv_n - 1]);
  sv_n = sv_i = 0;
  DIR *d = opendir(photos_dir());
  if (!d) return 0;
  struct dirent *e;
  while (sv_n < SV_MAX && (e = readdir(d))) {
    size_t l = strlen(e->d_name);
    if (e->d_name[0] != '.' && l > 4 && l < sizeof sv_name[0] && !strcasecmp(e->d_name + l - 4, ".jpg")) memcpy(sv_name[sv_n++], e->d_name, l + 1);
  }
  closedir(d);
  unsigned seed = 1;
  int r = open("/dev/urandom", O_RDONLY);
  if (r >= 0) read(r, &seed, sizeof seed), close(r);
  srandom(seed);
  for (int i = sv_n - 1; i > 0; i--) {
    char t[48];
    int j = random() % (i + 1);
    memcpy(t, sv_name[i], 48), memcpy(sv_name[i], sv_name[j], 48), memcpy(sv_name[j], t, 48);
  }
  if (sv_n > 1 && !strcmp(sv_name[0], last)) memcpy(sv_name[0], sv_name[1], 48), memcpy(sv_name[1], last, 48);
  return sv_n;
}

// Decodes a picture into framebuffer pixels (malloc'd, LW x LH), or NULL.
static uint32_t *sv_load(const char *name) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", photos_dir(), name);
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  uint8_t *b = n > 0 && n < 4 << 20 ? malloc(n) : NULL, *img = NULL;
  int w = 0, h = 0, c;
  if (b && fread(b, 1, n, f) == (size_t)n) img = stbi_load_from_memory(b, (int)n, &w, &h, &c, 4);
  fclose(f), free(b);
  if (img && (w != LW || h != LH)) stbi_image_free(img), img = NULL;
  if (!img) return logf_("photos: %s: not a %dx%d jpeg", name, LW, LH), NULL;
  uint32_t *px = (uint32_t *)img;  // in place: 4 bytes in, 4 bytes out
  for (int i = 0; i < LW * LH; i++) {
    const uint8_t *s = (uint8_t *)&px[i];
    px[i] = pack(s[0], s[1], s[2]);
  }
  return px;
}

// ---- the clock, bottom right: drawn into the picture, with what it covers kept aside
#define CK_W 190
#define CK_H 60
#define CK_X (LW - 24 - CK_W)
#define CK_Y (LH - 24 - CK_H)
static uint32_t ck_under[CK_W * CK_H];
static int ck_minute(void) {  // minutes since midnight here, or -1 while the time isn't known
  pthread_mutex_lock(&mu);
  long long now = clk_utc ? clk_utc + (long long)(now_s() - clk_at) + clk_tz * 60 : -1;
  int ok = clk_utc && clk_tz != CLK_NO_TZ;
  pthread_mutex_unlock(&mu);
  return ok ? (int)(now / 60 % 1440) : -1;
}
static inline uint32_t sv_mix(uint32_t p, uint32_t q, int a) {  // a 0..256 of q; any 8-bit-per-channel order
  uint32_t lo = ((p & 0xff00ff) * (256 - a) + (q & 0xff00ff) * a) >> 8 & 0xff00ff;
  uint32_t hi = ((p >> 8 & 0xff00ff) * (256 - a) + (q >> 8 & 0xff00ff) * a) & 0xff00ff00;
  return lo | hi;
}
static void ck_draw(uint32_t *px, int minute) {  // saves what's under it first
  for (int y = 0; y < CK_H; y++) memcpy(ck_under + y * CK_W, px + (CK_Y + y) * LW + CK_X, CK_W * 4);
  if (minute < 0) return;
  uint32_t dark = pack(8, 12, 22), ink = pack(255, 255, 255);
  const face_t *f = &F_b30;
  char s[12];
  int h = minute / 60;
  snprintf(s, sizeof s, "%d:%02d %s", h % 12 ? h % 12 : 12, minute % 60, h < 12 ? "AM" : "PM");
  int w = text_w(f, s) + 44, x0 = LW - 24 - w, r = CK_H / 2;
  if (w > CK_W) return;
  for (int y = 0; y < CK_H; y++)
    for (int x = 0; x < w; x++) {
      double dx = x + 0.5 < r ? r - x - 0.5 : x + 0.5 > w - r ? x + 0.5 - (w - r) : 0, dy = y + 0.5 - r;
      int a = cov(hypot(dx, dy) - r) * 130 >> 8;
      uint32_t *d = px + (CK_Y + y) * LW + x0 + x;
      if (a > 0) *d = sv_mix(*d, dark, a);
    }
  int x = x0 + 22, base = CK_Y + CK_H / 2 + 11;
  for (const char *p = s; *p; p++) {
    const ui_glyph_t *g = &f->d->g[glyph_of((unsigned char)*p)];
    if (f->a && *p != ' ')
      for (int y = 0; y < f->d->h; y++)
        for (int k = 0; k < g->w; k++) {
          int a = f->a[(size_t)y * f->aw + g->x + k], py = base - f->d->base + y, pxx = x + g->l + k;
          if (a && py >= 0 && py < LH && pxx >= 0 && pxx < LW) px[py * LW + pxx] = sv_mix(px[py * LW + pxx], ink, a + (a >> 7));
        }
    x += g->adv;
  }
}
static void ck_erase(uint32_t *px) {
  for (int y = 0; y < CK_H; y++) memcpy(px + (CK_Y + y) * LW + CK_X, ck_under + y * CK_W, CK_W * 4);
}

// ---- Claude usage: two thin bars in the bottom left corner (5-hour over 7-day), in the gauge colors.
// The fetch thread asks /usage.txt once a minute while the saver is up.
#define GB_X 24
#define GB_W 400
#define GB_BAR 7
#define GB_Y (LH - 27)  // first row of the strip: 1 px shade, bar, gap, bar, 1 px shade
#define GB_H (2 * GB_BAR + 5)
#define GB_OLD 900  // seconds without an answer before the bars go away
typedef struct { int pct[2]; uint32_t col[2]; } gauge_t;  // pct -1 = not known
static gauge_t usage = {{-1, -1}, {0, 0}};                 // guarded by mu, like the two below
static double usage_at, usage_due;
static uint32_t gb_under[GB_W * GB_H];

static void usage_parse(const char *b, gauge_t *g) {
  *g = (gauge_t){{-1, -1}, {0, 0}};
  for (const char *l = b; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
    char id[8];
    int pct;
    unsigned c;
    if (sscanf(l, "%7s %d %6x", id, &pct, &c) != 3 || pct < 0 || pct > 100) continue;
    int k = !strcmp(id, "five") ? 0 : !strcmp(id, "week") ? 1 : -1;
    if (k >= 0) g->pct[k] = pct, g->col[k] = pack(c >> 16 & 255, c >> 8 & 255, c & 255);
  }
}
static void usage_fetch(void) {
  size_t n;
  char *b = (char *)http_get("/usage.txt?v=1", &n);
  gauge_t g;
  if (b) b = realloc(b, n + 1), b[n] = 0, usage_parse(b, &g);
  pthread_mutex_lock(&mu);
  if (b) usage = g, usage_at = now_s();
  usage_due = now_s() + (b ? 60 : 15);
  pthread_mutex_unlock(&mu);
  free(b);
}
static gauge_t usage_now(void) {
  pthread_mutex_lock(&mu);
  gauge_t g = usage;
  if (!usage_at || now_s() - usage_at > GB_OLD) g = (gauge_t){{-1, -1}, {0, 0}};
  pthread_mutex_unlock(&mu);
  return g;
}
static void gb_pill(uint32_t *px, double x0, double y0, double w, double h, uint32_t c, int alpha) {  // round ends
  double r = h / 2;
  for (int y = (int)y0; y < y0 + h; y++)
    for (int x = (int)x0; x < x0 + w; x++) {
      double cx = x + 0.5, dx = cx < x0 + r ? x0 + r - cx : cx > x0 + w - r ? cx - (x0 + w - r) : 0;
      int a = (dx > 0 ? cov(hypot(dx, y + 0.5 - y0 - r) - r) : 256) * alpha >> 8;
      if (a > 0) px[y * LW + x] = sv_mix(px[y * LW + x], c, a);
    }
}
static void gb_draw(uint32_t *px, const gauge_t *g) {  // saves what's under it first
  for (int y = 0; y < GB_H; y++) memcpy(gb_under + y * GB_W, px + (GB_Y + y) * LW + GB_X, GB_W * 4);
  for (int k = 0; k < 2; k++) {
    if (g->pct[k] < 0) continue;
    int y = GB_Y + 1 + k * (GB_BAR + 3), w = (GB_W - 2) * g->pct[k] / 100;
    gb_pill(px, GB_X, y - 1, GB_W, GB_BAR + 2, pack(8, 12, 22), 110);  // the track, so it shows on a bright picture
    if (g->pct[k]) gb_pill(px, GB_X + 1, y, w < GB_BAR ? GB_BAR : w, GB_BAR, g->col[k], 215);
  }
}
static void gb_erase(uint32_t *px) {
  for (int y = 0; y < GB_H; y++) memcpy(px + (GB_Y + y) * LW + GB_X, gb_under + y * GB_W, GB_W * 4);
}

// ---- drawing
static int sv_plain(void) { return fb.rot == 0 && fb.v.bits_per_pixel == 32 && fb.v.xres >= LW && fb.v.yres >= LH; }
static void sv_rows(const uint32_t *px, int x0, int y0, int w, int h) {
  for (int y = y0; y < y0 + h; y++) memcpy((uint32_t *)(fb.vis + (size_t)y * fb.f.line_length) + x0, px + (size_t)y * LW + x0, (size_t)w * 4);
}
static void sv_blend_row(uint32_t *o, const uint32_t *p, const uint32_t *q, int a) {  // a 1..255 of q
#ifdef __ARM_NEON
  uint8x8_t wa = vdup_n_u8(a), wb = vdup_n_u8(255 - a);
  for (int x = 0; x < LW; x += 4) {
    uint8x16_t u = vld1q_u8((const uint8_t *)(p + x)), v = vld1q_u8((const uint8_t *)(q + x));
    uint16x8_t lo = vmlal_u8(vmull_u8(vget_low_u8(u), wb), vget_low_u8(v), wa), hi = vmlal_u8(vmull_u8(vget_high_u8(u), wb), vget_high_u8(v), wa);
    vst1q_u8((uint8_t *)(o + x), vcombine_u8(vrshrn_n_u16(vrsraq_n_u16(lo, lo, 8), 8), vrshrn_n_u16(vrsraq_n_u16(hi, hi, 8), 8)));  // exact /255
  }
#else
  for (int x = 0; x < LW; x++) o[x] = sv_mix(p[x], q[x], a + (a >> 7));
#endif
}

// Waits up to ms for a touch; 1 = the screen was touched, and that touch is over and spent.
static int sv_touched(int ms) {
  struct pollfd pf = {.fd = ts.fd, .events = POLLIN};
  if (ts.fd < 0) return usleep(ms * 1000), 0;
  if (!touch_poll(ms)) return 0;
  int x, y, ev = touch_events(&x, &y);
  if (!ev) return 0;
  double t0 = now_s();
  while (ts.down && now_s() - t0 < 10)
    if (poll(&pf, 1, 100) > 0) touch_events(&x, &y);
  ts.down = 0;  // still held after 10 s: its lift won't count as a tap either
  return 1;
}

// Runs until a touch (or the pictures are gone). Returns 0 if there was nothing to show.
static int saver_run(const char *sd) {
  if (!sv_plain()) return 0;
  sv_name = malloc(SV_MAX * sizeof sv_name[0]);
  sv_n = 0;
  if (!sv_name || !sv_scan()) return free(sv_name), sv_name = NULL, sv_n = 0, 0;
  logf_("photos: start, %d pictures", sv_n);
  pthread_mutex_lock(&mu);
  saver_on = 1;  // the fetch thread rests: nothing it fetches is on screen but the usage bars
  usage_due = 0;
  pthread_cond_signal(&wake);
  for (int i = 0; i < npages; i++)
    if (pages[i].png) free(pages[i].rgb), pages[i].rgb = NULL;
  pthread_mutex_unlock(&mu);
  int own_font = !F_b30.a;
  if (own_font) face_load(&F_b30);

  uint32_t *cur = malloc(LW * LH * 4), *next = NULL, row[LW];
  for (int y = 0; cur && y < LH; y++) memcpy(cur + y * LW, fb.vis + (size_t)y * fb.f.line_length, LW * 4);  // fade from the page
  int shown = 0, fails = 0, frames = 0, stop = !cur, minute = -1;
  gauge_t gauge = usage_now();
  double hold = sv_hold(), until = 0, fade_s = 0, load_s = 0;
  while (!stop) {
    if (!next) {  // decode ahead, right after a picture went up
      if (sv_i >= sv_n && !sv_scan()) break;
      double t0 = now_s();
      next = sv_load(sv_name[sv_i++]);
      load_s += now_s() - t0;
      if (!next && ++fails >= 5) break;  // the card was pulled, most likely
      if (!next) continue;
      fails = 0;
    }
    while (!stop && now_s() < until) {
      stop = sv_touched(200) || sleep_due();
      int m = ck_minute();
      if (!stop && shown && m != minute) {
        ck_erase(cur), ck_draw(cur, minute = m);
        sv_rows(cur, CK_X, CK_Y, CK_W, CK_H);
        present_rect[0] = CK_X, present_rect[1] = CK_Y, present_rect[2] = CK_W, present_rect[3] = CK_H;
        present();
      }
      gauge_t g = usage_now();
      if (!stop && shown && memcmp(&g, &gauge, sizeof g)) {
        gauge = g;
        gb_erase(cur), gb_draw(cur, &gauge);
        sv_rows(cur, GB_X, GB_Y, GB_W, GB_H);
        present_rect[0] = GB_X, present_rect[1] = GB_Y, present_rect[2] = GB_W, present_rect[3] = GB_H;
        present();
      }
      sd_check(sd);
    }
    if (stop) break;
    ck_draw(next, minute = ck_minute());
    gauge = usage_now(), gb_draw(next, &gauge);
    double t0 = now_s(), t;
    while (!stop && (t = (now_s() - t0) / SV_FADE) < 1) {
      int a = (int)(255 * t * t * (3 - 2 * t));
      if (a > 0)
        for (int y = 0; y < LH; y++) {  // blend in cached memory, then one write per row
          sv_blend_row(row, cur + y * LW, next + y * LW, a);
          memcpy(fb.vis + (size_t)y * fb.f.line_length, row, sizeof row);
        }
      present();
      frames++;
      stop = sv_touched(0) || sleep_due();
    }
    fade_s += now_s() - t0;
    if (stop) break;
    sv_rows(next, 0, 0, LW, LH);
    present();
    free(cur), cur = next, next = NULL;
    shown++, until = now_s() + hold;
  }
  free(cur), free(next), free(sv_name), sv_name = NULL, sv_n = 0;
  if (own_font) free(F_b30.a), F_b30.a = NULL;
  logf_("photos: end, %d shown, fade %.0f fps, decode %.0f ms", shown, fade_s > 0 ? frames / fade_s : 0, shown ? load_s * 1000 / (shown + !!next) : 0);
  pthread_mutex_lock(&mu);
  saver_on = 0, kick = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&mu);
  return 1;
}
