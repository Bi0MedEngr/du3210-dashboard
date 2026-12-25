// ---------------------------------------------------------------- Wi-Fi screen
// Included by dash.c (and test/wifi_sim.c). The mirror's own Wi-Fi setup, drawn on the
// device with a built-in font so it works with no network: a list of nearby networks, an
// on-screen keyboard for the password, then join through wpa_supplicant (wpa_cli).
// Networks joined here are kept in WF_SAVED (the /etc overlay) with a copy on the SD card;
// run.sh adds them to the built-in list at boot. Opens by itself when there is no Wi-Fi,
// or from Settings > Wi-Fi. Never logs what is typed.
//
// Needs from the includer: logf_, now_s, LW, LH, TOUCH_*, stbi_load_from_memory, settings_sd,
// touch_quiet (no tap positions in the log while set: the keyboard is up).
#include <sys/wait.h>
#include "ui_font.h"
#include "glow.h"

#ifndef WF_SAVED
#define WF_SAVED "/etc/dash/wpa_saved.conf"
#endif

// ---- canvas: the screen is drawn into an RGB copy, then blitted by the includer
static uint8_t *wcv, *wcv_prev;  // this frame, and the one on screen (to blit only what changed)

typedef const uint8_t col_t[3];

static int cv_alpha = 255, cv_clip_y = LH;  // global opacity and a bottom clip (the splash's horizon)
static inline void cv_blend(int x, int y, const uint8_t *c, int a) {  // a: 0..255
  if (cv_alpha < 255) a = a * cv_alpha / 255;
  if (x < 0 || y < 0 || x >= LW || y >= cv_clip_y || a <= 0) return;
  uint8_t *p = wcv + ((size_t)y * LW + x) * 3;
  if (a >= 255) { p[0] = c[0], p[1] = c[1], p[2] = c[2]; return; }
  for (int i = 0; i < 3; i++) p[i] = (uint8_t)((p[i] * (255 - a) + c[i] * a) / 255);
}
static void cv_fill(int x0, int y0, int w, int h, const uint8_t *c) {
  if (cv_alpha == 255 && x0 >= 0 && y0 >= 0 && x0 + w <= LW && y0 + h <= cv_clip_y) {  // opaque: straight stores
    for (int y = y0; y < y0 + h; y++) {
      uint8_t *p = wcv + ((size_t)y * LW + x0) * 3;
      for (int x = 0; x < w; x++, p += 3) p[0] = c[0], p[1] = c[1], p[2] = c[2];
    }
    return;
  }
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++) cv_blend(x, y, c, 255);
}
static int cov(double d) { return d <= -0.5 ? 255 : d >= 0.5 ? 0 : (int)((0.5 - d) * 255); }  // signed distance -> alpha
static int max_r;  // the look's sharpest corners (skin.c); 0 = as asked
static int corner(int r) { return max_r && r > max_r ? max_r : r; }
static void cv_rrect_fill(int x0, int y0, int w, int h, double r, const uint8_t *c) {
  if (max_r && r > max_r) r = max_r;
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++) {
      double px = x + 0.5, py = y + 0.5, cx = px < x0 + r ? x0 + r : px > x0 + w - r ? x0 + w - r : px,
             cy = py < y0 + r ? y0 + r : py > y0 + h - r ? y0 + h - r : py;
      if (cx == px || cy == py) { cv_blend(x, y, c, 255); continue; }
      cv_blend(x, y, c, cov(hypot(px - cx, py - cy) - r));
    }
}
// ---- a look that glows (glow.c does the pages)
static int glows;  // skin.c
static int bright(const uint8_t *c) { return c[0] > 96 || c[1] > 96 || c[2] > 96; }
static inline int lift(const uint8_t *p, int a) {  // less where it is bright already, as in glow.c
  int m = p[0] > p[1] ? p[0] : p[1], k = 256 - (m > p[2] ? m : p[2]) * 346 / 255;
  return k <= 0 ? 0 : a * k >> 8;
}
static void cv_glow(int x, int y, const uint8_t *c, int a) {
  if (x < 0 || y < 0 || x >= LW || y >= cv_clip_y || a <= 0) return;
  uint8_t *p = wcv + ((size_t)y * LW + x) * 3;
  a = lift(p, a * cv_alpha / 320);
  for (int i = 0; i < 3; i++) { int v = p[i] + c[i] * a / 255; p[i] = v > 255 ? 255 : v; }
}
static int ring_glow(double d) { return d <= 0 || d >= 15 ? 0 : (int)((1 - d / 15) * (1 - d / 15) * 95); }  // d pixels outside a lit edge
static void cv_rrect(int x, int y, int w, int h, int r, const uint8_t *fill, const uint8_t *edge, int ew) {
  r = corner(r);
  if (glows && edge && ew > 1 && bright(edge))
    for (int j = -15; j < h + 15; j++)
      for (int i = -15; i < w + 15; i++) {
        double dx = i < 0 ? -i : i >= w ? i - w + 1 : 0, dy = j < 0 ? -j : j >= h ? j - h + 1 : 0;
        if (dx > 0 || dy > 0) cv_glow(x + i, y + j, edge, ring_glow(dx > 0 && dy > 0 ? hypot(dx, dy) : dx + dy));
      }
  if (edge && ew) cv_rrect_fill(x, y, w, h, r, edge), cv_rrect_fill(x + ew, y + ew, w - 2 * ew, h - 2 * ew, r - ew, fill);
  else cv_rrect_fill(x, y, w, h, r, fill);
}
static void cv_line(double ax, double ay, double bx, double by, double wd, const uint8_t *c) {
  int x0 = (int)fmin(ax, bx) - wd - 1, x1 = (int)fmax(ax, bx) + wd + 1, y0 = (int)fmin(ay, by) - wd - 1, y1 = (int)fmax(ay, by) + wd + 1;
  double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      double px = x + 0.5 - ax, py = y + 0.5 - ay, t = l2 ? (px * dx + py * dy) / l2 : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      cv_blend(x, y, c, cov(hypot(px - t * dx, py - t * dy) - wd / 2));
    }
}
static void cv_disc(double cx, double cy, double r, const uint8_t *c) {
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) cv_blend(x, y, c, cov(hypot(x + 0.5 - cx, y + 0.5 - cy) - r));
}

// ---- text
typedef struct { const ui_face_t *d; uint8_t *a; int aw; uint8_t *halo; int hw; } face_t;
static face_t F_r20 = {&ui_r20_def}, F_r24 = {&ui_r24_def}, F_b24 = {&ui_b24_def}, F_b30 = {&ui_b30_def}, F_b40 = {&ui_b40_def}, F_b76 = {&ui_b76_def};
static void face_load(face_t *f) {
  int w, h, c;
  f->a = stbi_load_from_memory(f->d->png, f->d->png_len, &w, &h, &c, 1);
  f->aw = w, free(f->halo), f->halo = NULL;
  if (!f->a || h != f->d->h) logf_("ui font: decode failed"), free(f->a), f->a = NULL;
}
static int all_caps, as_typed;  // the LCARS look speaks in capitals, except names and passwords (skin.c)
static int glyph_of(unsigned char ch) {
  if (all_caps && !as_typed && ch >= 'a' && ch <= 'z') ch -= 32;
  return ch == 0x7f ? 95 : ch == 0x01 ? 96 : ch >= 32 && ch < 127 ? ch - 32 : '?' - 32;
}
static int text_w(const face_t *f, const char *s) {
  int w = 0;
  for (; *s; s++) w += f->d->g[glyph_of((unsigned char)*s)].adv;
  return w;
}
// In a look that glows every letter has a blurred copy, HALO wider on each side, in the same order.
#define HALO 10
static const uint8_t *halo_of(const face_t *cf) {
  face_t *f = (face_t *)cf;
  if (f->halo || !f->a) return f->halo;
  int n = 97;
  f->hw = f->d->g[n - 1].x + f->d->g[n - 1].w + n * 2 * HALO;
  if (!(f->halo = malloc((size_t)f->hw * (f->d->h + 2 * HALO)))) return NULL;
  for (int i = 0; i < n; i++) glow_halo(f->a + f->d->g[i].x, f->aw, f->d->g[i].w, f->d->h, HALO, f->halo + f->d->g[i].x + i * 2 * HALO, f->hw);
  return f->halo;
}
static int text(const face_t *f, int x, int base, const char *s, const uint8_t *c) {  // returns the end x
  const uint8_t *hl = glows && bright(c) ? halo_of(f) : NULL;
  int hx = x;
  for (const char *q = s; hl && *q; q++) {
    int i = glyph_of((unsigned char)*q);
    const ui_glyph_t *g = &f->d->g[i];
    for (int y = 0; *q != ' ' && y < f->d->h + 2 * HALO; y++)
      for (int k = 0; k < g->w + 2 * HALO; k++) cv_glow(hx + g->l + k - HALO, base - f->d->base + y - HALO, c, hl[(size_t)y * f->hw + g->x + i * 2 * HALO + k]);
    hx += g->adv;
  }
  for (; *s; s++) {
    const ui_glyph_t *g = &f->d->g[glyph_of((unsigned char)*s)];
    if (f->a && *s != ' ')
      for (int y = 0; y < f->d->h; y++)
        for (int k = 0; k < g->w; k++) cv_blend(x + g->l + k, base - f->d->base + y, c, f->a[(size_t)y * f->aw + g->x + k]);
    x += g->adv;
  }
  return x;
}
static void fit(const face_t *f, const char *s, int maxw, char *out, size_t n) {  // cut with an ellipsis
  snprintf(out, n, "%s", s);
  if (text_w(f, out) <= maxw) return;
  size_t l = strlen(out);
  while (l > 0) {
    out[--l] = 0x7f, out[l + 1] = 0;
    if (text_w(f, out) <= maxw) return;
    out[l] = 0;
  }
}
static void text_c(const face_t *f, int cx, int base, const char *s, const uint8_t *c) { text(f, cx - text_w(f, s) / 2, base, s, c); }
#include "skin.c"

