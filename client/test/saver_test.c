// Host test of the photo screensaver (saver.c). Usage: saver_test SLIDES_DIR OUT_PREFIX
// cc -D_GNU_SOURCE -I. -Itest -fsanitize=address,undefined -o test/saver_test test/saver_test.c -lm -lpthread
#define main dash_main
#include "../dash.c"
#undef main
#include "fakefb.h"
static int tfd[2], fails;
static void emit(int type, int code, int value) {
  struct input_event e = {.type = type, .code = code, .value = value};
  write(tfd[1], &e, sizeof e);
}
static void check(const char *what, int ok) { printf("%-44s %s\n", what, ok ? "ok" : "FAIL"), fails += !ok; }
static double down_at, up_at;
static void *finger(void *a) {
  usleep(down_at * 1e6);
  emit(EV_ABS, ABS_MT_TRACKING_ID, 3), emit(EV_ABS, ABS_MT_POSITION_X, 749), emit(EV_ABS, ABS_MT_POSITION_Y, 45), emit(EV_SYN, SYN_REPORT, 0);
  usleep((up_at - down_at) * 1e6);
  emit(EV_ABS, ABS_MT_TRACKING_ID, -1), emit(EV_SYN, SYN_REPORT, 0);
  return a;
}
static double go(double d, double u, int *rc) {
  pthread_t th;
  down_at = d, up_at = u;
  pthread_create(&th, NULL, finger, NULL);
  double t0 = now_s();
  *rc = saver_run("/nonexistent");
  t0 = now_s() - t0;
  pthread_join(th, NULL);
  return t0;
}
int main(int argc, char **argv) {
  int rc, x, y;
  char name[256];
  pipe(tfd);
  fcntl(tfd[0], F_SETFL, O_NONBLOCK);
  ts.fd = tfd[0], ts.xmax = 1599, ts.ymax = 599;
  setup(1600, 600, 32, 0);
  // time of day
  const char *h = "HTTP/1.1 200 OK\r\nServer: x\r\nDate: Tue, 15 Dec 2026 20:04:30 GMT\r\nETag: a\r\n\r\n";
  check("clock unknown at first", ck_minute() == -1);
  snprintf(host, sizeof host, "x");
  clk_header((const uint8_t *)h, (const uint8_t *)h + strlen(h) - 4);
  check("Date header", clk_utc == 1797365070);
  check("no clock without the time zone", ck_minute() == -1);
  clk_tz = -360;
  check("local minute 14:04", ck_minute() == 14 * 60 + 4);
  // settings
  settings_q[0] = 0;
  check("default 5 min", saver_min() == 5);
  strcpy(settings_q, "&font=inter&saver=0&bright=45");
  check("off", saver_min() == 0);
  strcpy(settings_q, "&saver=15");
  check("15 min", saver_min() == 15);
  check("15 s a slide by default", sv_hold() == 15);
  strcpy(settings_q, "&saver=15&slide=300"), check("5 min a slide", sv_hold() == 300 && saver_min() == 15);
  // blend: exact ends and middle
  uint32_t p[LW], q[LW], o[LW];
  for (int i = 0; i < LW; i++) p[i] = 0xff000000, q[i] = 0xffffffff;
  sv_blend_row(o, p, q, 255), check("blend 255", o[0] == 0xffffffff && o[LW - 1] == 0xffffffff);
  sv_blend_row(o, p, q, 128), check("blend 128, alpha kept", (o[5] & 0xff) >= 127 && (o[5] & 0xff) <= 129 && o[5] >> 24 == 0xff);
  // nothing to show
  setenv("DASH_PHOTOS", "/nonexistent", 1);
  check("no folder: returns 0", saver_run("/nonexistent") == 0 && !saver_on);
  // the real slides
  setenv("DASH_PHOTOS", argv[1], 1), setenv("DASH_SAVER_HOLD", "1", 1);
  double t = go(7, 7.6, &rc);
  check("runs until the finger lifts", rc == 1 && t > 7.5 && t < 8.5);
  check("the touch is spent", touch_events(&x, &y) == 0 && !ts.down);
  check("fetching resumes", !saver_on && kick);
  snprintf(name, sizeof name, "%s.ppm", argv[2]), dump(name);
  t = go(0.5, 0.6, &rc), check("a touch in the first fade", rc == 1 && t < 1.5);
  clk_at -= 25, t = go(4, 4.1, &rc), check("minute change on screen", rc == 1);
  // every slide once per round, no repeat across rounds
  sv_name = malloc(SV_MAX * sizeof sv_name[0]);
  int n = sv_scan(), rep = 0, dup = 0;
  for (int k = 0; k < 200; k++) {
    char last[48];
    strcpy(last, sv_name[sv_n - 1]), sv_scan(), rep += !strcmp(last, sv_name[0]);
    for (int i = 0; i < sv_n && k < 3; i++) for (int j = 0; j < i; j++) dup += !strcmp(sv_name[i], sv_name[j]);
  }
  printf("%d slides\n", n), check("no repeats", !rep && !dup);
  free(sv_name), sv_name = NULL, sv_n = 0;
  // broken files
  system("rm -rf /tmp/svbad; mkdir /tmp/svbad; echo hi > /tmp/svbad/a.jpg; : > /tmp/svbad/b.jpg; cp test/out_32_rot0.png /tmp/svbad/c.jpg; echo x > /tmp/svbad/d.jpg.new");
  char cmd[400];
  snprintf(cmd, sizeof cmd, "f=$(ls '%s' | head -1); head -c 60000 '%s'/$f > /tmp/svbad/e.jpg", argv[1], argv[1]), system(cmd);
  setenv("DASH_PHOTOS", "/tmp/svbad", 1);
  t = go(3, 3.1, &rc), check("broken files: no crash, no hang", rc == 1 && t < 5);
  system("rm -rf /tmp/svbad");
  printf("%d failures\n", fails);
  return fails != 0;
}
