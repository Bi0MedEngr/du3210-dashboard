// Host test of the Space page (space.c, space3d.c) against a Worker. Needs an ARM Mac (NEON).
// cc -D_GNU_SOURCE -I. -Itest -fsanitize=address,undefined -o test/space_test test/space_test.c space3d.c viz.c glow.c orbit.c moon.c -lm -lpthread
// Usage: [SKIN=lcars] space_test HOST PORT PAGE.png OUT_PREFIX     (e.g. localhost 8799, from `npx wrangler dev`)
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
static int fails;
static void check(const char *what, int ok) { printf("%-46s %s\n", what, ok ? "ok" : "FAIL"), fails += !ok; }
static int tap(int x, int y) { space_touch(TOUCH_DOWN, x, y); return space_touch(TOUCH_UP, x, y); }
static int chip(int v) { return tap(SPX + sp_chip_x(v) + 60, SPY + SP_CHIP_Y + 20); }
static void play(double s) { for (int i = 0; i < s * 20; i++) sc.last = now_s() - 0.05, sc.t0 -= 0.05, sc.view_at -= 0.05, space_frame(); }
static void shot(const char *pre, const char *n, const uint8_t *page) {
  char f[256];
  snprintf(f, sizeof f, "%s%s.ppm", pre, n);
  if (page) blit_rgb(page, LW, LH), space_bg(page, LW, LH), sc.last = now_s() - 0.05, space_frame(), space_paint(1);
  dump(f);
}
int main(int argc, char **argv) {
  if (argc < 5) return 2;
  snprintf(host, sizeof host, "%s", argv[1]), snprintf(port, sizeof port, "%s", argv[2]);
  setup(1600, 600, 32, 0);
  if (getenv("SKIN")) snprintf(settings_q, sizeof settings_q, "&skin=%s", getenv("SKIN")), skin_use(skin_in(settings_q));
  FILE *f = fopen(argv[3], "rb");
  static uint8_t png[1 << 20];
  int w, h, c;
  uint8_t *page = stbi_load_from_memory(png, (int)fread(png, 1, sizeof png, f), &w, &h, &c, 3);
  fclose(f);
  // Sun over the prime meridian around noon UTC, on the equator at an equinox, 23.4 S at the solstice
  double la, lo;
  sp_subsolar(1797854400, &la, &lo);  // 2026-12-21 12:00 UTC
  check("subsolar point at the solstice", fabs(la + 23.43) < 0.05 && fabs(lo) < 1.5);
  sp_subsolar(1774017960, &la, &lo);  // 2026-03-20 14:46 UTC, the equinox
  check("subsolar point at the equinox", fabs(la) < 0.03 && fabs(lo + 39.6) < 1.5);
  int qk;
  double ph = moon_phase(1797854400, &qk);
  check("full Moon 2026-12-24 01:28 UTC (US Naval Observatory)", qk == 2 && floor(ph / 60) * 60 == 1798075680);
  moon_t mo;
  moon_at(ph, &mo);
  check("that one is lit all over, 356,700 km away", mo.lit > 0.995 && fabs(mo.km - 356740) < 100 && fabs(mo.angle - 180) < 0.01);
  space_frame();  // nothing fetched yet: must draw anyway
  check("a frame before any data", sc.drawn);
  clk_utc = getenv("NOW") ? atoll(getenv("NOW")) : time(NULL), clk_at = now_s();
  double t = now_s();
  int order[8], n1 = 0;
  for (int k; n1 < 8 && (k = space_step(t)); n1++) order[n1] = k, space_fetch(k);
  check("fetches the weather, Earth, Sun, aurora, then the rest", n1 == 5 && order[0] == SF_WX && order[1] == SF_EARTH && order[2] == SF_SUN && order[3] == SF_AURORA && order[4] == SF_SKY);
  check("weather in range", si.wx.speed > 150 && si.wx.speed < 2000 && si.wxgen == 1);
  check("Earth, Sun, aurora, sky arrived", si.earth && si.sun.oct && si.rays && si.nrays > 500 && si.sky);
  clk_tz = -360;
  space_bg(page, LW, LH), space_frame();
  check("adopted by the main thread", sc.earth && sc.sun.oct && sc.rays && !si.earth && !si.rays && sk.have);
  check("orbit, launches, showers, eclipses", sk.k.has_orb && sk.k.nl > 0 && sk.k.ns == 5 && sk.k.ne == 5 && sk.k.pass_ok);
  double b = sp_standoff();
  check("magnetopause 5-15 Earth radii", b >= 5 && b <= 15);
  play(4), shot(argv[4], "0", page);
  tap(700, 200);
  check("a tap on the scene changes nothing", sc.view == V_OVER);
  sc.touched = -1e9, sc.view_at = now_s() - 3600, play(2);
  check("an hour later: still the same view", sc.view == V_OVER);
  for (int v = 1; v < NVIEW; v++) {
    int r = chip(v);
    check(SP_VIEW[v], sc.view == v && r == 1);
    space_frame();  // tells the fetch thread what's on screen
    for (int k; (k = space_step(now_s()));) space_fetch(k);
    char nm[8];
    snprintf(nm, sizeof nm, "%d", v), play(v == V_ECLIPSE ? 11.5 : 6), shot(argv[4], nm, page);
    if (sky_count(v) > 1) {
      int want = v == V_ECLIPSE ? 1 : 2;
      tap(1400, pan_top(v) + want * PAN_ROWH + 20);
      check("  a row in its list", sk.pick[v] == want);
      snprintf(nm, sizeof nm, "%db", v), play(v == V_ECLIPSE ? 9 : 5), shot(argv[4], nm, page);
      space_touch(TOUCH_DOWN, 1400, pan_top(v) + 20), space_touch(TOUCH_UP, 1400, pan_top(v) + 90);
      check("  sliding off a row picks nothing", sk.pick[v] == want);
    }
  }
  check("places and the Moon came when wanted", sk.places && sk.nnames > 200 && sc.moon);
  sky_t again = sk.k;
  sky_adopt(&again);
  check("new data keeps the picked eclipse", sk.pick[V_ECLIPSE] == 1);
  sc.last = 0, space_frame();
  check("opening the page again: the view picked last", sc.view == V_ECLIPSE && strstr(settings_q, "&spview=6"));
  check("back to a view with the page's panel: redraw it", chip(V_AURORA) == 2 && sc.view == V_AURORA);
  space_view(0, now_s()), space_touch(TOUCH_DOWN, 700, 200), space_touch(TOUCH_MOVE, 850, 260);
  check("a drag turns the view, not a tap", fabs(sc.yaw) > 0.5 && space_touch(TOUCH_UP, 850, 260) && sc.view == 0);
  play(4), shot(argv[4], "d", page);
  sc.touched = now_s() - 60, play(12);
  check("the drag drifts back", fabs(sc.yaw) < 0.01);
  check("touches on the rail, the cog and the panel are left alone", !tap(100, 300) && !tap(1550, 40) && !tap(1400, 420));
  space_view(V_LAUNCH, now_s());
  check("the cog, over the launch panel", !tap(1550, 40));
  sky_launch_t *l = &sk.k.l[sk.pick[V_LAUNCH] = 0];
  double u = sky_utc();
  l->exact = 1, l->t = u + 4000, play(3), shot(argv[4], "L1", page);
  l->t = u - 20, play(6), shot(argv[4], "L2", page);
  l->phase = 1, play(5), shot(argv[4], "L3", page);
  l->phase = 2, snprintf(l->state, sizeof l->state, "Launched"), play(3), shot(argv[4], "L4", page);
  check("launch: before, at, during, after", 1);
  sky_t none;
  char bad1[] = "nonsense|1|2\niss|short|lines\nlaunch|x\neclipse|1|total\nshower||||||||||||||||||||||||||\n";
  check("junk is refused", !sky_parse(bad1, &none) || (none.nl == 0 && none.ne == 0 && !none.has_orb));
  sk.k = none;
  for (int v = V_OWN; v < NVIEW; v++) space_view(v, now_s()), sk.pick[v] = 0, play(1);
  check("no data: every view still draws", sc.drawn), shot(argv[4], "none", page);
  sky_adopt(&again);
  for (int i = 0; i < 300; i++) {  // any camera a finger can reach
    space_touch(TOUCH_DOWN, 700, 300), space_touch(TOUCH_MOVE, 220 + rand() % 1040, 20 + rand() % 560), space_touch(TOUCH_UP, 700, 300);
    if (i % 7 == 0) space_view(rand() % NVIEW, now_s());
    if (i % 11 == 0) sk.pick[sc.view] = sky_count(sc.view) ? rand() % sky_count(sc.view) : 0;
    if (i % 13 == 0) clk_utc += 4000 * (rand() % 20);
    if (i % 50 == 0) sp_world(clk_utc + i * 3600.0, &(sp_wx_t){300 + i * 4, i % 60, i % 40 - 20, 9, 1e-9f * i}), sc.world_at = now_s();
    sc.last = now_s() - 0.2, space_frame();
  }
  check("300 random cameras, winds, times and picks", 1);
  int n, pk;
  char bad_json[] = "{\"coordinates\": [[0, -90, 1], [0, -8";
  check("a cut-off aurora grid is refused", !sp_aurora_parse(bad_json, sizeof bad_json - 1, &n, &pk));
  check("so is an empty one", !sp_aurora_parse("", 0, &n, &pk));
  space_free();
  check("freed, and wanted again", !sc.buf && !si.have_earth && space_step(now_s()) == SF_EARTH);
  space_view(V_ISS, now_s()), space_frame();
  check("draws again after that", sc.drawn && sc.buf);
  space_free(), stbi_image_free(page);
  printf(fails ? "%d FAILED\n" : "all ok\n", fails);
  return fails != 0;
}