// ---- Wi-Fi state (wf_mu guards everything the wpa thread touches)
enum { WS_LIST, WS_KEYS, WS_JOIN, WS_DONE, WS_FAIL };
enum { SEC_OPEN, SEC_PSK, SEC_NO };  // SEC_NO: enterprise or WEP, not offered
#define WF_MAXN 40
typedef struct { char ssid[33]; int len, sig, sec, saved, cur; } wnet_t;
static pthread_mutex_t wf_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wf_cv = PTHREAD_COND_INITIALIZER;
static struct {
  int open, mode, auto_open, scanning, job, page, can_close, close_req;
  wnet_t net[WF_MAXN];
  int nn;
  char cur[33], ip[16];
  // what is being joined
  char ssid[33];
  int ssid_len, sec, saved;
  char pass[64];
  int field, show, sym, shift, caps;  // keyboard: field 0 password, 1 network name (hidden network)
  double shift_t, done_at, touched, status_at;
  char why[96];
  int down, press;  // touch target under the finger
  unsigned gen;
} wf = {.press = -1, .down = -1};
#define JOB_SCAN 1
#define JOB_JOIN 2
#define JOB_STATUS 4
static volatile int wf_abort;

// Run argv (no shell, so names and passwords pass through untouched); stdout into out.
static int run(char *const argv[], char *out, size_t cap) {
  int pfd[2];
  if (out) out[0] = 0;
  if (pipe(pfd)) return -1;
  pid_t pid = fork();
  if (pid < 0) return close(pfd[0]), close(pfd[1]), -1;
  if (pid == 0) {
    dup2(pfd[1], 1);
    int nul = open("/dev/null", O_WRONLY);
    if (nul >= 0) dup2(nul, 2);
    close(pfd[0]), close(pfd[1]);
    char p[64];
    snprintf(p, sizeof p, "/sbin/%s", argv[0]);
    execv(p, argv);
    execvp(argv[0], argv);
    _exit(127);
  }
  close(pfd[1]);
  size_t n = 0;
  char tmp[512];
  ssize_t r;
  while ((r = read(pfd[0], tmp, sizeof tmp)) > 0)
    if (out && n + 1 < cap) {
      size_t k = (size_t)r < cap - 1 - n ? (size_t)r : cap - 1 - n;
      memcpy(out + n, tmp, k), n += k;
    }
  if (out) out[n] = 0;
  close(pfd[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
#define WPA(out, cap, ...) run((char *const[]){"wpa_cli", "-i", "wlan0", __VA_ARGS__, NULL}, out, cap)

static int unhex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int ssid_decode(const char *s, char *out) {  // wpa_supplicant's printf_encode -> bytes; returns length
  int n = 0;
  while (*s && n < 32) {
    if (*s == '\\' && s[1]) {
      s++;
      if (*s == 'x' && unhex(s[1]) >= 0 && unhex(s[2]) >= 0) out[n++] = (char)(unhex(s[1]) * 16 + unhex(s[2])), s += 3;
      else out[n++] = *s == 'n' ? '\n' : *s == 't' ? '\t' : *s == 'r' ? '\r' : *s == 'e' ? 27 : *s, s++;
    } else {
      out[n++] = *s++;
    }
  }
  out[n] = 0;
  return n;
}
static void ssid_show(const char *s, int len, char *out, size_t cap) {  // printable ASCII; '?' per other character
  size_t k = 0;
  for (int i = 0; i < len && k + 1 < cap; i++) {
    unsigned char c = (unsigned char)s[i];
    unsigned char q = i + 2 < len && c == 0xe2 && (unsigned char)s[i + 1] == 0x80 ? (unsigned char)s[i + 2] : 0;
    if (q >= 0x98 && q <= 0x9f) {  // curly quotes
      out[k++] = q < 0x9c ? '\'' : '"', i += 2;
      continue;
    }
    if (c >= 0x80 && c < 0xc0) continue;  // UTF-8 continuation
    out[k++] = c >= 32 && c < 127 ? (char)c : '?';
  }
  out[k] = 0;
}
static void hexstr(const char *s, int len, char *out) {
  for (int i = 0; i < len; i++) sprintf(out + 2 * i, "%02x", (unsigned char)s[i]);
  out[2 * len] = 0;
}

static void net_ip(char *out, size_t n) {
  out[0] = 0;
#ifdef WIFI_SIM
  if (getenv("WF_FAKE_IP")) return (void)snprintf(out, n, "%s", getenv("WF_FAKE_IP"));
#endif
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs)) return;
  for (struct ifaddrs *i = ifs; i; i = i->ifa_next)
    if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !strcmp(i->ifa_name, "wlan0")) {
      snprintf(out, n, "%s", inet_ntoa(((struct sockaddr_in *)i->ifa_addr)->sin_addr));
      break;
    }
  freeifaddrs(ifs);
}
static int net_has_ip(void) {
  char ip[16];
  net_ip(ip, sizeof ip);
  return *ip != 0;
}

// wpa_cli status -> state, current SSID (decoded).
static void wpa_status(char *state, size_t sn, char *ssid, int *slen) {
  char b[2048];
  *state = 0, *ssid = 0, *slen = 0;
  if (WPA(b, sizeof b, "status")) return;
  for (char *l = strtok(b, "\n"); l; l = strtok(NULL, "\n")) {
    if (!strncmp(l, "wpa_state=", 10)) snprintf(state, sn, "%s", l + 10);
    else if (!strncmp(l, "ssid=", 5)) *slen = ssid_decode(l + 5, ssid);
  }
}

typedef struct { int id, len, cur, tempdis; char ssid[33]; } wsaved_t;
static int wpa_list(wsaved_t *s, int max) {
  static char b[8192];
  if (WPA(b, sizeof b, "list_networks")) return 0;
  int n = 0;
  char *save = NULL;
  for (char *l = strtok_r(b, "\n", &save); l && n < max; l = strtok_r(NULL, "\n", &save)) {
    if (!(l[0] >= '0' && l[0] <= '9')) continue;
    char *f[4] = {l, NULL, NULL, NULL};
    for (int k = 1; k < 4 && f[k - 1]; k++) {
      char *t = strchr(f[k - 1], '\t');
      if (t) *t = 0, f[k] = t + 1;
    }
    if (!f[1]) continue;
    s[n].id = atoi(f[0]);
    s[n].len = ssid_decode(f[1], s[n].ssid);
    s[n].cur = f[3] && strstr(f[3], "CURRENT");
    s[n].tempdis = f[3] && strstr(f[3], "TEMP-DISABLED");
    n++;
  }
  return n;
}

