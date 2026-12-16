// Display sleep and the power button on top of the mirror. Included by dash.c.
//
//   short press   locks the Mac: runs the launch pad's "lock" button
//   second press  right after it: the display sleeps too
//   asleep        a touch or a press wakes it (and does nothing else)
//   by itself     an hour without a touch outside WORK_* puts it to sleep; that sleep also
//                 ends when the next work day starts
//   long press    left to the hardware
// Asleep = backlight off and a black picture; the fetch thread rests. The mirror stays on Wi-Fi.
#define WORK_FROM (8 * 60)  // Monday to Friday, minutes since midnight
#define WORK_TO (17 * 60)
#define SLEEP_IDLE 3600.0   // seconds
#define DISP_LCD_GET_BRIGHTNESS 0x103
#define DISP_LCD_BACKLIGHT_ENABLE 0x104
#define DISP_LCD_BACKLIGHT_DISABLE 0x105

static int asleep, want_sleep, want_wake, in_game;  // guarded by mu
static int poke_fd[2] = {-1, -1};                   // the power button interrupts the main thread's poll

static void poke(void) { if (poke_fd[1] >= 0) write(poke_fd[1], "", 1); }
// Waits for the touchscreen, like poll(); the power button cuts the wait short. 1 = touch events are there.
static int touch_poll(int ms) {
  struct pollfd pf[2] = {{.fd = ts.fd, .events = POLLIN}, {.fd = poke_fd[0], .events = POLLIN}};
  if (poll(pf, 2, ms) <= 0) return 0;
  char junk[16];
  if (pf[1].revents & POLLIN) read(poke_fd[0], junk, sizeof junk);
  return pf[0].revents != 0;
}

static int work_time(long long local) {  // local seconds since 1970 (a Thursday)
  int day = (int)(local / 86400 % 7), m = (int)(local / 60 % 1440);  // 0 = Thursday, 2 and 3 = the weekend
  return day != 2 && day != 3 && m >= WORK_FROM && m < WORK_TO;
}
static int off_hours(void) {  // call with mu held; 0 also while the time isn't known
  if (!clk_utc || clk_tz == CLK_NO_TZ) return 0;
  return !work_time(clk_utc + (long long)(now_s() - clk_at) + clk_tz * 60);
}
static int sleep_due(void) {  // 1 = the button asked, 2 = idle outside work hours
  pthread_mutex_lock(&mu);
  int r = want_sleep ? 1 : now_s() - last_active >= SLEEP_IDLE && off_hours() ? 2 : 0;
  pthread_mutex_unlock(&mu);
  return r;
}

static int disp_io(unsigned cmd, unsigned long v) {
  unsigned long a[4] = {0, v, 0, 0};
  int fd = open("/dev/disp", O_RDWR), r = fd >= 0 ? ioctl(fd, cmd, a) : -1;
  if (fd >= 0) close(fd);
  return r;
}
static void light_init(void) {  // a client that died asleep left the backlight off
  disp_io(DISP_LCD_BACKLIGHT_ENABLE, 0);
  if (disp_io(DISP_LCD_GET_BRIGHTNESS, 0) == 0) disp_io(0x102, 121);  // the "bright" setting, if any, follows
}

static int sv_touched(int ms);
static void sleep_run(int why, const char *sd) {
  pthread_mutex_lock(&mu);
  asleep = 1, want_sleep = want_wake = 0;
  pthread_mutex_unlock(&mu);
  logf_("sleep: %s", why == 1 ? "power button" : "idle outside work hours");
  int level = disp_io(DISP_LCD_GET_BRIGHTNESS, 0);
  disp_io(0x102, 0), disp_io(DISP_LCD_BACKLIGHT_DISABLE, 0);
  if (fb.v.bits_per_pixel == 32) {
    for (unsigned y = 0; y < fb.v.yres; y++) {
      uint32_t *d = (uint32_t *)(fb.vis + (size_t)y * fb.f.line_length);
      for (unsigned x = 0; x < fb.v.xres; x++) d[x] = pack(0, 0, 0);
    }
    present();
  }
  const char *by = NULL;
  while (!by) {
    if (sv_touched(1000)) by = "touch";
    pthread_mutex_lock(&mu);
    if (want_wake) by = "power button";
    else if (!by && why == 2 && clk_utc && !off_hours()) by = "work day";
    pthread_mutex_unlock(&mu);
    sd_check(sd);
  }
  disp_io(DISP_LCD_BACKLIGHT_ENABLE, 0), disp_io(0x102, level > 0 ? level : 121);
  last_active = now_s();
  logf_("wake: %s", by);
  pthread_mutex_lock(&mu);
  asleep = want_sleep = want_wake = 0, kick = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&mu);
}

