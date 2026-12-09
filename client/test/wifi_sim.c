// Host check of the Wi-Fi screen (wifi.c): renders each view to PNG and drives the
// keyboard and the join through a fake wpa_cli (test/fake_wpa_cli, put on PATH as wpa_cli).
// cc -D_GNU_SOURCE -DWIFI_SIM -I. -o test/wifi_sim test/wifi_sim.c -lm -lpthread
// PATH=<dir with wpa_cli>:$PATH WF_FAKE_IP=192.168.1.50 ./test/wifi_sim OUTDIR [bg.png]
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"

#define LW 1600
#define LH 600
#define TOUCH_DOWN 1
#define TOUCH_MOVE 2
#define TOUCH_UP 4
static int touch_quiet;
static char settings_sd[96];
static void logf_(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fprintf(stderr, "  log: "), vfprintf(stderr, fmt, ap), fputc('\n', stderr);
  va_end(ap);
}
static double now_s(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
#define WF_SAVED (getenv("WF_SAVED"))
#include "wifi.c"

static const char *outdir;
static uint8_t *bg;
static int bgw, bgh, online;
static void shot(const char *name) {
  int x, y, w, h;
  wifi_render(bg, bgw, bgh, online, 0, 1, &x, &y, &w, &h);
  char p[512];
  snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
  FILE *f = fopen(p, "wb");
  fprintf(f, "P6\n%d %d\n255\n", LW, LH);
  fwrite(wcv, 1, (size_t)LW * LH * 3, f);
  fclose(f);
  printf("shot %s\n", name);
}
static int find(int id, int *fx, int *fy) {  // a point on target id in the current view
  pthread_mutex_lock(&wf_mu);
  int mode = wf.mode, found = 0;
  for (int y = 2; y < LH && !found; y += 6)
    for (int x = 2; x < LW && !found; x += 6)
      if (layout(mode, online && bg, 0, x, y) == id) *fx = x, *fy = y, found = 1;
  pthread_mutex_unlock(&wf_mu);
  return found;
}
static void tap(int id) {
  int x, y;
  if (!find(id, &x, &y)) fprintf(stderr, "FAIL: no target %d in mode %d\n", id, wf.mode), exit(1);
  wifi_touch(TOUCH_DOWN, x, y, online && bg, 0);
  wifi_touch(TOUCH_UP, x, y, online && bg, 0);
}
static void type(const char *s) {
  for (; *s; s++) {
    char c = *s;
    if (c >= 'A' && c <= 'Z') tap(T_SHIFT), c += 32;
    int sym = strchr("!@#$%^&*()-_=+[]{}\\|;:'\",.<>/`~?", c) != NULL;
    if (sym != wf.sym) tap(T_SYM);
    if (c == ' ') tap(T_SPACE);
    else tap(T_KEY + (unsigned char)c);
  }
  if (wf.sym) tap(T_SYM);
}
static void wait_mode(int m, double secs) {
  double t0 = now_s();
  while (wf.mode != m && now_s() - t0 < secs) usleep(100 * 1000);
  if (wf.mode != m) fprintf(stderr, "FAIL: mode %d, wanted %d\n", wf.mode, m), exit(1);
}
static void wait_scan(void) {
  for (int i = 0; i < 200 && (wf.scanning || wf.job); i++) usleep(100 * 1000);
  usleep(300 * 1000);
}

int main(int argc, char **argv) {
  if (argc < 2) return fprintf(stderr, "usage: wifi_sim OUTDIR [bg.png]\n"), 2;
  outdir = argv[1];
  snprintf(settings_sd, sizeof settings_sd, "%s/sd/dash/settings", outdir);
  if (argc > 2) {
    int c;
    bg = stbi_load(argv[2], &bgw, &bgh, &c, 3);
    online = bg != NULL;
  }
  wifi_init();
  // splash
  int x, y, w, h;
  FILE *f;
  char p[512];
  // the boot animation: frames every 0.1 s (SPLASH_FRAMES=1 for all of them, else a few)
  static const double keys[] = {0.3, 1.0, 1.3, 1.7, 2.2, 2.6, 3.4, 4.0};
  int nall = getenv("SPLASH_FRAMES") ? 100 : (int)(sizeof keys / sizeof keys[0]);
  for (int i = 0; i < nall; i++) {
    splash_fake_t = getenv("SPLASH_FRAMES") ? i * 0.05 : keys[i];
    splash_ip = splash_fake_t > 3.8;
    wifi_render(NULL, 0, 0, 0, 1, 1, &x, &y, &w, &h);
    snprintf(p, sizeof p, "%s/0_splash_%03d.ppm", outdir, (int)(splash_fake_t * 20 + 0.5));
    f = fopen(p, "wb"), fprintf(f, "P6\n%d %d\n255\n", LW, LH), fwrite(wcv, 1, (size_t)LW * LH * 3, f), fclose(f);
  }
  splash_fake_t = -1;

  wifi_open(1, 1);
  shot("1_list_scanning");
  wait_scan();
  shot("2_list");
  if (wf.nn > 7) tap(T_NEXT), shot("2b_list_page2"), tap(T_PREV);
  // pick the first secured, unsaved network
  int pick = -1;
  for (int i = 0; i < wf.nn && pick < 0; i++)
    if (wf.net[i].sec == SEC_PSK && !wf.net[i].saved && !wf.net[i].cur) pick = i;
  if (pick < 0) return fprintf(stderr, "FAIL: no network to pick\n"), 1;
  tap(T_NET + pick);
  if (wf.mode != WS_KEYS) return fprintf(stderr, "FAIL: no keyboard\n"), 1;
  if (!touch_quiet) return fprintf(stderr, "FAIL: tap logging not quiet on the keyboard\n"), 1;
  type("Hunter2");
  shot("3_keys_short");
  type(" \"x\\y");
  if (strcmp(wf.pass, "Hunter2 \"x\\y")) return fprintf(stderr, "FAIL: typed [%s]\n", wf.pass), 1;
  tap(T_SHOW), shot("4_keys_shown"), tap(T_SHOW);
  tap(T_SYM), shot("5_keys_symbols"), tap(T_SYM);
  tap(T_SHIFT), shot("5b_keys_shift"), tap(T_SHIFT);
  tap(T_BACK);
  if (strcmp(wf.pass, "Hunter2 \"x\\")) return fprintf(stderr, "FAIL: delete [%s]\n", wf.pass), 1;
  tap(T_JOIN);
  usleep(400 * 1000);
  shot("6_joining");
  wait_mode(WS_DONE, 40);
  shot("7_done");
  if (touch_quiet) return fprintf(stderr, "FAIL: still quiet after the keyboard\n"), 1;
  // saved file has the network, the SD copy too
  char sd[600];
  snprintf(sd, sizeof sd, "%s/sd/dash/wpa_saved.conf", outdir);
  struct stat st;
  if (stat(WF_SAVED, &st) || stat(sd, &st)) return fprintf(stderr, "FAIL: saved list missing\n"), 1;
  // a wrong password
  setenv("FAKE_WPA_REJECT", "1", 1);
  wifi_open(0, 0);
  wait_scan();
  pick = -1;
  for (int i = 0; i < wf.nn && pick < 0; i++)
    if (wf.net[i].sec == SEC_PSK && !wf.net[i].saved && !wf.net[i].cur) pick = i;
  tap(T_NET + pick);
  type("wrongpass");
  tap(T_JOIN);
  wait_mode(WS_FAIL, 40);
  shot("8_failed");
  tap(T_RETRY);
  if (wf.mode != WS_KEYS || strcmp(wf.pass, "wrongpass")) return fprintf(stderr, "FAIL: retry\n"), 1;
  tap(T_CANCEL);
  tap(T_OTHER);
  type("Hidden Net");
  shot("9_hidden_name");
  tap(T_JOIN);
  if (wf.field || wf.mode != WS_KEYS) return fprintf(stderr, "FAIL: hidden -> password\n"), 1;
  printf("ALL OK\n");
  return 0;
}