static void wf_scan_job(void) {
  char b[16384];
  WPA(b, sizeof b, "scan");
  wnet_t nets[WF_MAXN];
  int nn = 0, last = -1;
  for (int i = 0; i < 16 && !wf_abort; i++) {  // results fill in over a few seconds
    usleep(500 * 1000);
    if (i < 5) continue;
    if (WPA(b, sizeof b, "scan_results")) break;
    nn = 0;
    char *save = NULL;
    for (char *l = strtok_r(b, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
      char *f[5] = {l, NULL, NULL, NULL, NULL};
      for (int k = 1; k < 5 && f[k - 1]; k++) {
        char *t = strchr(f[k - 1], '\t');
        if (t) *t = 0, f[k] = t + 1;
      }
      if (!f[4] || strlen(f[0]) != 17) continue;  // header, or no SSID column
      wnet_t w = {0};
      w.len = ssid_decode(f[4], w.ssid);
      if (!w.len || memchr(w.ssid, 0, w.len)) continue;  // hidden
      w.sig = atoi(f[2]);
      w.sec = strstr(f[3], "EAP") || strstr(f[3], "WEP") ? SEC_NO : strstr(f[3], "WPA") || strstr(f[3], "RSN") ? SEC_PSK : SEC_OPEN;
      int dup = -1;
      for (int k = 0; k < nn; k++)
        if (nets[k].len == w.len && !memcmp(nets[k].ssid, w.ssid, w.len)) dup = k;
      if (dup >= 0) {
        if (w.sig > nets[dup].sig) nets[dup].sig = w.sig;
      } else if (nn < WF_MAXN) {
        nets[nn++] = w;
      }
    }
    if (nn && nn == last) break;  // settled
    last = nn;
  }
  wsaved_t sv[64];
  int ns = wpa_list(sv, 64);
  for (int k = 0; k < nn; k++)
    for (int j = 0; j < ns; j++)
      if (sv[j].len == nets[k].len && !memcmp(sv[j].ssid, nets[k].ssid, nets[k].len)) nets[k].saved = 1, nets[k].cur |= sv[j].cur;
  for (int a = 1; a < nn; a++)  // connected, then saved, then strongest
    for (int b2 = a; b2 > 0; b2--) {
      wnet_t *x = &nets[b2 - 1], *y = &nets[b2];
      int kx = x->cur * 2 + x->saved, ky = y->cur * 2 + y->saved;
      if (ky > kx || (ky == kx && y->sig > x->sig)) { wnet_t t = *x; *x = *y; *y = t; } else break;
    }
  pthread_mutex_lock(&wf_mu);
  memcpy(wf.net, nets, sizeof nets[0] * nn), wf.nn = nn;
  if (wf.page * 7 >= nn) wf.page = 0;
  wf.scanning = 0, wf.gen++;
  pthread_mutex_unlock(&wf_mu);
  logf_("wifi: scan found %d networks", nn);
}

static void wf_status_job(void) {
  char st[32], ss[33], ip[16];
  int sl;
  wpa_status(st, sizeof st, ss, &sl);
  net_ip(ip, sizeof ip);
  char show[33];
  ssid_show(ss, sl, show, sizeof show);
  if (strcmp(st, "COMPLETED")) show[0] = 0;
  pthread_mutex_lock(&wf_mu);
  if (strcmp(show, wf.cur) || strcmp(ip, wf.ip)) snprintf(wf.cur, sizeof wf.cur, "%s", show), snprintf(wf.ip, sizeof wf.ip, "%s", ip), wf.gen++;
  pthread_mutex_unlock(&wf_mu);
}

// The saved list: wpa_supplicant network blocks, one per SSID (ssid as hex). A copy goes
// to the SD card's dash/ folder (if there is one) so a reflash doesn't lose it.
static void saved_write(const char *hex, const char *pass, int sec) {
  char *old = NULL;
  size_t on = 0;
  FILE *f = fopen(WF_SAVED, "r");
  if (f) {
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    old = calloc(1, sz > 0 ? sz + 1 : 1);
    on = sz > 0 ? fread(old, 1, sz, f) : 0;
    fclose(f);
  }
  char tmp[160];
  snprintf(tmp, sizeof tmp, "%s.tmp", WF_SAVED);
  FILE *o = fopen(tmp, "w");
  if (!o) return free(old), (void)logf_("wifi: can't write %s", WF_SAVED);
  char want[80];
  snprintf(want, sizeof want, "\tssid=%s\n", hex);
  for (char *p = old; p && p < old + on;) {  // keep every other network's block
    char *s = strstr(p, "network={"), *e = s ? strstr(s, "\n}") : NULL;
    if (!s || !e) break;
    e += 2;
    if (*e == '\n') e++;
    char save = *e;
    *e = 0;
    if (!strstr(s, want)) fprintf(o, "%s", s);
    *e = save;
    p = e;
  }
  free(old);
  fprintf(o, "network={\n\tssid=%s\n", hex);
  if (sec == SEC_OPEN) fprintf(o, "\tkey_mgmt=NONE\n");
  else fprintf(o, "\tpsk=\"%s\"\n", pass);
  fprintf(o, "\tscan_ssid=1\n\tpriority=1\n}\n");
  fclose(o);
  chmod(tmp, 0600);
  rename(tmp, WF_SAVED);
  char dir[96], sd[128];
  snprintf(dir, sizeof dir, "%.*s", (int)(strrchr(settings_sd, '/') ? strrchr(settings_sd, '/') - settings_sd : 0), settings_sd);
  struct stat st;
  if (*dir && stat(dir, &st) == 0) {
    snprintf(sd, sizeof sd, "%s/wpa_saved.conf", dir);
    FILE *a = fopen(WF_SAVED, "r"), *b = fopen(sd, "w");
    char buf[1024];
    size_t r;
    while (a && b && (r = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, r, b);
    if (a) fclose(a);
    if (b) fclose(b);
  }
  sync();
}

static void wf_join_job(void) {
  char ssid[33], pass[64], hex[70], show[33], idb[32] = "", b[256];
  int len, sec, saved;
  pthread_mutex_lock(&wf_mu);
  memcpy(ssid, wf.ssid, sizeof ssid), snprintf(pass, sizeof pass, "%s", wf.pass);
  len = wf.ssid_len, sec = wf.sec, saved = wf.saved;
  pthread_mutex_unlock(&wf_mu);
  hexstr(ssid, len, hex);
  ssid_show(ssid, len, show, sizeof show);
  wsaved_t sv[64];
  int ns = wpa_list(sv, 64), id = -1, added = 0;
  if (saved)
    for (int j = 0; j < ns; j++)
      if (sv[j].len == len && !memcmp(sv[j].ssid, ssid, len)) id = sv[j].id;
  if (id < 0) {
    if (WPA(b, sizeof b, "add_network") || !(b[0] >= '0' && b[0] <= '9')) goto fail_wpa;
    id = atoi(b), added = 1;
    snprintf(idb, sizeof idb, "%d", id);
    char q[70];
    snprintf(q, sizeof q, "\"%s\"", pass);
    WPA(b, sizeof b, "set_network", idb, "ssid", hex);
    if (sec == SEC_OPEN) WPA(b, sizeof b, "set_network", idb, "key_mgmt", "NONE");
    else WPA(b, sizeof b, "set_network", idb, "psk", q);
    WPA(b, sizeof b, "set_network", idb, "scan_ssid", "1");
    WPA(b, sizeof b, "set_network", idb, "priority", "1");
    memset(q, 0, sizeof q);
  }
  snprintf(idb, sizeof idb, "%d", id);
  logf_("wifi: joining \"%s\"%s", show, added ? " (new)" : "");
  WPA(b, sizeof b, "select_network", idb);
  int assoc = 0, gotip = 0, wrong = 0;
  char st[32], cs[33];
  int cl;
  for (int i = 0; i < 60 && !wf_abort && !assoc; i++) {  // 30 s to associate
    usleep(500 * 1000);
    wpa_status(st, sizeof st, cs, &cl);
    if (!strcmp(st, "COMPLETED") && cl == len && !memcmp(cs, ssid, len)) assoc = 1;
    if (i >= 6 && i % 4 == 0) {
      ns = wpa_list(sv, 64);
      for (int j = 0; j < ns; j++)
        if (sv[j].id == id && sv[j].tempdis) wrong = 1;
      if (wrong) break;
    }
  }
  if (assoc) {
    run((char *const[]){"killall", "-USR1", "udhcpc", NULL}, NULL, 0);  // ask for an address now
    for (int i = 0; i < 40 && !wf_abort && !gotip; i++) {
      usleep(500 * 1000);
      if (i == 16) run((char *const[]){"killall", "-USR1", "udhcpc", NULL}, NULL, 0);
      gotip = net_has_ip();
    }
  }
  if (gotip) {
    if (added) {
      saved_write(hex, pass, sec);
      ns = wpa_list(sv, 64);  // an older entry for the same name goes
      for (int j = 0; j < ns; j++)
        if (sv[j].id != id && sv[j].len == len && !memcmp(sv[j].ssid, ssid, len)) {
          char o[16];
          snprintf(o, sizeof o, "%d", sv[j].id);
          WPA(b, sizeof b, "remove_network", o);
        }
    }
    WPA(b, sizeof b, "enable_network", "all");
    memset(pass, 0, sizeof pass);
    char ip[16];
    net_ip(ip, sizeof ip);
    logf_("wifi: joined \"%s\", %s", show, ip);
    pthread_mutex_lock(&wf_mu);
    wf.mode = WS_DONE, wf.done_at = now_s() + 2.5, snprintf(wf.ip, sizeof wf.ip, "%s", ip), snprintf(wf.cur, sizeof wf.cur, "%s", show);
    memset(wf.pass, 0, sizeof wf.pass);
    wf.gen++;
    pthread_mutex_unlock(&wf_mu);
    return;
  }
  if (added) WPA(b, sizeof b, "remove_network", idb);
  WPA(b, sizeof b, "enable_network", "all");
  WPA(b, sizeof b, "reassociate");
  memset(pass, 0, sizeof pass);
  logf_("wifi: \"%s\" failed (%s)", show, wf_abort ? "cancelled" : wrong ? "rejected" : assoc ? "no address" : "no answer");
  pthread_mutex_lock(&wf_mu);
  if (!wf_abort) {
    snprintf(wf.why, sizeof wf.why, "%s", wrong ? "The network turned the password down. Check it and try again."
                                       : assoc ? "Joined, but the network gave the mirror no address."
                                       : sec == SEC_PSK ? "No answer. Check the password, or move closer."
                                                        : "No answer. Move closer and try again.");
    wf.mode = WS_FAIL;
  }
  wf.gen++;
  pthread_mutex_unlock(&wf_mu);
  return;
fail_wpa:
  logf_("wifi: wpa_cli add_network failed");
  pthread_mutex_lock(&wf_mu);
  snprintf(wf.why, sizeof wf.why, "The Wi-Fi service isn't answering. Restart the mirror.");
  wf.mode = WS_FAIL, wf.gen++;
  pthread_mutex_unlock(&wf_mu);
}

static void *wf_thread(void *arg) {
  (void)arg;
  for (;;) {
    pthread_mutex_lock(&wf_mu);
    while (!wf.job) pthread_cond_wait(&wf_cv, &wf_mu);
    int job = wf.job & JOB_JOIN ? JOB_JOIN : wf.job & JOB_SCAN ? JOB_SCAN : JOB_STATUS;
    wf.job &= ~job;
    pthread_mutex_unlock(&wf_mu);
    if (job == JOB_JOIN) wf_abort = 0, wf_join_job(), wf_status_job();
    else if (job == JOB_SCAN) wf_abort = 0, wf_scan_job(), wf_status_job();
    else wf_status_job();
  }
  return NULL;
}
static void wf_post(int job) {  // call with wf_mu held
  wf.job |= job;
  if (job == JOB_SCAN) wf.scanning = 1;
  pthread_cond_signal(&wf_cv);
}

static void wifi_init(void) {
  face_load(&F_r20), face_load(&F_r24), face_load(&F_b24), face_load(&F_b30), face_load(&F_b40), face_load(&F_b76);
  // wcv/wcv_prev (2 x 2.9 MB) are allocated by wifi_render and freed by wifi_release.
  pthread_t th;
  if (pthread_create(&th, NULL, wf_thread, NULL)) logf_("wifi: no thread");
}

// Open the screen at the network list. auto_open: because there is no Wi-Fi (closes again
// by itself when the Wi-Fi comes back and nobody is using it).
static void wifi_open(int auto_open, int can_close) {
  pthread_mutex_lock(&wf_mu);
  if (!wf.open || wf.mode == WS_DONE || wf.mode == WS_FAIL) wf.mode = WS_LIST;
  wf.open = 1, wf.auto_open = auto_open, wf.can_close = can_close, wf.close_req = 0, wf.page = 0;
  wf.touched = now_s(), wf.status_at = 0, wf.down = wf.press = -1;
  wf_post(JOB_SCAN);
  wf.gen++;
  pthread_mutex_unlock(&wf_mu);
  logf_("wifi: setup screen%s", auto_open ? " (no Wi-Fi)" : "");
}
static void wifi_closed(void) {
  pthread_mutex_lock(&wf_mu);
  if (wf.mode == WS_JOIN) wf_abort = 1;
  wf.open = 0, wf.close_req = 0, touch_quiet = 0;
  memset(wf.pass, 0, sizeof wf.pass);
  if (wf.mode != WS_JOIN) wf.mode = WS_LIST;
  pthread_mutex_unlock(&wf_mu);
}
// ---- layout: one function draws (draw=1) and hit-tests (finds the target under hx,hy)
enum { T_NONE = -1, T_SCAN = 1, T_PREV, T_NEXT, T_CLOSE, T_OTHER, T_SHOW, T_CANCEL, T_JOIN, T_SYM, T_SHIFT, T_BACK,
       T_SPACE, T_RETRY, T_TOLIST, T_JCANCEL, T_SPLASH, T_NET = 100, T_KEY = 300 };
static int L_draw, L_hx, L_hy, L_hit;
static int tgt(int x, int y, int w, int h, int id) {
  if (L_hx >= x && L_hx < x + w && L_hy >= y && L_hy < y + h) L_hit = id;
  return L_draw;
}
static void button(int x, int y, int w, int h, int id, const char *label, const face_t *f, int style) {  // style 0 card, 1 accent, 2 off
  if (!tgt(x, y, w, h, style == 2 ? T_NONE : id)) return;
  int pr = wf.press == id && style != 2;
  if (skin->blocks) return skin_block(x, y, w, h, h / 2, pr ? 3 : style, 1, label, f);
  if (skin->light) return win_button(x, y, w, h, pr, 0, style == 1, label, f, style == 2 ? WIN[3] : INK);
  cv_rrect(x, y, w, h, h / 2 < 18 ? h / 2 : 18, pr ? PRESS : style == 1 ? ACCDIM : CARD, style == 1 ? ACC : EDGE, style == 1 ? 2 : 1);
  text_c(f, x + w / 2, y + h / 2 + f->d->base * 7 / 20, label, style == 2 ? FAINT : style == 1 ? ACC : INK);
}
static void bars(int x, int y, int level, const uint8_t *c) {  // 4 bars, 34x26
  for (int i = 0; i < 4; i++) {
    int h = 8 + i * 6;
    cv_rrect_fill(x + i * 9, y + 26 - h, 6, h, 2, i < level ? c : skin->light ? WIN[3] : EDGE);
  }
}
static void lock_icon(int x, int y, const uint8_t *c) {  // 18x24
  cv_line(x + 4.5, y + 11, x + 4.5, y + 6, 2.6, c), cv_line(x + 13.5, y + 11, x + 13.5, y + 6, 2.6, c);
  for (int a = 0; a <= 12; a++) {
    double t0 = M_PI + a * M_PI / 12, t1 = M_PI + (a + 1) * M_PI / 12;
    if (a < 12) cv_line(x + 9 + 4.5 * cos(t0), y + 6 + 4.5 * sin(t0), x + 9 + 4.5 * cos(t1), y + 6 + 4.5 * sin(t1), 2.6, c);
  }
  cv_rrect_fill(x, y + 10, 18, 14, 3, c);
}

static int content_x0(int online) { return online ? 244 : 44; }
#define CX1 1556

static void header(int online, const char *title) {
  if (!L_draw) return;
  as_typed = 1;
  if (!online) text(&F_b30, 44, 56, title, INK);
  char s[120], f[120];
  if (*wf.cur) snprintf(s, sizeof s, "Connected to %s   %s", wf.cur, *wf.ip ? wf.ip : "no address yet");
  else snprintf(s, sizeof s, online ? "Checking..." : "Not connected");  // online: it has an address, the name is on its way
  fit(&F_r20, s, 700, f, sizeof f);
  int right = online ? 1470 : CX1, w = text_w(&F_r20, f);
  cv_disc(right - w - 18, 47, 6, *wf.cur ? OK : online ? FAINT : BAD);
  text(&F_r20, right - w, 54, f, SUB);
  as_typed = 0;
}

static void layout_list(int online) {
  int x0 = content_x0(online), W = CX1 - x0;
  header(online, "Wi-Fi");
  const char *t1 = wf.auto_open ? "No Wi-Fi the mirror knows is in range" : "Choose a network";
  if (L_draw) {
    text(&F_b24, x0, 112, t1, INK);
    text(&F_r20, x0, 140, wf.scanning ? "Looking for networks..." : "Tap a network to join it.", SUB);
  }
  int pages = (wf.nn + 6) / 7;
  if (pages < 1) pages = 1;
  int bx = CX1;
  if (wf.can_close) bx -= 130, button(bx, 88, 130, 56, T_CLOSE, "Close", &F_b24, 0), bx -= 12;
  bx -= 190, button(bx, 88, 190, 56, T_SCAN, wf.scanning ? "Scanning..." : "Scan again", &F_b24, wf.scanning ? 2 : 0), bx -= 12;
  if (pages > 1) {
    char pg[16];
    snprintf(pg, sizeof pg, "%d / %d", wf.page + 1, pages);
    bx -= 64, button(bx, 88, 64, 56, T_NEXT, ">", &F_b30, wf.page + 1 < pages ? 0 : 2);
    if (L_draw) bx -= 90, text_c(&F_r24, bx + 45, 124, pg, SUB);
    else bx -= 90;
    bx -= 64, button(bx, 88, 64, 56, T_PREV, "<", &F_b30, wf.page > 0 ? 0 : 2);
  }
  int gy = 162, rh = 96, gap = 12, cw = (W - gap) / 2;
  int first = wf.page * 7, cnt = wf.nn - first > 7 ? 7 : wf.nn - first;
  if (cnt < 0) cnt = 0;
  for (int k = 0; k <= cnt; k++) {
    int i = first + k, x = x0 + (k % 2) * (cw + gap), y = gy + (k / 2) * (rh + gap);
    if (k == cnt) {  // after the networks: a hidden one
      if (!tgt(x, y, cw, rh, T_OTHER)) break;
      cv_rrect(x, y, cw, rh, 18, wf.press == T_OTHER ? PRESS : BG0, EDGE, 2);
      text(&F_b24, x + 24, y + 42, "Other network...", SUB);
      text(&F_r20, x + 24, y + 72, "Type the name of a hidden network", FAINT);
      break;
    }
    wnet_t *n = &wf.net[i];
    int id = n->sec == SEC_NO ? T_NONE : T_NET + i;
    if (!tgt(x, y, cw, rh, id)) continue;
    int pr = wf.press == T_NET + i;
    const uint8_t *off = skin->light ? WIN[3] : FAINT;
    cv_rrect(x, y, cw, rh, 18, pr ? PRESS : n->cur ? ACCDIM : CARD, n->cur ? ACC : EDGE, n->cur || skin->light ? 2 : 1);
    char nm[40], f[40];
    ssid_show(n->ssid, n->len, nm, sizeof nm);
    as_typed = 1;
    fit(&F_b24, nm, cw - 24 - 110, f, sizeof f);
    text(&F_b24, x + 24, y + 42, f, n->sec == SEC_NO ? off : n->cur && !pr ? P_ON : INK);
    as_typed = 0;
    const char *sub = n->cur ? "Connected" : n->sec == SEC_NO ? "Needs a company login or WEP: not supported" : n->saved ? "Saved" : n->sec == SEC_PSK ? "Password" : "Open";
    text(&F_r20, x + 24, y + 72, sub, n->cur && !pr ? P_OK : n->cur ? OK : n->saved ? ACC : n->sec == SEC_NO ? off : FAINT);
    int lvl = n->sig >= -55 ? 4 : n->sig >= -65 ? 3 : n->sig >= -75 ? 2 : 1;
    bars(x + cw - 58, y + 34, lvl, n->sec == SEC_NO ? off : n->cur && !pr ? P_SUB : SUB);
    if (n->sec != SEC_OPEN) lock_icon(x + cw - 88, y + 35, n->sec == SEC_NO ? off : n->cur && !pr ? P_SUB : SUB);
  }
  if (L_draw && !wf.nn && !wf.scanning) text(&F_r24, x0 + cw + gap + 24, gy + 56, "No networks found. Try Scan again.", SUB);
}

// Keyboard rows. Codes: a character, or one of the T_* keys (as -T).
typedef struct { const char *keys; int n; } krow_t;
static void kb_key(int x, int y, int w, int h, int id, const char *label, const face_t *f, int on) {
  if (!tgt(x, y, w, h, id)) return;
  int pr = wf.press == id;
  if (skin->blocks) {
    as_typed = !label[1];  // a letter key shows what it types
    skin_block(x, y, w, h, 24, pr ? 3 : on, id < T_KEY, label, f), as_typed = 0;
    return;
  }
  if (skin->light) return win_button(x, y, w, h, pr || on, on, 0, label, f, INK);
  cv_rrect(x, y, w, h, 12, pr ? ACC : on ? ACCDIM : CARD, on ? ACC : EDGE, 1);
  text_c(f, x + w / 2, y + h / 2 + f->d->base * 7 / 20, label, pr ? BG0 : on ? ACC : INK);
}
static void layout_keys(int online) {
  int x0 = content_x0(online), W = CX1 - x0;
  header(online, "Wi-Fi");
  touch_quiet = 1;
  // the field
  char nm[40], label[80], shown[80], f[80];
  ssid_show(wf.ssid, wf.ssid_len, nm, sizeof nm);
  if (wf.field) snprintf(label, sizeof label, "Network name");
  else snprintf(label, sizeof label, "Password for %s", nm);
  int fw = W - 200;
  if (tgt(x0, 84, fw, 76, T_NONE)) {
    cv_rrect(x0, 84, fw, 76, 16, skin->light ? CARD : BG0, skin->light ? EDGE : ACC, 2);
    as_typed = 1;
    text(&F_r20, x0 + 20, 110, label, SUB);
    const char *v = wf.field ? nm : wf.pass;
    size_t l = strlen(v);
    if (!wf.field && !wf.show) {
      for (size_t i = 0; i < l && i < 63; i++) shown[i] = 0x01;
      shown[l < 63 ? l : 63] = 0;
    } else {
      snprintf(shown, sizeof shown, "%s", v);
    }
    // keep the end (and the cursor) in view
    const char *s = shown;
    while (*s && text_w(&F_b30, s) > fw - 60) s++;
    snprintf(f, sizeof f, "%s", s);
    int ex = text(&F_b30, x0 + 20, 146, f, INK);
    as_typed = 0;
    cv_fill(ex + 3, 120, 3, 32, ACC);
  }
  if (!wf.field) button(CX1 - 188, 84, 188, 76, T_SHOW, wf.show ? "Hide" : "Show", &F_b24, 0);
  // keys: 5 rows of 10 units
  static const char *L0 = "1234567890", *L1 = "qwertyuiop", *L2 = "asdfghjkl", *L3 = "zxcvbnm";
  static const char *S0 = "!@#$%^&*()", *S1 = "-_=+[]{}\\|", *S2 = ";:'\",.<>/", *S3 = "`~?";
  int gap = 9, kh = 74, ky = 172;
  double U = (W - 9 * gap) / 10.0;
#define KX(u) (x0 + (int)((u) * (U + gap)))
#define KW(n) ((int)((n) * U + ((n) - 1) * gap))
  const char *rows[4] = {wf.sym ? S0 : L0, wf.sym ? S1 : L1, wf.sym ? S2 : L2, wf.sym ? S3 : L3};
  int up = !wf.sym && (wf.shift || wf.caps);
  for (int r = 0; r < 4; r++) {
    int n = (int)strlen(rows[r]), y = ky + r * (kh + gap);
    double start = r == 2 ? 0.5 : r == 3 ? (wf.sym ? 0 : 1.5) : 0, kw = r == 3 ? (wf.sym ? 8.5 : 7.0) / n : 1;
    for (int i = 0; i < n; i++) {
      char c = rows[r][i], lab[2] = {up && c >= 'a' && c <= 'z' ? c - 32 : c, 0};
      kb_key(KX(start + i * kw), y, KW(kw), kh, T_KEY + (unsigned char)c, lab, &F_b30, 0);
    }
    if (r == 3) {
      if (!wf.sym) kb_key(KX(0), y, KW(1.5), kh, T_SHIFT, wf.caps ? "CAPS" : "Shift", &F_b24, wf.shift || wf.caps);
      kb_key(KX(8.5), y, KW(1.5), kh, T_BACK, "Delete", &F_b24, 0);
    }
  }
  int y = ky + 4 * (kh + gap);
  if (!wf.sym) kb_key(KX(0), y, KW(1.5), kh, T_SYM, "?123", &F_b24, 0);
  else kb_key(KX(0), y, KW(1.5), kh, T_SYM, "ABC", &F_b24, 0);
  kb_key(KX(1.5), y, KW(5.5), kh, T_SPACE, "space", &F_b24, 0);
  kb_key(KX(7), y, KW(1.5), kh, T_CANCEL, "Cancel", &F_b24, 0);
  int ready = wf.field ? wf.ssid_len > 0 : strlen(wf.pass) >= 8;
  if (tgt(KX(8.5), y, KW(1.5), kh, ready ? T_JOIN : T_NONE)) {
    int pr = wf.press == T_JOIN;
    if (skin->blocks) return skin_block(KX(8.5), y, KW(1.5), kh, 24, pr ? 3 : ready ? 1 : 2, 0, wf.field ? "Next" : "Join", &F_b24);
    if (skin->light) return win_button(KX(8.5), y, KW(1.5), kh, pr, 0, ready, wf.field ? "Next" : "Join", &F_b24, ready ? INK : WIN[3]);
    cv_rrect(KX(8.5), y, KW(1.5), kh, 12, pr ? ACC : ready ? ACCDIM : CARD, ready ? ACC : EDGE, ready ? 2 : 1);
    text_c(&F_b24, KX(8.5) + KW(1.5) / 2, y + kh / 2 + 9, wf.field ? "Next" : "Join", pr ? BG0 : ready ? ACC : FAINT);
  }
#undef KX
#undef KW
}

static void layout_msg(int online) {
  int x0 = content_x0(online), cx = (x0 + CX1) / 2;
  header(online, "Wi-Fi");
  char nm[40], t[96], f[96];
  ssid_show(wf.ssid, wf.ssid_len, nm, sizeof nm);
  as_typed = 1;  // the network's name; buttons go back to capitals
  if (wf.mode == WS_JOIN) {
    int dots = (int)(now_s() * 2.5) % 4;
    snprintf(t, sizeof t, "Joining %s", nm);
    fit(&F_b40, t, CX1 - x0 - 100, f, sizeof f);
    if (L_draw) {
      int w = text_w(&F_b40, f);
      text(&F_b40, cx - w / 2 - 28, 270, f, INK);
      for (int i = 0; i < 3; i++) cv_disc(cx + w / 2 - 6 + i * 16, 262, 5, i < dots ? ACC : EDGE);
      text_c(&F_r24, cx, 318, "This can take up to half a minute.", SUB);
    }
    as_typed = 0;
    button(cx - 100, 380, 200, 64, T_JCANCEL, "Cancel", &F_b24, 0);
  } else if (wf.mode == WS_DONE) {
    snprintf(t, sizeof t, "Connected to %s", nm);
    fit(&F_b40, t, CX1 - x0 - 100, f, sizeof f);
    if (L_draw) {
      cv_disc(cx, 200, 34, OK);
      cv_line(cx - 15, 201, cx - 4, 212, 6, BG0), cv_line(cx - 4, 212, cx + 16, 190, 6, BG0);
      text_c(&F_b40, cx, 300, f, INK);
      snprintf(t, sizeof t, "Address %s", wf.ip);
      text_c(&F_r24, cx, 344, t, SUB);
    }
  } else {
    snprintf(t, sizeof t, "Couldn't join %s", nm);
    fit(&F_b40, t, CX1 - x0 - 100, f, sizeof f);
    if (L_draw) {
      cv_disc(cx, 200, 34, BAD);
      cv_line(cx - 12, 188, cx + 12, 212, 6, BG0), cv_line(cx + 12, 188, cx - 12, 212, 6, BG0);
      text_c(&F_b40, cx, 300, f, INK);
      text_c(&F_r24, cx, 344, wf.why, SUB);
    }
    as_typed = 0;
    button(cx - 230, 400, 220, 64, T_RETRY, wf.sec == SEC_OPEN ? "Try again" : "Edit password", &F_b24, 1);
    button(cx + 10, 400, 220, 64, T_TOLIST, "All networks", &F_b24, 0);
  }
  as_typed = 0;
}

// Splash before the first page: "Claude Nine". A cloud drifts in, an orange spark peeks
// out from behind it, ducks, then pops up like the sun and keeps turning; the wordmark
// rises in with a shimmer, and a status line says what the mirror is doing.
static int splash_ip;
static double splash_t0, splash_fake_t = -1;  // fake_t: the host test's clock
static double splash_t(void) {
  if (splash_fake_t >= 0) return splash_fake_t;
  if (!splash_t0) splash_t0 = now_s();
  return now_s() - splash_t0;
}
#define SPLASH_MIN 3.4  // seconds the splash holds even when the first page is already here
static col_t SPARK = {217, 119, 87}, SPARK_HI = {255, 196, 160}, CLOUD = {200, 213, 236}, CLOUD_SH = {150, 168, 204};
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double ease_out(double t) { t = clampd(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }
static double ease_back(double t) {  // overshoots, then settles
  t = clampd(t, 0, 1);
  const double c1 = 2.2, c3 = c1 + 1;
  return 1 + c3 * pow(t - 1, 3) + c1 * pow(t - 1, 2);
}
// Splash sprites, built once and freed with the canvases (wifi_release): the spark's glow, the
// Claude mark (splash_logo.h, 2x size, turned and sampled each frame) and the cloud's two
// coverage masks (shadow, cloud). Cuts a splash frame from ~40 ms to a few.
#include "splash_logo.h"
#define GLOW_R 113  // 66 * 1.7
#define SPK_R 76    // half the drawn spark box (the mark is 132 px across)
static uint8_t *glow_a, *logo_a;
#define CLD_W 320
#define CLD_H 160
#define CLD_OX 160  // mask x of the cloud's center line
#define CLD_OY 134  // mask y of the cloud's base line (the puffs underneath hang ~16 px below it)
static uint8_t *cld_a[2];
static void sprites_free(void) {
  free(glow_a), free(logo_a), free(cld_a[0]), free(cld_a[1]);
  glow_a = logo_a = cld_a[0] = cld_a[1] = NULL;
}
static float sd_rrect(float px, float py, float x, float y, float w, float h, float r) {  // signed distance
  float qx = fabsf(px - (x + w / 2)) - (w / 2 - r), qy = fabsf(py - (y + h / 2)) - (h / 2 - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
  return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}
static float smin(float a, float b, float k) {  // a soft union: the puffs melt into each other
  float h = k - fabsf(a - b);
  return (a < b ? a : b) - (h > 0 ? h * h / (4 * k) : 0);
}
static void sprites_build(void) {
  if (glow_a) return;
  int G = 2 * GLOW_R + 1;
  glow_a = malloc((size_t)G * G);
  for (int y = 0; y < G; y++)
    for (int x = 0; x < G; x++) {
      float d = sqrtf((float)((x - GLOW_R) * (x - GLOW_R) + (y - GLOW_R) * (y - GLOW_R))) / GLOW_R;
      glow_a[y * G + x] = d < 1 ? (uint8_t)(70 * (1 - d) * (1 - d)) : 0;
    }
  logo_a = malloc((size_t)LOGO_N * LOGO_N);
  for (size_t i = 0, o = 0; i + 1 < sizeof logo_rle; i += 2) memset(logo_a + o, logo_rle[i + 1], logo_rle[i]), o += logo_rle[i];
  // The cloud: puffs on top, a body, and smaller puffs underneath so the bottom is fluffy too.
  static const float P[][3] = {{-88, -28, 40}, {-28, -62, 62}, {48, -46, 50}, {98, -22, 32},
                               {-100, -14, 24}, {-54, -12, 28}, {-8, -14, 30}, {40, -13, 28}, {86, -16, 24}};
  for (int k = 0; k < 2; k++) {
    float oy = k ? 0 : 7;
    cld_a[k] = malloc((size_t)CLD_W * CLD_H);
    for (int y = 0; y < CLD_H; y++)
      for (int x = 0; x < CLD_W; x++) {
        float px = x + 0.5f - CLD_OX, py = y + 0.5f - CLD_OY, d = sd_rrect(px, py, -128, -44 + oy, 256, 26, 13);
        for (int i = 0; i < 9; i++) {
          float ex = px - P[i][0], ey = py - (P[i][1] + oy);
          d = smin(d, sqrtf(ex * ex + ey * ey) - P[i][2], 8);
        }
        cld_a[k][y * CLD_W + x] = d <= -0.5f ? 255 : d >= 0.5f ? 0 : (uint8_t)((0.5f - d) * 255);
      }
  }
}
// The glow, then the mark turned by rot, in one pass: each pixel samples the 2x mask
// (bilinear, fixed point) at its rotated position.
static void spark(double cx, double cy, double rot) {
  int G = 2 * GLOW_R + 1, icx = (int)lround(cx), icy = (int)lround(cy), gx = icx - GLOW_R, gy = icy - GLOW_R;
  float fx = (float)(cx - icx), fy = (float)(cy - icy);
  int c = (int)lroundf((float)cos(rot) * 2 * 65536), sn = (int)lroundf((float)sin(rot) * 2 * 65536), half = LOGO_N / 2 * 65536;
  for (int y = 0; y < G; y++) {
    int dy = y - GLOW_R, in_y = dy >= -SPK_R && dy < SPK_R;
    for (int x = 0; x < G; x++) {
      int a = glow_a[y * G + x], dx = x - GLOW_R;
      if (in_y && dx >= -SPK_R && dx < SPK_R) {
        float px = dx + 0.5f - fx, py = dy + 0.5f - fy;  // the screen pixel, from the spark's center
        int u = (int)(c * px + sn * py) + half - 32768, v = (int)(-sn * px + c * py) + half - 32768;  // 16.16, into the mask
        int ui = u >> 16, vi = v >> 16;
        if (ui >= 0 && vi >= 0 && ui < LOGO_N - 1 && vi < LOGO_N - 1) {
          const uint8_t *m = logo_a + vi * LOGO_N + ui;
          int wu = (u >> 8) & 255, wv = (v >> 8) & 255;
          int top = m[0] * (256 - wu) + m[1] * wu, bot = m[LOGO_N] * (256 - wu) + m[LOGO_N + 1] * wu;
          int k = (top * (256 - wv) + bot * wv) >> 16;
          if (k) a = a + k - a * k / 255;
        }
      }
      if (a) cv_blend(gx + x, gy + y, SPARK, a);
    }
  }
}
static void cloud(double cx, double cy, double fade) {  // about 300 x 145; (cx, cy) the middle of its base line
  static col_t SKY = {15, 24, 44};  // fade in by color, not opacity: overlapping puffs would show seams
  int ox = (int)lround(cx) - CLD_OX, oy = (int)lround(cy) - CLD_OY;
  for (int k = 0; k < 2; k++) {  // a darker copy underneath for depth, then the cloud
    const uint8_t *full = k ? CLOUD : CLOUD_SH;
    uint8_t c[3];
    for (int i = 0; i < 3; i++) c[i] = (uint8_t)(SKY[i] + (full[i] - SKY[i]) * fade);
    for (int y = 0; y < CLD_H; y++)
      for (int x = 0; x < CLD_W; x++) {
        uint8_t a = cld_a[k][y * CLD_W + x];
        if (a) cv_blend(ox + x, oy + y, c, a);
      }
  }
}
// The wordmark with a band of light sliding across it (sx: the band's x).
static void text_shimmer(const face_t *f, int x, int base, const char *s, double sx) {
  for (; *s; s++) {
    const ui_glyph_t *g = &f->d->g[glyph_of((unsigned char)*s)];
    if (f->a && *s != ' ')
      for (int k = 0; k < g->w; k++) {
        double b = clampd(1 - fabs(x + g->l + k - sx) / 70, 0, 1);
        uint8_t c[3];
        for (int i = 0; i < 3; i++) c[i] = (uint8_t)(INK[i] + (SPARK_HI[i] - INK[i]) * b);
        for (int y = 0; y < f->d->h; y++) cv_blend(x + g->l + k, base - f->d->base + y, c, f->a[(size_t)y * f->aw + g->x + k]);
      }
    x += g->adv;
  }
}
// After the first frame only the parts that change are repainted, each in its own box, and
// only those boxes go to the screen (wf_rect): spark + cloud every frame, the wordmark while
// it fades in or the light sweeps over it, the status line when its dots tick.
static int splash_full = 1;  // next frame repaints the whole screen
#define WF_RECTS 4
static int wf_nrect, wf_rect[WF_RECTS][4];
static void splash_bg(int x0, int y0, int x1, int y1) {  // the pages' background gradient
  for (int y = y0; y < y1; y++) {
    uint8_t c[3] = {(uint8_t)(17 - 6 * y / LH), (uint8_t)(28 - 11 * y / LH), (uint8_t)(50 - 18 * y / LH)};
    cv_fill(x0, y, x1 - x0, 1, c);
  }
}
static void splash_part(int x0, int y0, int x1, int y1) {
  splash_bg(x0, y0, x1, y1);
  if (wf_nrect < WF_RECTS) wf_rect[wf_nrect][0] = x0, wf_rect[wf_nrect][1] = y0, wf_rect[wf_nrect][2] = x1 - x0, wf_rect[wf_nrect][3] = y1 - y0, wf_nrect++;
}
static void layout_splash(void) {
  double t = splash_t(), cx = LW / 2, base = 262;  // base: the cloud's flat bottom
  static int last_word = -1, last_status = -1, last_button = -1;
  int button_on = !splash_ip && t > 2.6;
  if (L_draw) {
    sprites_build();
    wf_nrect = 0;
    double wt = ease_out((t - 2.1) / 0.7), st = ease_out((t - 2.6) / 0.5);
    double sweep = fmod(t - 2.3, 3.2) / 1.1;  // one pass of light every 3.2 s
    int shimmer = t > 2.3 && sweep >= 0 && sweep <= 1;
    // what the wordmark and status look like now: repaint them only when that changes
    int word = wt <= 0 ? 0 : wt < 1 || shimmer ? (int)(t * 1000) : 1;
    const char *msg = splash_ip ? "Loading the dashboard" : "Connecting to Wi-Fi";
    int dots = (int)(t * 2.5) % 4, status = st <= 0 ? 0 : st < 1 ? (int)(t * 1000) : 2 + dots + 8 * splash_ip;
    if (splash_full) splash_bg(0, 0, LW, LH), last_word = last_status = last_button = -1;
    else splash_part((int)cx - 200, 16, (int)cx + 200, 290);  // spark and cloud (the cloud hangs to ~285)
    // The spark: hidden behind the cloud, peeks (0.7 s), ducks (1.5 s), pops up (1.9 s), then turns and bobs.
    double peek = 300 - 106 * ease_out((t - 0.7) / 0.5), duck = 20 * ease_out((t - 1.5) / 0.25);
    double pop = ease_back((t - 1.9) / 0.9), sy = peek + duck - (peek + duck - 140) * pop;
    if (t > 2.8) sy = 140 + 4 * sin((t - 2.8) * 1.6);
    double wig = t < 1.5 ? 0.18 * sin(t * 14) * clampd((t - 0.8) * 3, 0, 1) : 0;  // a cheeky wiggle while peeking
    double rot = wig + (t > 1.9 ? (t - 1.9) * 0.35 + 0.5 * ease_out((t - 1.9) / 0.9) : 0);
    cv_clip_y = (int)base - 12;  // inside the cloud's body, above the dips between the puffs underneath
    if (t > 0.6) spark(cx + 42, sy, rot);
    cv_clip_y = LH;
    cloud(cx - 16 + 10 * (1 - ease_out(t / 0.8)) + 3 * sin(t * 0.9), base, ease_out(t / 0.6));
    if (word != last_word) {
      if (!splash_full) splash_part((int)cx - 330, 290, (int)cx + 330, 398);
      if (wt > 0) {
        const char *name = "Claude Nine";
        cv_alpha = (int)(255 * wt);
        text_shimmer(&F_b76, (int)(cx - text_w(&F_b76, name) / 2), (int)(372 + 18 * (1 - wt)), name, shimmer ? cx - 330 + 660 * sweep : -999);
      }
      last_word = word;
    }
    if (status != last_status) {
      if (!splash_full) splash_part((int)cx - 260, 402, (int)cx + 260, 440);
      if (st > 0) {
        cv_alpha = (int)(255 * st);
        int w = text_w(&F_r24, msg);
        text(&F_r24, (int)(cx - w / 2 - 24), 428, msg, SUB);
        for (int i = 0; i < 3; i++) cv_disc(cx + w / 2 - 12 + i * 13, 421, 4, i < dots ? ACC : EDGE);
      }
      last_status = status;
    }
    cv_alpha = 255;
    if (button_on != last_button && !splash_full) splash_part(LW / 2 - 160, 468, LW / 2 + 160, 548);
  }
  // Hit testing (L_draw 0) always; drawing only into a repainted box (redrawing over itself would
  // darken its antialiased edges).
  if (button_on && (!L_draw || splash_full || button_on != last_button)) button(LW / 2 - 150, 476, 300, 64, T_SPLASH, "Choose a network", &F_b24, 0);
  if (L_draw) last_button = button_on;
}

static int layout(int mode, int online, int draw, int hx, int hy) {  // call with wf_mu held
  L_draw = draw, L_hx = hx, L_hy = hy, L_hit = T_NONE;
  if (mode < 0) layout_splash();
  else if (wf.mode == WS_LIST) touch_quiet = 0, layout_list(online);
  else if (wf.mode == WS_KEYS) layout_keys(online);
  else touch_quiet = 0, layout_msg(online);
  return L_hit;
}

// Draw the screen into the canvas over bg (the Worker's Wi-Fi page: rail and tabs), or a
// plain background when offline. Returns 1 with the changed rectangle when there is
// something to show; the includer blits wcv there and presents.
static unsigned wf_shown_gen = ~0u;
static int wf_shown_mode = -9, wf_shown_online = -1, wf_shown_tick = -1;
// The canvases only exist while the splash or the Wi-Fi screen is up (main thread).
static void wifi_release(void) {
  free(wcv), free(wcv_prev);
  wcv = wcv_prev = NULL;
  sprites_free();
}

static int wifi_render(const uint8_t *bg, int bgw, int bgh, int online, int splash, int force, int *rx, int *ry, int *rw, int *rh) {
  if (!wcv && !(wcv = malloc((size_t)LW * LH * 3))) return 0;
  if (!wcv_prev && !splash) wcv_prev = malloc((size_t)LW * LH * 3), force = 1;
  pthread_mutex_lock(&wf_mu);
  int mode = splash ? -1 : wf.mode, on = online && bg && bgw == LW && bgh == LH;
  // The splash animates (~20 frames a second while it moves); the join screen's dots tick slower.
  // Splash: 60 fps through the intro, then 30 for the slow turn and bob (the pan waits for vsync).
  int tick = mode < 0 ? (int)(splash_t() < 4.2 ? splash_t() * 60 : 4.2 * 60 + (splash_t() - 4.2) * 30) : mode == WS_JOIN ? (int)(now_s() * 2.5) : 0;
  if (!force && wf.gen == wf_shown_gen && mode == wf_shown_mode && on == wf_shown_online && tick == wf_shown_tick) {
    pthread_mutex_unlock(&wf_mu);
    return 0;
  }
  int full = force || mode != wf_shown_mode || (mode >= 0 && !wcv_prev);
  splash_full = full;
  if (mode < 0) {}  // the splash repaints its own background (only its box, after the first frame)
  else if (on) memcpy(wcv, bg, (size_t)LW * LH * 3);
  else cv_fill(0, 0, LW, LH, BG0);
  layout(mode, on, 1, -1, -1);
  wf_shown_gen = wf.gen, wf_shown_mode = mode, wf_shown_online = on, wf_shown_tick = tick;
  pthread_mutex_unlock(&wf_mu);
  if (mode < 0 && !full) return wf_nrect > 0;  // the splash's boxes are in wf_rect; wcv_prev isn't needed
  wf_nrect = 0;
  int x0 = LW, y0 = LH, x1 = 0, y1 = 0, sx0 = 0, sx1 = LW, sy0 = 0, sy1 = LH;
  if (full) {
    x0 = y0 = 0, x1 = LW, y1 = LH;
  } else {
    for (int y = sy0; y < sy1; y++) {
      const uint8_t *a = wcv + ((size_t)y * LW + sx0) * 3, *b = wcv_prev + ((size_t)y * LW + sx0) * 3;
      size_t n = (size_t)(sx1 - sx0) * 3;
      if (!memcmp(a, b, n)) continue;
      int l = 0, r = (int)n - 1;
      while (a[l] == b[l]) l++;
      while (a[r] == b[r]) r--;
      if (sx0 + l / 3 < x0) x0 = sx0 + l / 3;
      if (sx0 + r / 3 + 1 > x1) x1 = sx0 + r / 3 + 1;
      if (y < y0) y0 = y;
      y1 = y + 1;
    }
  }
  if (wcv_prev) {
    if (full) memcpy(wcv_prev, wcv, (size_t)LW * LH * 3);
    else
      for (int y = y0; y < y1; y++) memcpy(wcv_prev + ((size_t)y * LW + x0) * 3, wcv + ((size_t)y * LW + x0) * 3, (size_t)(x1 - x0) * 3);
  }
  if (x1 <= x0) return 0;
  *rx = x0, *ry = y0, *rw = x1 - x0, *rh = y1 - y0;
  wf_rect[0][0] = x0, wf_rect[0][1] = y0, wf_rect[0][2] = x1 - x0, wf_rect[0][3] = y1 - y0, wf_nrect = 1;
  return 1;
}

static void key_press(int id) {  // with wf_mu held
  char *v = wf.field ? wf.ssid : wf.pass;
  size_t cap = wf.field ? 32 : 63, l = wf.field ? (size_t)wf.ssid_len : strlen(wf.pass);
  if (id >= T_KEY || id == T_SPACE) {
    char c = id == T_SPACE ? ' ' : (char)(id - T_KEY);
    if (!wf.sym && (wf.shift || wf.caps) && c >= 'a' && c <= 'z') c -= 32;
    if (l < cap) v[l] = c, v[l + 1] = 0;
    if (wf.field) wf.ssid_len = (int)strlen(wf.ssid);
    if (wf.shift && !wf.caps) wf.shift = 0;
  } else if (id == T_BACK) {
    if (l) v[l - 1] = 0;
    if (wf.field) wf.ssid_len = (int)strlen(wf.ssid);
  } else if (id == T_SHIFT) {
    double t = now_s();
    if (wf.caps) wf.caps = wf.shift = 0;
    else if (wf.shift && t - wf.shift_t < 0.45) wf.caps = 1;
    else wf.shift = !wf.shift;
    wf.shift_t = t;
  } else if (id == T_SYM) {
    wf.sym = !wf.sym;
  } else if (id == T_SHOW) {
    wf.show = !wf.show;
  }
}

static void start_join(void) {  // with wf_mu held
  wf.mode = WS_JOIN, wf.shift = wf.caps = wf.sym = 0;
  wf_post(JOB_JOIN);
}

static void act(int id) {  // with wf_mu held
  if (id == T_SPLASH) return;
  if (id == T_SCAN) wf_post(JOB_SCAN);
  else if (id == T_PREV && wf.page > 0) wf.page--;
  else if (id == T_NEXT && (wf.page + 1) * 7 < wf.nn) wf.page++;
  else if (id == T_CLOSE) wf.close_req = 1;
  else if (id == T_OTHER) {
    wf.mode = WS_KEYS, wf.field = 1, wf.ssid[0] = 0, wf.ssid_len = 0, wf.pass[0] = 0, wf.sec = SEC_PSK, wf.saved = 0, wf.show = 0;
  } else if (id >= T_NET && id < T_NET + WF_MAXN && id - T_NET < wf.nn) {
    wnet_t *n = &wf.net[id - T_NET];
    memcpy(wf.ssid, n->ssid, sizeof wf.ssid), wf.ssid_len = n->len, wf.sec = n->sec, wf.saved = n->saved;
    wf.pass[0] = 0, wf.field = 0, wf.show = 0;
    if (n->cur) return;  // already on it
    if (n->saved || n->sec == SEC_OPEN) start_join();
    else wf.mode = WS_KEYS;
  } else if (id == T_CANCEL) {
    wf.mode = WS_LIST, memset(wf.pass, 0, sizeof wf.pass);
  } else if (id == T_JOIN) {
    if (wf.field) wf.field = 0, wf.saved = 0;  // hidden network: now its password (empty = open)
    else start_join();
  } else if (id == T_JCANCEL) {
    wf_abort = 1, wf.mode = WS_LIST, wf_post(JOB_SCAN);
  } else if (id == T_RETRY) {
    if (wf.sec == SEC_OPEN) start_join();
    else wf.saved = 0, wf.field = 0, wf.mode = WS_KEYS;
  } else if (id == T_TOLIST) {
    wf.mode = WS_LIST, memset(wf.pass, 0, sizeof wf.pass), wf_post(JOB_SCAN);
  } else {
    key_press(id);
  }
}

// Touch on the Wi-Fi screen (splash: the boot screen). Returns 1 if it was ours; online,
// the rail, tabs and cog (above y 80 or left of the content) fall through to the layout.
static int wifi_touch(int ev, int x, int y, int online, int splash) {
  pthread_mutex_lock(&wf_mu);
  int mode = splash ? -1 : wf.mode;
  int ours = splash || !online || (x >= content_x0(1) - 20 && y >= 76);
  if (!ours) {
    if (wf.press != -1) wf.press = -1, wf.gen++;
    pthread_mutex_unlock(&wf_mu);
    return 0;
  }
  int hit = layout(mode, online, 0, x, y), taken = -1;
  wf.touched = now_s();
  if (ev & TOUCH_DOWN) wf.down = hit;
  if ((ev & TOUCH_MOVE) && wf.mode == WS_KEYS && hit >= T_KEY) wf.down = hit;  // slide across keys
  int press = (ev & TOUCH_UP) ? -1 : wf.down == hit ? hit : -1;
  if ((ev & TOUCH_UP) && wf.down == hit && hit != T_NONE) taken = hit;
  if (ev & TOUCH_UP) wf.down = -1;
  if (press != wf.press) wf.press = press, wf.gen++;
  if (taken >= 0) act(taken), wf.gen++, touch_quiet = wf.mode == WS_KEYS;
  pthread_mutex_unlock(&wf_mu);
  return taken == T_SPLASH ? 2 : 1;  // 2: open the Wi-Fi screen from the splash
}

// Once a frame while the screen is open: status refresh and the timed close after a join.
// Returns 1 when the screen should close.
static int wifi_tick(int has_ip) {
  double t = now_s();
  pthread_mutex_lock(&wf_mu);
  if (t >= wf.status_at && wf.mode != WS_JOIN) wf.status_at = t + 3, wf_post(JOB_STATUS);
  if (wf.mode == WS_DONE && t >= wf.done_at) wf.close_req = 1;
  if (wf.auto_open && has_ip && wf.mode == WS_LIST && t - wf.touched > 20) wf.close_req = 1;  // it came back by itself
  int c = wf.close_req;
  pthread_mutex_unlock(&wf_mu);
  return c;
}