// ---- the power button: its own thread, so it works from any page, the screensaver and games
// (in a game it only locks the Mac: the game owns the screen).
#define PWR_HOLD 1.0    // seconds; longer isn't a short press
#define PWR_DOUBLE 0.7  // the second press ends this soon after the first
static double pwr_down, pwr_last;
static int pwr_event(const struct input_event *e, double t) {  // a short press just ended: 1, or 2 for the second of a pair
  if (e->type != EV_KEY || e->code != KEY_POWER) return 0;
  if (e->value == 1) return pwr_down = t, 0;
  if (e->value || !pwr_down) return 0;
  int hit = t - pwr_down < PWR_HOLD, twice = hit && pwr_last && t - pwr_last <= PWR_DOUBLE;
  pwr_down = 0, pwr_last = hit && !twice ? t : 0;
  return hit + twice;
}
enum { PWR_NONE, PWR_LOCK, PWR_SLEEP, PWR_WAKE };
static int pwr_action(int press, double t) {
  static double woke = -10;
  int r = press == 1 ? PWR_LOCK : PWR_SLEEP;
  pthread_mutex_lock(&mu);
  if (asleep) want_wake = 1, woke = t, r = PWR_WAKE;
  else if (t - woke < 1) r = PWR_NONE;  // the rest of an impatient wake-up
  else if (press == 2 && in_game) r = PWR_NONE;
  else if (press == 2) want_sleep = 1;
  pthread_mutex_unlock(&mu);
  return r;
}
static void *pwr_lock(void *arg) {
  char h[48], pt[8];
  pthread_mutex_lock(&mu);
  snprintf(h, sizeof h, "%s", launch_host), snprintf(pt, sizeof pt, "%s", launch_port);
  pthread_mutex_unlock(&mu);
  size_t n;
  uint8_t *r = *h ? http_get_at(h, pt, "/run?id=lock", &n, 8) : NULL;
  logf_("power button: lock on %s:%s: %s", h, pt, r ? "ok" : "failed");
  free(r);
  return arg;
}
static void *pwr_watch(void *arg) {
  int fd = -1;
  for (int i = 0; i < 12 && fd < 0; i++) {
    char p[32], name[96] = "";
    snprintf(p, sizeof p, "/dev/input/event%d", i);
    if ((fd = open(p, O_RDONLY)) < 0) continue;
    ioctl(fd, EVIOCGNAME(sizeof name), name);
    if (!strstr(name, "-pek")) close(fd), fd = -1;  // the infrared input claims KEY_POWER too
    else logf_("power button %s \"%s\"", p, name);
  }
  if (fd < 0) return logf_("no power button found"), arg;
  struct input_event e;
  for (;;) {
    ssize_t n = read(fd, &e, sizeof e);
    if (n < 0 && errno == EINTR) continue;
    if (n != sizeof e) break;
    double t = now_s();
    int press = pwr_event(&e, t), act = press ? pwr_action(press, t) : PWR_NONE;
    pthread_t th;  // on the side, so a slow Mac can't hide the second press
    if (act == PWR_LOCK && !pthread_create(&th, NULL, pwr_lock, NULL)) pthread_detach(th);
    if (act == PWR_SLEEP || act == PWR_WAKE) poke();
  }
  close(fd);
  return arg;
}
