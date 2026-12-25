// Host test of the looks (skin.c): a choice button recolored on the mirror must match the page
// the Worker draws for that choice, in every look; and the pieces the mirror draws itself.
// cc -D_GNU_SOURCE -I. -Itest -fsanitize=address,undefined -o test/skin_test test/skin_test.c space3d.c viz.c glow.c orbit.c moon.c -lm -lpthread
// Usage: skin_test HOST PORT OUT_PREFIX [LOOK]   (e.g. localhost 8799, from `npx wrangler dev`)
// With a look's number only its buttons are tested, so several can run side by side; -1: all but those.
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
static int fails;
static void check(const char *what, int ok) { printf("%-56s %s\n", what, ok ? "ok" : "FAIL"), fails += !ok; }
static uint8_t *page_of(const char *name, const char *q) {
  char path[256];
  size_t n;
  int w, h, c;
  snprintf(path, sizeof path, "/?page=%s&wifi=1&games=1&photos=1&space=1&looks=1&glow=1%s", name, q);
  uint8_t *png = http_get(path, &n), *rgb = png ? stbi_load_from_memory(png, (int)n, &w, &h, &c, 3) : NULL;
  free(png);
  return rgb;
}
static double diff(const uint8_t *a, const uint8_t *b, int *worst) {  // mean, and the worst channel
  double s = 0;
  *worst = 0;
  for (int i = 0; i < LW * LH * 3; i++) {
    int d = abs(a[i] - b[i]);
    s += d;
    if (d > *worst) *worst = d;
  }
  return s / (LW * LH * 3);
}
static void sync_case(const char *font, const char *name, const char *key, const char *from, const char *to) {
  char q[96], what[96];
  snprintf(q, sizeof q, "&skin=%s&%s=%s", font, key, from);
  page_t p = {.w = LW, .h = LH};
  snprintf(p.name, sizeof p.name, "%s", name);
  p.rgb = page_of(name, q);
  uint8_t *was = malloc(LW * LH * 3), *goal;
  int w0, w1;
  memcpy(was, p.rgb, LW * LH * 3);
  snprintf(settings_q, sizeof settings_q, "%s", q);
  int none = settings_sync(&p);
  snprintf(settings_q, sizeof settings_q, "&skin=%s&%s=%s", font, key, to);
  goal = page_of(name, settings_q);
  int n = settings_sync(&p);
  double before = diff(was, goal, &w0), after = diff(p.rgb, goal, &w1);
  int off = 0;  // more than a shade apart: only a few pixels on the round edges may be
  for (int i = 0; i < LW * LH * 3; i++) off += abs(p.rgb[i] - goal[i]) > 45;
  snprintf(what, sizeof what, "%s %s: %s to %s", font, key, from, to);
  printf("  %d and %d buttons, mean %.4f -> %.4f, worst %d -> %d (%d)\n", none, n, before, after, w0, w1, off);
  check(what, none == 0 && n == 2 && after < before / 250 && w1 < 80 && off < 100);
  free(was), free(goal), free(p.rgb);
}
// In a look that glows the buttons change on a page that has its glow already.
static void lit_case(const char *font, const char *name, const char *key, const char *from, const char *to) {
  char q[2][96], path[2][256], what[96];
  page_t p[2];
  for (int i = 0; i < 2; i++) {
    int c;
    snprintf(q[i], sizeof q[i], "&skin=%s&%s=%s", font, key, i ? to : from);
    snprintf(path[i], sizeof path[i], "/?page=%s&wifi=1&games=1&photos=1&space=1&looks=1&glow=1%s", name, q[i]);
    memset(&p[i], 0, sizeof p[i]), snprintf(p[i].name, sizeof p[i].name, "%s", name);
    p[i].png = http_get(path[i], &p[i].pnglen), p[i].rgb = stbi_load_from_memory(p[i].png, (int)p[i].pnglen, &p[i].w, &p[i].h, &c, 3);
    snprintf(settings_q, sizeof settings_q, "%s", q[i]);
    p[i].look = skin_in(q[i]), page_light(&p[i]);
  }
  int w0, w1, none = settings_sync(&p[1]), n = settings_sync(&p[0]);
  double before, after = diff(p[0].rgb, p[1].rgb, &w1);
  snprintf(settings_q, sizeof settings_q, "%s", q[0]);
  int back = settings_sync(&p[0]);
  before = diff(p[0].rgb, p[1].rgb, &w0);
  snprintf(what, sizeof what, "%s %s: %s to %s and back, with its glow", font, key, from, to);
  printf("  %d, %d and %d buttons, mean %.4f and %.4f, worst %d and %d\n", none, n, back, after, before, w1, w0);
  check(what, p[0].lit && p[1].lit && none == 0 && n == 2 && back == 2 && after < 0.03 && before > 1);
  for (int i = 0; i < 2; i++) free(p[i].png), free(p[i].rgb);
}
// The font list: its rows and place, the picked one, and that it changes looks with its page.
static void fonts_case(const char *out) {
  char f[256];
  check("font list in the layout", fl.n > 10 && !strcmp(fl.id[0], "inter") && fl.w > 300 && fl.x + fl.w <= LW && fl.y + fl.h <= LH);
  int n = fl.n, w = fl.w;
  static const char *const BADL[] = {"", "1 2 3", "0 0 5000 100 76 a", "-1 0 400 300 76 a", "0 500 400 300 76 a", "0 0 400 300 0 a"};
  for (int i = 0; i < 6; i++) fonts_layout(BADL[i]);
  check("bad lines change nothing", fl.n == n && fl.w == w);
  static const struct { const char *q; int row; } P[] = {{"", 0}, {"&font=inter", 0}, {"&font=dejavu&bright=45", 1}, {"&bright=45&font=neon", 12}, {"&font=neon&skin=lcars", -1}, {"&skin=lcars&font=comic", 6}, {"&font=comic&skin=standard", 6}, {"&font=dejav", 0}, {"&font=interx", 0}};
  int ok = 1, homes = 1;
  for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) {
    snprintf(settings_q, sizeof settings_q, "%s", P[i].q);
    int h = fonts_home();
    ok &= fonts_picked() == P[i].row, homes &= h >= 0 && h <= fl.n * fl.rowh - fl.h && (P[i].row < 0 || (P[i].row * fl.rowh >= h && (P[i].row + 1) * fl.rowh <= h + fl.h));
  }
  check("the picked font", ok), check("opens with the picked font in view", homes);
  static const char *const Q[] = {"&font=gothic&skin=standard", "&font=gothic&skin=lcars", "&font=gothic&skin=tron", "&font=gothic&skin=pipboy", "&font=gothic&skin=winamp", "&font=gothic&skin=win31", "&font=gothic&skin=cyber", "&font=gothic&skin=standard"};
  page_t p = {.w = LW, .h = LH};
  for (int i = 0; i < (int)(sizeof Q / sizeof *Q); i++) {
    snprintf(settings_q, sizeof settings_q, "%s", Q[i]);
    const void *was = fl.of;
    int due = fonts_due();
    fonts_fetch();
    int waits = fl.of == was && fl.next && !fonts_due();
    if (i) fonts_paint(&p, 0), waits &= fl.of == was;  // the old page is still up
    free(p.rgb), p.rgb = page_of("settings", Q[i]), p.look = skin_in(Q[i]);
    blit_rgb(p.rgb, LW, LH), fonts_paint(&p, fonts_home());
    snprintf(f, sizeof f, "%slooks%d.ppm", out, i), dump(f);
    check(i ? "in another look, once its page is there" : "in the standard look", due && waits && fl.of == skin_in(Q[i]) && fl.img);
  }
  const skin_t *last = skin_in(Q[sizeof Q / sizeof *Q - 2]);
  snprintf(settings_q, sizeof settings_q, "%s", Q[sizeof Q / sizeof *Q - 2]);
  int due = fonts_due();
  p.look = last, fonts_paint(&p, fl.n * fl.rowh - fl.h);
  check("and back without a fetch", !due && fl.of == last);
  fonts_paint(&p, 1 << 20), fonts_paint(&p, 0);
  free(p.rgb);
}
int main(int argc, char **argv) {
  if (argc < 4) return 2;
  snprintf(host, sizeof host, "%s", argv[1]), snprintf(port, sizeof port, "%s", argv[2]);
  setup(1600, 600, 32, 0);
  load_layout();
  static const char *const F[] = {"standard", "lcars", "tron", "pipboy", "winamp", "win31", "cyber"};
  check("every look is tested", sizeof F / sizeof *F == sizeof SKIN / sizeof *SKIN);
  int only = argc > 4 ? atoi(argv[4]) : -2;
  for (int i = 0; i < (int)(sizeof F / sizeof *F); i++) {
    if (only != -2 && only != i) continue;
    check("in the same order", !strcmp(F[i], SKIN[i].font));
    sync_case(F[i], "settings", "bright", "70", "0");
    sync_case(F[i], "photos", "saver", "5", "15");
    sync_case(F[i], "photos", "slide", "15", "300");
    char q[32];
    snprintf(q, sizeof q, "&skin=%s", F[i]);
    if (!strcmp(F[i], "cyber")) sync_case(F[i], "settings", "glitch", "60", "0"), lit_case(F[i], "settings", "glitch", "15", "300");
    if (skin_in(q)->glow) lit_case(F[i], "settings", "bright", "70", "0"), lit_case(F[i], "photos", "saver", "5", "15");
  }
  if (only >= 0) return printf(fails ? "%d FAILED\n" : "all ok\n", fails), fails != 0;
  int cards = 0;
  for (int i = 0; i < (int)(sizeof SKIN / sizeof *SKIN); i++) {  // every look can be picked with a finger
    char want_[40];
    snprintf(want_, sizeof want_, "set:skin=%s", SKIN[i].font);
    for (int k = 0; k < ntaps; k++) cards += !strcmp(taps[k].page, want_) && tap_on(taps[k].x + taps[k].w / 2, taps[k].y + taps[k].h / 2, "settings") == taps[k].page;
  }
  check("a card to tap for every look", cards == sizeof SKIN / sizeof *SKIN);
  check("the look goes by the whole name", skin_in("&bright=70&skin=lcars") == &SKIN[1] && skin_in("&skin=lcars&spview=2") == &SKIN[1] &&
        skin_in("&skin=tron") == &SKIN[2] && skin_in("&skin=lcarsx") == SKIN && skin_in("&skin=lcar") == SKIN && skin_in("&skin=standard") == SKIN && skin_in("") == SKIN && skin_in("&skin=") == SKIN);
  check("a font picked after a look wins", skin_in("&font=comic&skin=lcars") == &SKIN[1] && skin_in("&skin=lcars&font=comic") == SKIN);
  fonts_case(argv[3]);
  face_load(&F_r20), face_load(&F_r24), face_load(&F_b24), face_load(&F_b30), face_load(&F_b40), face_load(&F_b76);
  check("switching loads the other letters, once", skin_use(&SKIN[1]) && F_b24.d == &ui_lb24_def && F_b24.a && !skin_use(&SKIN[1]));
  check("capitals, but names as typed", text_w(&F_b24, "abc") == text_w(&F_b24, "ABC") && (as_typed = 1) && text_w(&F_b24, "iiii") != text_w(&F_b24, "WWWW") && !(as_typed = 0));
  check("and back", skin_use(SKIN) && F_b24.d == &ui_b24_def && F_b24.a && !all_caps);
  // the Wi-Fi screen in each look
  static const wnet_t N[5] = {{"Starfleet Guest", 15, -48, SEC_PSK, 1, 1}, {"HoloDeck-3", 10, -61, SEC_PSK, 1, 0}, {"ten forward", 11, -70, SEC_OPEN, 0, 0}, {"SickBay 5G", 10, -78, SEC_PSK, 0, 0}, {"Corporate", 9, -66, SEC_NO, 0, 0}};
  memcpy(wf.net, N, sizeof N), wf.nn = 5, snprintf(wf.cur, sizeof wf.cur, "Starfleet Guest"), snprintf(wf.ip, sizeof wf.ip, "192.168.1.50"), wf.open = 1;
  int x, y, w, h;
  char f[256];
  for (int l = 1; l < (int)(sizeof SKIN / sizeof *SKIN); l++) {
  snprintf(f, sizeof f, "&skin=%s", SKIN[l].font);
  uint8_t *bg = page_of("wifi", f);
  skin_use(&SKIN[l]);
  for (int k = 0; k < 4; k++) {
    if (k == 0) wf.mode = WS_LIST, wf.press = -1;
    if (k == 1) wf.mode = WS_KEYS, snprintf(wf.ssid, sizeof wf.ssid, "HoloDeck-3"), wf.ssid_len = 10, wf.sec = SEC_PSK, snprintf(wf.pass, sizeof wf.pass, "Tea-EarlGrey"), wf.show = 1, wf.press = T_KEY + 'h';
    if (k == 2) wf.mode = WS_FAIL, snprintf(wf.why, sizeof wf.why, "The password was not accepted.");
    if (k == 3) wf.mode = WS_JOIN;
    wifi_render(bg, LW, LH, 1, 0, 1, &x, &y, &w, &h);
    blit_rgb(wcv, LW, LH), snprintf(f, sizeof f, "%s%s_wifi%d.ppm", argv[3], SKIN[l].font, k), dump(f);
  }
  free(bg);
  }
  check("Wi-Fi screen drawn", 1);
  printf(fails ? "%d FAILED\n" : "all ok\n", fails);
  return fails != 0;
}
