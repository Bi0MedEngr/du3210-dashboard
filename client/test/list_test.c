// Host test of the Music page list: touch event decoding, list.txt + tiles from a Worker,
// and list_paint into a fake framebuffer. Usage: list_test http://host KEY OUT_PREFIX
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"

static int tfd[2];
static void emit(int type, int code, int value) {
  struct input_event e = {.type = type, .code = code, .value = value};
  write(tfd[1], &e, sizeof e);
}
static void at(int x, int y) { emit(EV_ABS, ABS_MT_POSITION_X, x), emit(EV_ABS, ABS_MT_POSITION_Y, y), emit(EV_SYN, SYN_REPORT, 0); }
static int check(const char *what, int got, int want) {
  printf("%-28s %s (got %d, want %d)\n", what, got == want ? "ok  " : "FAIL", got, want);
  return got != want;
}

int main(int argc, char **argv) {
  int fails = 0, x, y;
  // touch: logical 1600x600 = raw 0..1599 / 0..599
  pipe(tfd);
  fcntl(tfd[0], F_SETFL, O_NONBLOCK);
  ts.fd = tfd[0], ts.xmin = 0, ts.xmax = 1599, ts.ymin = 0, ts.ymax = 599;
  emit(EV_ABS, ABS_MT_TRACKING_ID, 7), at(1300, 400);
  fails += check("down", touch_events(&x, &y), TOUCH_DOWN | TOUCH_MOVE);
  fails += check("down y", y, 400);
  at(1300, 380), at(1300, 350);
  fails += check("move", touch_events(&x, &y), TOUCH_MOVE);
  fails += check("move y", y, 350);
  emit(EV_ABS, ABS_MT_TRACKING_ID, -1), emit(EV_SYN, SYN_REPORT, 0);
  fails += check("up", touch_events(&x, &y), TOUCH_UP);
  fails += check("nothing pending", touch_events(&x, &y), 0);
  emit(EV_KEY, BTN_TOUCH, 1), at(500, 100), emit(EV_KEY, BTN_TOUCH, 0), emit(EV_SYN, SYN_REPORT, 0);
  fails += check("quick tap (BTN_TOUCH)", touch_events(&x, &y), TOUCH_DOWN | TOUCH_MOVE | TOUCH_UP);
  fails += check("tap x", x, 500);
  for (int i = 0; i < 40; i++) at(1300, 300 + i);  // more than one read() worth
  emit(EV_ABS, ABS_MT_TRACKING_ID, 9), emit(EV_SYN, SYN_REPORT, 0);
  fails += check("long batch drained", touch_events(&x, &y) & TOUCH_DOWN, TOUCH_DOWN);
  fails += check("long batch last y (±1)", abs(y - 339) <= 1, 1);
  ts.down = 0;

  if (argc < 4 || parse_url(argv[1])) return printf("%d failures (no Worker test)\n", fails), fails != 0;
  snprintf(key_q, sizeof key_q, "&key=%s", argv[2]);
  snprintf(settings_q, sizeof settings_q, "&font=inter");
  list_fetch(0);
  printf("list %s n=%d cur=%d box %d,%d %dx%d row %d per %d\n", lst.id, lst.n, lst.cur, lst.x, lst.y, lst.w, lst.h, lst.rowh, lst.per);
  fails += check("list has rows", lst.n > 0, 1);
  if (!lst.n) return 1;
  fetch_page("music");
  page_t *pg = page_slot("music");
  int pos = lst.cur > 0 ? lst.cur * lst.rowh - lst.h / 3 : 0, th = lst.rowh * lst.per;
  lst.lo = pos / th, lst.hi = (pos + lst.h) / th;
  for (int t; (t = list_missing_tile()) >= 0;) list_tile_fetch(t);
  fails += check("tiles in view loaded", list_has_tile(lst.lo) && list_has_tile(lst.hi), 1);
  setup(1600, 600, 32, 0);
  blit_rgb(pg->rgb, pg->w, pg->h);
  list_paint(pos);
  char name[256];
  snprintf(name, sizeof name, "%s_playing.ppm", argv[3]);
  dump(name);
  // straddling a tile edge, with the next tile missing (drawn as the card colour)
  list_drop_tiles();
  lst.lo = lst.hi = 1;
  list_tile_fetch(1);
  blit_rgb(pg->rgb, pg->w, pg->h);
  list_paint(2 * th - 200);
  snprintf(name, sizeof name, "%s_edge.ppm", argv[3]);
  dump(name);
  // eviction keeps LTILES
  for (int t = 0; t < LTILES + 3; t++) lst.lo = lst.hi = t, list_tile_fetch(t);
  int k = 0;
  for (int i = 0; i < LTILES; i++) k += lst.tl[i].rgb != NULL;
  fails += check("tile cache bounded", k, LTILES);
  // player: np line parsed, digits fetched, bar + clock drawn over the np=1 page
  fails += check("np parsed", lst.np_dur > 0 && lst.bw > 0 && *lst.digits_path, 1);
  digits_fetch();
  fails += check("digits sprite", lst.digits != NULL && lst.dw > 100, 1);
  blit_rgb(pg->rgb, pg->w, pg->h);
  list_paint(pos);
  np_paint(pg, 125000 < lst.np_dur ? 125000 : lst.np_dur / 2);
  snprintf(name, sizeof name, "%s_np.ppm", argv[3]);
  dump(name);
  fails += check("pick path from list.txt", !strncmp(lst.pick, "/spotify/act?do=pick&pl=", 24), 1);
  // switching to playlists blanks the list until its own list.txt arrives
  list_switch(1);
  fails += check("switch blanks list", lst.n, 0);
  list_fetch(0);  // playlists (needs the playlist scopes; else "list none scope")
  printf("playlists: n=%d cur=%d id=%s pick=%s\n", lst.n, lst.cur, lst.id, lst.pick);
  // brightness setting -> software dim when there is no /dev/disp (as on this Mac)
  snprintf(settings_q, sizeof settings_q, "&font=inter&bright=20");
  backlight();
  fails += check("no backlight: picture dimmed", sw_dim, 64 + 192 * 20 / 100);
  sw_dim = 256;
  // launch pad: a helper on 127.0.0.1:8765 (launchpad.py with a test config: ok=true, bad=false)
  snprintf(launch_host, sizeof launch_host, "127.0.0.1"), snprintf(launch_port, sizeof launch_port, "8765");
  snprintf(pending_launch, sizeof pending_launch, "ok"), launch_send();
  fails += check("launch ok -> green", lp.state, 2);
  snprintf(pending_launch, sizeof pending_launch, "bad"), launch_send();
  fails += check("launch failing -> red", lp.state, 3);
  printf("%d failures\n", fails);
  return fails != 0;
}
