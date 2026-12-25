// The Cyberpunk look's glitch: now and then the picture tears for a little under a second. Bands of it
// jump sideways, red and cyan come apart, a few blocks land in the wrong place. Part of dash.c.
// Setting glitch=SECONDS: the average time between two (0 never); see GLITCH in dashboard.mjs.
static int glitch_in(const char *q) {  // seconds, 0 = off or another look; settings_q: call with mu held
  if (strcmp(skin_in(q)->font, "cyber")) return 0;
  const char *p = strstr(q, "&glitch=");
  int s = p ? atoi(p + 8) : 60;
  return s <= 0 ? 0 : s < 3 ? 3 : s > 86400 ? 86400 : s;
}

static uint32_t gl_seed = 1;
static int gl_rnd(int n) {  // 0..n-1
  gl_seed ^= gl_seed << 13, gl_seed ^= gl_seed >> 17, gl_seed ^= gl_seed << 5;
  return (int)(gl_seed % (uint32_t)n);
}
static double gl_next;
static int gl_every;
static int glitch_due(int every, double t) {  // evenly spread over half to one and a half times the average
  if (every != gl_every) {
    if (!gl_every) gl_seed = (uint32_t)(t * 1000) | 1;
    gl_every = every, gl_next = t + every * (0.5 + gl_rnd(1000) / 1000.0);
  }
  if (!every || t < gl_next) return 0;
  gl_next = t + every * (0.5 + gl_rnd(1000) / 1000.0);
  return 1;
}

static uint32_t *gl_row(int y) { return (uint32_t *)(fb.vis + (size_t)y * fb.f.line_length); }
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
static void gl_read(uint32_t *d, const uint32_t *s, int n) {  // out of the framebuffer: not cached, so in big pieces
#ifdef __ARM_NEON
  for (; n >= 16; n -= 16, s += 16, d += 16) {
    uint32x4x4_t v = vld1q_u32_x4(s);
    vst1q_u32_x4(d, v);
  }
#endif
  memcpy(d, s, (size_t)n * 4);
}
static uint8_t gl_dirty[LH];  // rows that aren't as they were
#define GL_PAD 320  // more than any move and split together
static void glitch_band(const uint32_t *snap, int y0, int h, int dx, int split) {  // rows moved by dx, red and blue split apart
  uint32_t rm = 0xffu << fb.v.red.offset, bm = 0xffu << fb.v.blue.offset, buf[LW + 2 * GL_PAD], line[LW];
  for (int y = y0 < 0 ? 0 : y0; y < y0 + h && y < LH; y++) {
    const uint32_t *s = snap + (size_t)y * LW, *a = buf + GL_PAD - dx, *r = a - split, *b = a + split;
    memcpy(buf + GL_PAD, s, LW * 4), memcpy(buf, s + LW - GL_PAD, GL_PAD * 4), memcpy(buf + GL_PAD + LW, s, GL_PAD * 4);  // it goes round
    gl_dirty[y] = 1;
    if (!split) { memcpy(gl_row(y), a, LW * 4); continue; }
    int x = 0;
#ifdef __ARM_NEON
    uint32x4_t R = vdupq_n_u32(rm), B = vdupq_n_u32(bm);
    for (; x + 4 <= LW; x += 4) vst1q_u32(line + x, vbslq_u32(R, vld1q_u32(r + x), vbslq_u32(B, vld1q_u32(b + x), vld1q_u32(a + x))));
#endif
    for (; x < LW; x++) line[x] = (a[x] & ~(rm | bm)) | (r[x] & rm) | (b[x] & bm);
    memcpy(gl_row(y), line, sizeof line);
  }
}
static void glitch_block(const uint32_t *snap) {  // a piece from elsewhere, or a flat bar in one of the look's colors
  int w = 30 + gl_rnd(260), h = 4 + gl_rnd(44), x = gl_rnd(LW - w), y = gl_rnd(LH - h), kind = gl_rnd(5);
  uint32_t col = kind == 0 ? pack(252, 238, 10) : kind == 1 ? pack(94, 246, 255) : pack(255, 59, 83);
  if (kind < 3) h = 2 + h / 5;
  int sx = gl_rnd(LW - w), sy = gl_rnd(LH - h);
  for (int j = 0; j < h; j++) {
    uint32_t *d = gl_row(y + j) + x;
    gl_dirty[y + j] = 1;
    if (kind < 3) for (int i = 0; i < w; i++) d[i] = col;
    else memcpy(d, snap + (size_t)(sy + j) * LW + sx, (size_t)w * 4);
  }
}
static void glitch_undo(const uint32_t *snap) {
  for (int y = 0; y < LH; y++) if (gl_dirty[y]) memcpy(gl_row(y), snap + (size_t)y * LW, LW * 4), gl_dirty[y] = 0;
}
static void glitch_show(int *was0, int *was1) {  // the rows changed now, and those put back
  int y0 = LH, y1 = 0;
  for (int y = 0; y < LH; y++) if (gl_dirty[y]) y0 = y < y0 ? y : y0, y1 = y + 1;
  int a = y0 < *was0 ? y0 : *was0, b = y1 > *was1 ? y1 : *was1;
  *was0 = y0, *was1 = y1;
  if (b <= a) return;
  present_rect[0] = 0, present_rect[1] = a, present_rect[2] = LW, present_rect[3] = b - a;
  present();
}
// The whole thing, start to end; the picture is as before afterwards. A touch ends it, and still counts.
static int glitch_run(void) {
  if (fb.rot || fb.v.bits_per_pixel != 32 || fb.v.xres != LW || fb.v.yres != LH) return 0;
  uint32_t *snap = malloc((size_t)LW * LH * 4);  // 3.8 MB, only meanwhile
  if (!snap) return 0;
  double t0 = now_s();
  for (int y = 0; y < LH; y++) gl_read(snap + (size_t)y * LW, gl_row(y), LW);
  double t1 = now_s(), work = 0;
  int frames = 7 + gl_rnd(6), calm = 2 + gl_rnd(frames - 4), touched = 0, n = 0, was0 = LH, was1 = 0;  // calm: one clean moment inside
  for (; n < frames && !touched; n++) {
    double a = now_s();
    int strong = n < 2 || n == calm + 1;
    if (!strong) glitch_undo(snap);
    if (n != calm) {
      if (strong) glitch_band(snap, 0, LH, gl_rnd(13) - 6, 4 + gl_rnd(9));
      for (int k = 3 + gl_rnd(strong ? 7 : 4); k > 0; k--) {
        int far = gl_rnd(3) ? 60 : 260;
        glitch_band(snap, gl_rnd(LH), 3 + gl_rnd(gl_rnd(4) ? 26 : 90), gl_rnd(2 * far) - far, gl_rnd(3) ? 3 + gl_rnd(16) : 0);
      }
      for (int k = gl_rnd(strong ? 7 : 4); k > 0; k--) glitch_block(snap);
    }
    glitch_show(&was0, &was1);
#ifdef GLITCH_TEST
    GLITCH_TEST(n);
#endif
    work += now_s() - a;
    touched = touch_poll(n == calm ? 90 : 20 + gl_rnd(45));
  }
  glitch_undo(snap);
  glitch_show(&was0, &was1);
  free(snap);
  logf_("glitch: %d frames in %.0f ms (copy %.0f, each %.0f)%s", n, (now_s() - t0) * 1000, (t1 - t0) * 1000, work * 1000 / n, touched ? ", touched" : "");
  return 1;
}
