// DU3210 dashboard client: fetch the page PNG from the Worker over plain HTTP,
// draw it on /dev/fb0, switch pages on taps in the nav rail, and hand newer
// firmware images on the SD card to the stock updater.
//
// Static musl armhf build (see build.sh). Settings come from the environment:
//   DASH_URL      http://host[:port]   (required)
//   DASH_REFRESH  seconds between refreshes (default 30)
//   DASH_ROTATE   0/90/180/270 to override the automatic framebuffer rotation
//   DASH_TOUCH    "swap", "invx", "invy" (comma list) to fix touch orientation
//   DASH_SD       SD mount point for firmware updates (default /mnt/extsd)
//   DASH_RADAR_MS ms per radar frame (default 300); the newest frame holds 2 s
//   DASH_KEY      dashboard key, sent with Worker requests (needed for the Claude and Music data)
// Settings chosen on the Settings page (font) are kept in /etc/dash/settings, with a copy
// on the SD card (dash/settings) that is restored after a firmware update clears /etc.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"

#define LW 1600
#define LH 600
#define MAX_BODY (6 << 20)

static void logf_(const char *fmt, ...) {
  time_t t = time(NULL);
  struct tm tm;
  localtime_r(&t, &tm);
  fprintf(stderr, "%02d:%02d:%02d ", tm.tm_hour, tm.tm_min, tm.tm_sec);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
}

static double now_s(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

// ---------------------------------------------------------------- framebuffer
static struct {
  int fd, rot;
  struct fb_var_screeninfo v;
  struct fb_fix_screeninfo f;
  uint8_t *mem, *vis;
  size_t len;
} fb;
static int g2d_swizzle = -1;  // see pack()

// Allwinner sunxi fb ioctls, as used by the stock app.
#define FBIO_CACHE_SYNC 0x4630
#define FBIO_ENABLE_CACHE 0x4631
static int stock_present(void) {
  const char *m = getenv("DASH_PRESENT");
  return m && !strcmp(m, "stock");
}

static int fb_open(void) {
  fb.fd = open("/dev/fb0", O_RDWR);
  if (fb.fd < 0) return logf_("open /dev/fb0: %s", strerror(errno)), -1;
  if (ioctl(fb.fd, FBIOGET_VSCREENINFO, &fb.v) || ioctl(fb.fd, FBIOGET_FSCREENINFO, &fb.f))
    return logf_("fb ioctl: %s", strerror(errno)), -1;
  logf_("fb0 %ux%u virt %ux%u off %u,%u bpp %u line %u smem %u  R%u/%u G%u/%u B%u/%u A%u/%u",
        fb.v.xres, fb.v.yres, fb.v.xres_virtual, fb.v.yres_virtual, fb.v.xoffset, fb.v.yoffset,
        fb.v.bits_per_pixel, fb.f.line_length, fb.f.smem_len, fb.v.red.offset, fb.v.red.length,
        fb.v.green.offset, fb.v.green.length, fb.v.blue.offset, fb.v.blue.length,
        fb.v.transp.offset, fb.v.transp.length);
  fb.len = fb.f.smem_len;
  if (stock_present()) {  // as the stock app does before mapping
    unsigned long on[2] = {1, 0};
    if (ioctl(fb.fd, FBIO_ENABLE_CACHE, on)) logf_("FBIO_ENABLE_CACHE: %s", strerror(errno));
  }
  fb.mem = mmap(NULL, fb.len, PROT_READ | PROT_WRITE, MAP_SHARED, fb.fd, 0);
  if (fb.mem == MAP_FAILED) return logf_("fb mmap: %s", strerror(errno)), -1;
  ioctl(fb.fd, FBIOBLANK, FB_BLANK_UNBLANK);
  if (fb.v.yoffset || fb.v.xoffset) {  // show the first buffer, where we draw
    fb.v.xoffset = fb.v.yoffset = 0;
    if (ioctl(fb.fd, FBIOPAN_DISPLAY, &fb.v)) logf_("pan: %s", strerror(errno));
  }
  fb.vis = fb.mem;
  {
    const char *m = getenv("DASH_PRESENT"), *z = getenv("DASH_SWIZZLE");
    int rot_sw = !m || !strcmp(m, "dirty") || !strcmp(m, "stock");
    (void)rot_sw;
    g2d_swizzle = z ? atoi(z) : 0;
    if (g2d_swizzle) logf_("g2d swizzle on");
  }
  const char *r = getenv("DASH_ROTATE");
  fb.rot = r ? atoi(r) : (fb.v.xres < fb.v.yres ? 90 : 0);
  logf_("rotation %d", fb.rot);
  return 0;
}

// DASH_SWIZZLE=1 writes pixels as B<<24|G<<16|R<<8|0xff. Not needed on the DU3210: a
// byte-level test card showed the panel takes plain ARGB8888 through the rotation.
static inline uint32_t pack(uint8_t r, uint8_t g, uint8_t b) {
  if (g2d_swizzle > 0) return (uint32_t)b << 24 | (uint32_t)g << 16 | (uint32_t)r << 8 | 0xff;
  const struct fb_var_screeninfo *v = &fb.v;
  uint32_t p = ((uint32_t)(r >> (8 - v->red.length)) << v->red.offset) |
               ((uint32_t)(g >> (8 - v->green.length)) << v->green.offset) |
               ((uint32_t)(b >> (8 - v->blue.length)) << v->blue.offset);
  if (v->transp.length) p |= ((1u << v->transp.length) - 1) << v->transp.offset;
  return p;
}

static inline void put(unsigned x, unsigned y, uint32_t p) {
  if (x >= fb.v.xres || y >= fb.v.yres) return;
  uint8_t *d = fb.vis + (size_t)y * fb.f.line_length + (size_t)x * (fb.v.bits_per_pixel / 8);
  switch (fb.v.bits_per_pixel) {
    case 32: *(uint32_t *)d = p; break;
    case 16: *(uint16_t *)d = (uint16_t)p; break;
    case 24: d[0] = p; d[1] = p >> 8; d[2] = p >> 16; break;
  }
}

// Map a logical 1600x600 point to the physical framebuffer.
static inline void plot(int x, int y, uint32_t p) {
  switch (fb.rot) {
    case 90: put(fb.v.xres - 1 - y, x, p); break;
    case 180: put(fb.v.xres - 1 - x, fb.v.yres - 1 - y, p); break;
    case 270: put(y, fb.v.yres - 1 - x, p); break;
    default: put(x, y, p);
  }
}

__attribute__((unused)) static void blit_rgba(const uint8_t *img, int w, int h) {
  int ox = (LW - w) / 2, oy = (LH - h) / 2;
  for (int y = 0; y < h; y++) {
    const uint8_t *s = img + (size_t)y * w * 4;
    for (int x = 0; x < w; x++, s += 4) plot(ox + x, oy + y, pack(s[0], s[1], s[2]));
  }
}

static void blit_rgb(const uint8_t *img, int w, int h) {
  int ox = (LW - w) / 2, oy = (LH - h) / 2;
  for (int y = 0; y < h; y++) {
    const uint8_t *s = img + (size_t)y * w * 3;
    for (int x = 0; x < w; x++, s += 3) plot(ox + x, oy + y, pack(s[0], s[1], s[2]));
  }
}

static void fill(int x0, int y0, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
  uint32_t p = pack(r, g, b);
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++) plot(x, y, p);
}

// The kernel's rotation_sw "checkout" only swaps the layer's screen window (x<->y,
// w<->h) instead of restoring it, then rotates it again. Starting from the window the
// fb driver sets up (0,0,600,1600 on this panel) that alternates between two wrong
// windows, one pan to the next, and only the first 600 columns ever show.
// (0,0,600,1600) after rotation is a fixed point of that cycle, so put it there once
// through /dev/disp (DISP_LAYER_GET/SET_CONFIG, struct disp_layer_config: screen_win
// at +8, channel +0xc4, layer +0xc8, 0xd0 bytes) and check it before each frame.
#define DISP_LAYER_SET_CONFIG 0x47
#define DISP_LAYER_GET_CONFIG 0x48
static void fix_layer_window(void) {
  static int disp = -2;
  if (disp == -2 && (disp = open("/dev/disp", O_RDWR)) < 0) logf_("open /dev/disp: %s", strerror(errno));
  if (disp < 0) return;
  uint8_t cfg[0xd0] __attribute__((aligned(8)));
  memset(cfg, 0, sizeof cfg);
  *(uint32_t *)(cfg + 0xc4) = getenv("DASH_LAYER_CH") ? atoi(getenv("DASH_LAYER_CH")) : 2;
  unsigned long a[4] = {0, (unsigned long)cfg, 1, 0};
  if (ioctl(disp, DISP_LAYER_GET_CONFIG, a)) return;
  int32_t *w = (int32_t *)(cfg + 8);
  int32_t want[4] = {0, 0, (int32_t)fb.v.yres, (int32_t)fb.v.xres};
  if (!cfg[0xc0] || !memcmp(w, want, sizeof want)) return;
  logf_("layer window %d,%d,%d,%d -> %d,%d,%d,%d", w[0], w[1], w[2], w[3], want[0], want[1], want[2], want[3]);
  memcpy(w, want, sizeof want);
  if (ioctl(disp, DISP_LAYER_SET_CONFIG, a)) logf_("DISP_LAYER_SET_CONFIG: %s", strerror(errno));
}

// Hand the finished frame to the display. The panel is a 600x1600 portrait MIPI panel
// and the kernel's disp rotation_sw turns the 1600x600 fb into it, but only the dirty
// rectangle, which it reads from var.reserved[0..3] = x, y, w, h on FBIOPAN_DISPLAY
// (what sdvcam's sunxifb flush does). A pan with an empty rectangle leaves the layer
// unrotated: the panel shows the fb clipped to its top 600 lines (the striped picture).
// DASH_PRESENT: dirty (default), stock (dirty + the stock app's fb cache ioctls),
// pan, put, none.
static void present(void) {
  const char *m = getenv("DASH_PRESENT");
  if (!m) m = "dirty";
  struct fb_var_screeninfo v = fb.v;
  v.xoffset = v.yoffset = 0;
  if (!strcmp(m, "dirty") || !strcmp(m, "stock")) {
    if (!strcmp(m, "stock")) {
      unsigned long sync[2] = {(unsigned long)fb.mem, (unsigned long)fb.v.yres * fb.f.line_length};
      if (ioctl(fb.fd, FBIO_CACHE_SYNC, sync)) logf_("FBIO_CACHE_SYNC: %s", strerror(errno));
    }
    if (fb.v.xres > fb.v.yres) fix_layer_window();
    // DASH_DIRTY="x,y,w,h[;x,y,w,h...]" overrides the rectangle(s); one pan each.
    const char *d = getenv("DASH_DIRTY");
    if (!d || !*d) {
      v.reserved[0] = 0, v.reserved[1] = 0, v.reserved[2] = fb.v.xres, v.reserved[3] = fb.v.yres;
      if (ioctl(fb.fd, FBIOPAN_DISPLAY, &v)) logf_("pan: %s", strerror(errno));
      return;
    }
    while (*d) {
      unsigned r[4] = {0};
      if (sscanf(d, "%u,%u,%u,%u", &r[0], &r[1], &r[2], &r[3]) != 4) break;
      for (int i = 0; i < 4; i++) v.reserved[i] = r[i];
      if (ioctl(fb.fd, FBIOPAN_DISPLAY, &v)) logf_("pan %u,%u,%u,%u: %s", r[0], r[1], r[2], r[3], strerror(errno));
      d = strchr(d, ';');
      if (!d) break;
      d++;
    }
  } else if (!strcmp(m, "pan")) {
    if (ioctl(fb.fd, FBIOPAN_DISPLAY, &v)) logf_("pan: %s", strerror(errno));
  } else if (!strcmp(m, "put")) {
    v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
    if (ioctl(fb.fd, FBIOPUT_VSCREENINFO, &v)) logf_("put: %s", strerror(errno));
  }
}

// Small status dot in the top-left corner (inside the rail): amber = fetch failing.
static void status_dot(int bad) {
  if (bad) fill(8, 8, 14, 14, 245, 158, 11);
}

// ---------------------------------------------------------------- http
static char host[128], port[8] = "80";

static int parse_url(const char *u) {
  if (strncmp(u, "http://", 7)) return -1;
  u += 7;
  const char *end = strchr(u, '/');
  size_t n = end ? (size_t)(end - u) : strlen(u);
  if (n == 0 || n >= sizeof host) return -1;
  memcpy(host, u, n);
  host[n] = 0;
  char *c = strchr(host, ':');
  if (c) {
    *c = 0;
    snprintf(port, sizeof port, "%s", c + 1);
  }
  return 0;
}

static char key_q[80];  // "&key=..." from DASH_KEY, or empty

// GET path; returns body (malloc'd) and its length, or NULL.
static uint8_t *http_get(const char *path, size_t *outlen) {
  struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *ai = NULL;
  int e = getaddrinfo(host, port, &hints, &ai);
  if (e) return logf_("dns %s: %s", host, gai_strerror(e)), NULL;
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct timeval tv = {15, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  if (connect(s, ai->ai_addr, ai->ai_addrlen)) {
    logf_("connect: %s", strerror(errno));
    freeaddrinfo(ai);
    close(s);
    return NULL;
  }
  freeaddrinfo(ai);
  char req[1024];
  // The key goes on Worker pages and actions, not on the radar frames (shared edge cache).
  int keyed = *key_q && strncmp(path, "/radar/", 7);
  int n = snprintf(req, sizeof req,
                   "GET %s%s%s HTTP/1.0\r\nHost: %s\r\nUser-Agent: du3210-dash/1\r\nAccept: */*\r\nConnection: close\r\n\r\n",
                   path, keyed ? (strchr(path, '?') ? "" : "?") : "", keyed ? (strchr(path, '?') ? key_q : key_q + 1) : "", host);
  if (n >= (int)sizeof req) return logf_("path too long"), close(s), NULL;
  if (write(s, req, n) != n) return logf_("send failed"), close(s), NULL;
  size_t cap = 256 << 10, len = 0;
  uint8_t *buf = malloc(cap);
  for (;;) {
    if (len == cap) {
      if (cap >= MAX_BODY) break;
      cap *= 2;
      buf = realloc(buf, cap);
    }
    ssize_t r = read(s, buf + len, cap - len);
    if (r <= 0) break;
    len += r;
  }
  close(s);
  uint8_t *hdr_end = memmem(buf, len, "\r\n\r\n", 4);
  if (!hdr_end || len < 12 || memcmp(buf + 9, "200", 3)) {
    logf_("http %s: bad response (%zu bytes) %.12s", path, len, (char *)buf);
    free(buf);
    return NULL;
  }
  size_t hl = hdr_end + 4 - buf;
  int chunked = memmem(buf, hl, "chunked", 7) != NULL;
  size_t blen = len - hl;
  memmove(buf, buf + hl, blen);
  if (chunked) {  // HTTP/1.0 shouldn't be chunked, but be safe
    size_t r = 0, w = 0;
    while (r < blen) {
      unsigned long sz = strtoul((char *)buf + r, NULL, 16);
      uint8_t *nl = memmem(buf + r, blen - r, "\r\n", 2);
      if (!nl || sz == 0) break;
      r = nl + 2 - buf;
      if (r + sz > blen) break;
      memmove(buf + w, buf + r, sz);
      w += sz;
      r += sz + 2;
    }
    blen = w;
  }
  *outlen = blen;
  return buf;
}

// ---------------------------------------------------------------- tap layout
#define MAXT 32
typedef struct { int x, y, w, h; char page[40], only[24]; } tap_t;  // only: active on that page
static tap_t taps[MAXT];
static int ntaps;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;  // guards taps and the fetch state below
static struct { char page[24]; int s; } refresh_hint[8];  // per-page refresh, from the layout
static int nhints;

static void load_layout(void) {
  size_t n;
  char *b = (char *)http_get("/layout.txt?v=3", &n);
  if (!b) return;
  b = realloc(b, n + 1);
  b[n] = 0;
  tap_t t[MAXT];
  struct { char page[24]; int s; } hint[8];
  int k = 0, nh = 0;
  char *save = NULL;
  for (char *line = strtok_r(b, "\n", &save); line && k < MAXT; line = strtok_r(NULL, "\n", &save)) {
    if (line[0] == '!') {  // "! refresh PAGE SECONDS"
      if (nh < 8 && sscanf(line, "! refresh %23s %d", hint[nh].page, &hint[nh].s) == 2 && hint[nh].s >= 2) nh++;
      continue;
    }
    if (t[k].only[0] = 0, sscanf(line, "%d %d %d %d %39s %23s", &t[k].x, &t[k].y, &t[k].w, &t[k].h, t[k].page, t[k].only) >= 5) k++;
  }
  free(b);
  if (!k) return;
  pthread_mutex_lock(&mu);
  memcpy(taps, t, sizeof t[0] * k);
  ntaps = k;
  memcpy(refresh_hint, hint, sizeof hint[0] * nh);
  nhints = nh;
  pthread_mutex_unlock(&mu);
  logf_("layout: %d tap regions", k);
}

// The target of a tap at x,y on page cur (NULL = any page): page-only rows come first.
static const char *tap_on(int x, int y, const char *cur) {
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < ntaps; i++) {
      if (pass == 0 ? !taps[i].only[0] || !cur || strcmp(taps[i].only, cur) : taps[i].only[0] != 0) continue;
      if (x >= taps[i].x && x < taps[i].x + taps[i].w && y >= taps[i].y && y < taps[i].y + taps[i].h)
        return taps[i].page;
    }
  return NULL;
}
__attribute__((unused)) static const char *tap_page(int x, int y) { return tap_on(x, y, NULL); }

// ---------------------------------------------------------------- touch
static struct {
  int fd, xmin, xmax, ymin, ymax, swap, invx, invy, x, y, down;
} ts = {.fd = -1};

static void touch_open(void) {
  for (int i = 0; i < 12; i++) {
    char p[32], name[96] = "";
    snprintf(p, sizeof p, "/dev/input/event%d", i);
    int fd = open(p, O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;
    ioctl(fd, EVIOCGNAME(sizeof name), name);
    struct input_absinfo ax, ay;
    int mt = !ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) && ax.maximum > 0;
    if (!mt && !(!ioctl(fd, EVIOCGABS(ABS_X), &ax) && ax.maximum > 0)) {
      close(fd);
      continue;
    }
    ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_Y : ABS_Y), &ay);
    ts.fd = fd;
    ts.xmin = ax.minimum, ts.xmax = ax.maximum, ts.ymin = ay.minimum, ts.ymax = ay.maximum;
    logf_("touch %s \"%s\" x %d..%d y %d..%d", p, name, ts.xmin, ts.xmax, ts.ymin, ts.ymax);
    const char *o = getenv("DASH_TOUCH");
    if (o) ts.swap = !!strstr(o, "swap"), ts.invx = !!strstr(o, "invx"), ts.invy = !!strstr(o, "invy");
    else ts.swap = (ts.xmax - ts.xmin) < (ts.ymax - ts.ymin);  // portrait-native panel
    return;
  }
  logf_("no touchscreen found");
}

// Returns 1 and sets *lx,*ly (logical coords) when a tap is released.
static int touch_read(int *lx, int *ly) {
  struct input_event ev[32];
  ssize_t n = read(ts.fd, ev, sizeof ev);
  int tapped = 0;
  for (int i = 0; i < n / (ssize_t)sizeof ev[0]; i++) {
    struct input_event *e = &ev[i];
    if (e->type == EV_ABS) {
      if (e->code == ABS_MT_POSITION_X || e->code == ABS_X) ts.x = e->value;
      else if (e->code == ABS_MT_POSITION_Y || e->code == ABS_Y) ts.y = e->value;
      else if (e->code == ABS_MT_TRACKING_ID) {
        if (e->value < 0 && ts.down) tapped = 1, ts.down = 0;
        else if (e->value >= 0) ts.down = 1;
      }
    } else if (e->type == EV_KEY && e->code == BTN_TOUCH) {
      if (e->value) ts.down = 1;
      else if (ts.down) tapped = 1, ts.down = 0;
    }
  }
  if (!tapped) return 0;
  double fx = (double)(ts.x - ts.xmin) / (ts.xmax - ts.xmin + 1);
  double fy = (double)(ts.y - ts.ymin) / (ts.ymax - ts.ymin + 1);
  if (ts.swap) { double t = fx; fx = fy; fy = t; }
  if (ts.invx) fx = 1 - fx;
  if (ts.invy) fy = 1 - fy;
  *lx = (int)(fx * LW), *ly = (int)(fy * LH);
  logf_("tap raw %d,%d -> %d,%d", ts.x, ts.y, *lx, *ly);
  return 1;
}

// ---------------------------------------------------------------- SD firmware update
// Same gate as the stock updater: board/patch_/custom must match the installed
// /etc/img_config.cfg and version must be newer. Then set the misc flag the stock
// app sets (STATE_RECOVERY) and reboot; ota_update takes it from there.
static int cfg_get(const char *text, const char *key, char *out, size_t n) {
  size_t kl = strlen(key);
  for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
    if (!strncmp(p, key, kl) && p[kl] == '=') {
      const char *v = p + kl + 1, *e = strchr(v, '\n');
      size_t l = e ? (size_t)(e - v) : strlen(v);
      if (l >= n) l = n - 1;
      memcpy(out, v, l);
      out[l] = 0;
      while (l && (out[l - 1] == '\r' || out[l - 1] == ' ')) out[--l] = 0;
      return 0;
    }
  }
  out[0] = 0;
  return -1;
}

static int img_cfg(const char *path, char *out, size_t n) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) return -1;
  uint8_t h[0x40];
  int ok = -1;
  if (pread(fd, h, sizeof h, 0) == sizeof h && !memcmp(h, "IMAGEWTY", 8)) {
    uint32_t cnt;
    memcpy(&cnt, h + 0x3C, 4);
    for (uint32_t i = 0; i < cnt && i < 128; i++) {
      uint8_t e[0x400];
      if (pread(fd, e, sizeof e, 0x400 + (off_t)i * 0x400) != sizeof e) break;
      if (memcmp(e + 16, "IMAGE_CFG_FEX000", 16)) continue;
      uint32_t len, off;
      memcpy(&len, e + 0x12C, 4);
      memcpy(&off, e + 0x134, 4);
      if (len == 0 || len >= n) break;
      if (pread(fd, out, len, off) == (ssize_t)len) out[len] = 0, ok = 0;
      break;
    }
  }
  close(fd);
  return ok;
}

static void sd_check(const char *mnt) {
  static double last;
  if (now_s() - last < 15) return;
  last = now_s();
  DIR *d = opendir(mnt);
  if (!d) return;
  char cur[1024] = "";
  int cfd = open("/etc/img_config.cfg", O_RDONLY);
  if (cfd >= 0) {
    ssize_t r = read(cfd, cur, sizeof cur - 1);
    cur[r > 0 ? r : 0] = 0;
    close(cfd);
  }
  char cb[128], cp[128], cc[128], cv[32];
  cfg_get(cur, "board", cb, sizeof cb), cfg_get(cur, "patch_", cp, sizeof cp);
  cfg_get(cur, "custom", cc, sizeof cc), cfg_get(cur, "version", cv, sizeof cv);
  char tried[32] = "";
  int tfd = open("/etc/dash/update_tried", O_RDONLY);
  if (tfd >= 0) {
    ssize_t r = read(tfd, tried, sizeof tried - 1);
    tried[r > 0 ? r : 0] = 0;
    close(tfd);
  }
  struct dirent *de;
  while ((de = readdir(d))) {
    size_t l = strlen(de->d_name);
    if (de->d_name[0] == '.' || l < 5 || l > 100 || strcasecmp(de->d_name + l - 4, ".img")) continue;
    if (strspn(de->d_name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != l) {
      logf_("sd: %s: unsupported characters in the file name, ignored", de->d_name);
      continue;
    }
    char path[512], text[1024], b[128], p[128], c[128], v[32];
    snprintf(path, sizeof path, "%s/%s", mnt, de->d_name);
    if (img_cfg(path, text, sizeof text)) continue;
    cfg_get(text, "board", b, sizeof b), cfg_get(text, "patch_", p, sizeof p);
    cfg_get(text, "custom", c, sizeof c), cfg_get(text, "version", v, sizeof v);
    if (strcmp(b, cb) || strcmp(p, cp) || strcmp(c, cc)) {
      logf_("sd: %s is for another board, ignored", de->d_name);
      continue;
    }
    if (strtoull(v, NULL, 10) <= strtoull(cv, NULL, 10)) continue;
    if (!strcmp(v, tried)) continue;  // already tried once; don't reboot-loop
    logf_("sd: %s version %s > installed %s: starting update", de->d_name, v, cv);
    tfd = open("/etc/dash/update_tried", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (tfd >= 0) write(tfd, v, strlen(v)), close(tfd);
    fill(0, 0, LW, LH, 11, 17, 32);
    fill(LW / 2 - 300, LH / 2 - 6, 600, 12, 56, 189, 248);  // "updating" bar
    present();
    sync();
    // ota_update opens /mnt/extsd/<imgName> from misc, and treats the misc "version"
    // field as an expected md5 when it is non-empty, so set the name and clear that field.
    char cmd[400];
    snprintf(cmd, sizeof cmd, "/bin/misc_rw -s STATE_RECOVERY -v '' -i '%s'", de->d_name);
    if (system(cmd) == 0) {
      sync();
      system("reboot -f");
    } else {
      logf_("sd: misc_rw failed");
    }
    break;
  }
  closedir(d);
}

// ---------------------------------------------------------------- settings
// key=value lines in /etc/dash/settings (the rootfs overlay), sent with every page and
// radar request as &key=value. Set by Settings-page taps ("set:key=value").
#define SETTINGS_FILE "/etc/dash/settings"
static char settings_q[160];  // "&font=inter..."; guarded by mu once the fetch thread runs

static int setting_ok(const char *kv) {
  const char *eq = strchr(kv, '=');
  return eq && eq > kv && strlen(kv) < 40 && strspn(kv, "abcdefghijklmnopqrstuvwxyz0123456789_-=") == strlen(kv);
}

static char settings_sd[96];  // "<sd>/dash/settings"

static void settings_load(void) {
  settings_q[0] = 0;
  FILE *f = fopen(SETTINGS_FILE, "r");
  if (!f && *settings_sd && (f = fopen(settings_sd, "r"))) logf_("settings: restored from the SD card");
  if (!f) return;
  char line[64];
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (setting_ok(line) && strlen(settings_q) + strlen(line) + 2 < sizeof settings_q)
      strcat(settings_q, "&"), strcat(settings_q, line);
  }
  fclose(f);
  logf_("settings: %s", settings_q[0] ? settings_q + 1 : "(defaults)");
}

// Replace or add key=value; returns 1 if anything changed. Call with mu held.
static int settings_set(const char *kv) {
  if (!setting_ok(kv)) return 0;
  size_t kl = strchr(kv, '=') - kv + 1;
  char out[sizeof settings_q] = "";
  int changed = 1;
  for (char *p = settings_q; *p == '&';) {
    char *e = strchr(p + 1, '&');
    size_t l = e ? (size_t)(e - p - 1) : strlen(p + 1);
    if (!strncmp(p + 1, kv, kl)) {
      if (l == strlen(kv) && !strncmp(p + 1, kv, l)) changed = 0;
    } else if (strlen(out) + l + 2 < sizeof out) {
      strcat(out, "&"), strncat(out, p + 1, l);
    }
    p = e ? e : p + 1 + l;
  }
  if (!changed) return 0;
  if (strlen(out) + strlen(kv) + 2 >= sizeof out) return 0;
  strcat(out, "&"), strcat(out, kv);
  strcpy(settings_q, out);
  FILE *f = fopen(SETTINGS_FILE ".tmp", "w");
  if (f) {
    for (char *p = settings_q; *p == '&';) {
      char *e = strchr(p + 1, '&');
      fprintf(f, "%.*s\n", e ? (int)(e - p - 1) : (int)strlen(p + 1), p + 1);
      p = e ? e : p + strlen(p);
    }
    fclose(f);
    rename(SETTINGS_FILE ".tmp", SETTINGS_FILE);
    char dir[96];
    snprintf(dir, sizeof dir, "%.*s", (int)(strrchr(settings_sd, '/') ? strrchr(settings_sd, '/') - settings_sd : 0), settings_sd);
    struct stat st;
    if (*dir && stat(dir, &st) == 0) {  // SD copy, only if the card's dash/ folder exists
      FILE *g = fopen(settings_sd, "w");
      if (g) {
        for (char *p = settings_q; *p == '&';) {
          char *e = strchr(p + 1, '&');
          fprintf(g, "%.*s\n", e ? (int)(e - p - 1) : (int)strlen(p + 1), p + 1);
          p = e ? e : p + strlen(p);
        }
        fclose(g);
      }
    }
    sync();
  }
  logf_("setting %s", kv);
  return 1;
}

// ---------------------------------------------------------------- background fetching
// A fetch thread keeps a decoded copy of every page (one per page in the layout) and the
// radar frames, so a tap shows the stored page at once and the screen never waits on the
// network; fresh copies replace it as they arrive. Everything below is guarded by mu.
typedef struct {
  char name[24];
  uint8_t *rgb;  // decoded page, RGB
  int w, h;
  double at, retry;  // last good fetch; no new attempt before retry
  unsigned gen;
} page_t;
static page_t pages[MAXT];
static int npages, kick, refresh_s = 30;
static char pending_act[24];  // "act:" tap waiting for the fetch thread

static int page_refresh(const char *name) {  // call with mu held
  for (int i = 0; i < nhints; i++)
    if (!strcmp(refresh_hint[i].page, name)) return refresh_hint[i].s;
  return refresh_s;
}
static char want[24] = "weather";  // the page on screen

static page_t *page_slot(const char *name) {  // call with mu held
  for (int i = 0; i < npages; i++)
    if (!strcmp(pages[i].name, name)) return &pages[i];
  if (npages == MAXT) return &pages[0];
  page_t *p = &pages[npages++];
  memset(p, 0, sizeof *p);
  snprintf(p->name, sizeof p->name, "%s", name);
  return p;
}

static int fetch_page(const char *name) {
  char path[256], q[sizeof settings_q];
  pthread_mutex_lock(&mu);
  snprintf(q, sizeof q, "%s", settings_q);
  pthread_mutex_unlock(&mu);
  // radar=0: the client draws the radar map and frames itself (see radar_fetch).
  snprintf(path, sizeof path, "/?page=%s%s%s", name, strcmp(name, "radar") ? "" : "&radar=0", q);
  size_t n;
  uint8_t *png = http_get(path, &n);
  if (!png) return -1;
  int w, h, c;
  uint8_t *rgb = stbi_load_from_memory(png, (int)n, &w, &h, &c, 3);
  free(png);
  if (!rgb) return logf_("%s: png decode failed (%zu bytes)", name, n), -1;
  pthread_mutex_lock(&mu);
  page_t *p = page_slot(name);
  free(p->rgb);
  p->rgb = rgb, p->w = w, p->h = h, p->at = now_s(), p->retry = 0, p->gen++;
  pthread_mutex_unlock(&mu);
  return 0;
}

// ---------------------------------------------------------------- radar
// /radar.txt: "dx dy dw dh [r]" (r = corner radius), "base PATH", "labels PATH", "frame PATH" x n (oldest first).
// Each frame is NOAA's transparent reflectivity PNG for the box, composited over the
// basemap here; labels.png holds one time label per frame, stacked.
#define RMAX 16
typedef struct { char path[112]; uint8_t *rgb; } rframe_t;
static struct {
  int g[5], n, lw, lh;
  rframe_t fr[RMAX];
  uint8_t *labels;  // RGBA, lw x lh*n
  double at, retry;
  unsigned gen;
} rad;

static uint8_t *get_png(const char *path, int want_c, int *w, int *h) {
  size_t n;
  uint8_t *png = http_get(path, &n);
  if (!png) return NULL;
  int c;
  uint8_t *img = stbi_load_from_memory(png, (int)n, w, h, &c, want_c);
  free(png);
  if (!img) logf_("%s: png decode failed", path);
  return img;
}

static void radar_fetch(void) {
  static uint8_t *base;  // fetch thread only
  static char base_path[112];
  static int bw, bh;
  double t0 = now_s();
  pthread_mutex_lock(&mu);
  rad.retry = t0 + 30;  // until this succeeds
  pthread_mutex_unlock(&mu);
  size_t n;
  char rpath[200];
  pthread_mutex_lock(&mu);
  snprintf(rpath, sizeof rpath, "/radar.txt?v=2%s", settings_q);
  pthread_mutex_unlock(&mu);
  char *txt = (char *)http_get(rpath, &n);
  if (!txt) return;
  txt = realloc(txt, n + 1);
  txt[n] = 0;
  int g[5] = {0}, nf = 0;
  char bpath[112] = "", lpath[420] = "", fpath[RMAX][112];
  char *save = NULL, *line = strtok_r(txt, "\n", &save);
  if (!line || sscanf(line, "%d %d %d %d %d", &g[0], &g[1], &g[2], &g[3], &g[4]) < 4 || g[2] <= 0 || g[3] <= 0) {
    free(txt);
    return (void)logf_("radar.txt: bad geometry");
  }
  while ((line = strtok_r(NULL, "\n", &save))) {
    if (!strncmp(line, "base ", 5)) snprintf(bpath, sizeof bpath, "%s", line + 5);
    else if (!strncmp(line, "labels ", 7)) snprintf(lpath, sizeof lpath, "%s", line + 7);
    else if (!strncmp(line, "frame ", 6) && nf < RMAX) snprintf(fpath[nf++], sizeof fpath[0], "%s", line + 6);
  }
  free(txt);
  if (!nf || !*bpath) return (void)logf_("radar.txt: no frames");
  if (!base || strcmp(bpath, base_path)) {
    free(base);
    base = get_png(bpath, 3, &bw, &bh);
    snprintf(base_path, sizeof base_path, "%s", base ? bpath : "");
    if (!base) return;
  }
  if (bw != g[2] || bh != g[3]) return (void)logf_("radar: basemap %dx%d, box %dx%d", bw, bh, g[2], g[3]);
  int lw = 0, lh = 0;
  uint8_t *labels = *lpath ? get_png(lpath, 4, &lw, &lh) : NULL;
  if (labels && lh % nf) free(labels), labels = NULL;

  rframe_t nfr[RMAX];
  memset(nfr, 0, sizeof nfr);
  int fetched = 0;
  for (int i = 0; i < nf; i++) {
    snprintf(nfr[i].path, sizeof nfr[i].path, "%s", fpath[i]);
    int have = 0;
    pthread_mutex_lock(&mu);
    for (int j = 0; j < rad.n; j++) have |= !strcmp(rad.fr[j].path, fpath[i]);
    pthread_mutex_unlock(&mu);
    if (have) continue;  // taken over below
    int w, h;
    uint8_t *f = get_png(fpath[i], 4, &w, &h);
    if (!f || w != g[2] || h != g[3]) {
      free(f);
      for (int k = 0; k < i; k++) free(nfr[k].rgb);
      free(labels);
      return (void)logf_("radar: frame %s failed", fpath[i]);
    }
    uint8_t *o = malloc((size_t)w * h * 3);
    for (size_t p = 0; p < (size_t)w * h; p++) {
      const uint8_t *s = f + p * 4, *b = base + p * 3;
      for (int k = 0; k < 3; k++) o[p * 3 + k] = (uint8_t)((b[k] * (255 - s[3]) + s[k] * s[3] + 127) / 255);
    }
    free(f);
    nfr[i].rgb = o;
    fetched++;
  }
  pthread_mutex_lock(&mu);
  for (int i = 0; i < nf; i++)
    for (int j = 0; !nfr[i].rgb && j < rad.n; j++)
      if (rad.fr[j].rgb && !strcmp(rad.fr[j].path, nfr[i].path)) nfr[i].rgb = rad.fr[j].rgb, rad.fr[j].rgb = NULL;
  for (int j = 0; j < rad.n; j++) free(rad.fr[j].rgb);
  free(rad.labels);
  memcpy(rad.g, g, sizeof g);
  memcpy(rad.fr, nfr, sizeof nfr);
  rad.n = nf, rad.labels = labels, rad.lw = lw, rad.lh = labels ? lh / nf : 0;
  rad.at = now_s(), rad.retry = 0, rad.gen++;
  pthread_mutex_unlock(&mu);
  logf_("radar: %d frames (%d new) in %.1fs", nf, fetched, now_s() - t0);
}

// Paint radar frame i (call with mu held): the frame, its time label and a progress bar.
static void radar_paint(int i) {
  if (i < 0 || i >= rad.n || !rad.fr[i].rgb) return;
  const int *g = rad.g;
  const uint8_t *f = rad.fr[i].rgb;
  int r = g[4] > 0 && g[4] * 2 < g[3] ? g[4] : 0;
  for (int y = 0; y < g[3]; y++) {
    int in = 0;  // rounded corners: leave the page's pixels outside the arc
    if (r && (y < r || y >= g[3] - r)) {
      double dy = (y < r ? r - y : y - (g[3] - r) + 1) - 0.5;
      in = (int)(r - sqrt((double)r * r - dy * dy) + 0.5);
    }
    const uint8_t *row = f + (size_t)y * g[2] * 3;
    for (int x = in; x < g[2] - in; x++) plot(g[0] + x, g[1] + y, pack(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]));
  }
  int lx = g[0] + 14, ly = g[1] + g[3] - rad.lh - 30;  // bottom left: open country SE of San Antonio
  if (rad.labels) {
    const uint8_t *L = rad.labels + (size_t)i * rad.lw * rad.lh * 4;
    for (int y = 0; y < rad.lh; y++)
      for (int x = 0; x < rad.lw; x++, L += 4) {
        if (!L[3]) continue;
        const uint8_t *b = rad.fr[i].rgb + ((size_t)(ly - g[1] + y) * g[2] + (lx - g[0] + x)) * 3;
        uint8_t c[3];
        for (int k = 0; k < 3; k++) c[k] = (uint8_t)((b[k] * (255 - L[3]) + L[k] * L[3] + 127) / 255);
        plot(lx + x, ly + y, pack(c[0], c[1], c[2]));
      }
  }
  int bw = rad.lw ? rad.lw - 4 : 196, bx = lx + 2, seg = (bw - 4 * (rad.n - 1)) / rad.n;
  for (int k = 0; k < rad.n; k++) {
    int on = k == i, past = k < i;
    fill(bx + k * (seg + 4), g[1] + g[3] - 20, seg, 6, on ? 74 : past ? 44 : 34, on ? 168 : past ? 84 : 44, on ? 255 : past ? 140 : 64);
  }
}

// ---------------------------------------------------------------- fetch thread
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int bad;  // the page on screen could not be fetched

static void *fetcher(void *arg) {
  (void)arg;
  setpriority(PRIO_PROCESS, 0, 5);  // per-thread on Linux: drawing and taps come first
  double layout_at = now_s() + 600, prefetch_at = 0;
  for (;;) {
    char cur[24], other[24] = "";
    int job = 0;  // 1 page on screen, 2 radar, 3 prefetch another page, 4 layout
    pthread_mutex_lock(&mu);
    while (!job) {
      double t = now_s();
      snprintf(cur, sizeof cur, "%s", want);
      page_t *p = page_slot(cur);
      int on_radar = !strcmp(cur, "radar");
      if (*pending_act) job = 5;
      else if (kick || (t >= p->retry && (!p->rgb || t - p->at >= page_refresh(cur)))) job = 1;
      else if (t >= rad.retry && (!rad.n || t - rad.at >= (on_radar ? 120 : 300))) job = 2;
      else if (t >= layout_at) job = 4;
      else if (t >= prefetch_at) {
        for (int i = 0; i < ntaps && !*other; i++) {
          page_t *q = page_slot(taps[i].page);
          if (strcmp(q->name, cur) && t >= q->retry && (!q->rgb || t - q->at >= 60)) snprintf(other, sizeof other, "%s", q->name);
        }
        if (*other) job = 3;
      }
      if (!job) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        pthread_cond_timedwait(&wake, &mu, &ts);
      }
    }
    char act[24] = "";
    if (job == 5) snprintf(act, sizeof act, "%s", pending_act), pending_act[0] = 0;
    else kick = 0;
    pthread_mutex_unlock(&mu);

    if (job == 5) {  // e.g. Spotify play/pause: send it, then refresh the page it came from
      char path[64];
      snprintf(path, sizeof path, "/spotify/act?do=%s", act);
      size_t n;
      uint8_t *r = http_get(path, &n);
      logf_("act %s: %s", act, r ? "ok" : "failed");
      free(r);
      usleep(400 * 1000);  // let the player state settle
      pthread_mutex_lock(&mu);
      kick = 1;
      pthread_mutex_unlock(&mu);
      continue;
    }
    if (job == 1) {
      // The Worker sometimes runs out of CPU time (Cloudflare 1102 -> HTTP 503); retry a
      // few times, unless the page changes meanwhile.
      int ok = 0;
      for (int attempt = 0; attempt < 4 && !ok; attempt++) {
        if (attempt) usleep(1500 * 1000);
        pthread_mutex_lock(&mu);
        int moved = strcmp(cur, want) != 0;
        pthread_mutex_unlock(&mu);
        if (moved) break;
        ok = fetch_page(cur) == 0;
      }
      pthread_mutex_lock(&mu);
      if (!strcmp(cur, want)) bad = !ok;
      if (!ok) page_slot(cur)->retry = now_s() + 10;
      pthread_mutex_unlock(&mu);
    } else if (job == 2) {
      radar_fetch();
    } else if (job == 3) {
      prefetch_at = now_s() + 8;
      if (fetch_page(other)) {
        pthread_mutex_lock(&mu);
        page_slot(other)->retry = now_s() + 30;
        pthread_mutex_unlock(&mu);
      }
    } else {
      layout_at = now_s() + (ntaps ? 600 : 30);
      load_layout();
    }
  }
  return NULL;
}

static const char *tap_page_locked(int x, int y, const char *cur, char *out, size_t n) {
  pthread_mutex_lock(&mu);
  const char *p = tap_on(x, y, cur);
  if (p) snprintf(out, n, "%s", p);
  pthread_mutex_unlock(&mu);
  return p ? out : NULL;
}

// ---------------------------------------------------------------- main
int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  setvbuf(stderr, NULL, _IOLBF, 0);
  if (argc > 1 && !strcmp(argv[1], "--info")) {  // diagnostics only: framebuffer + touch, no drawing
    if (fb_open()) return 1;
    touch_open();
    return 0;
  }
  const char *url = getenv("DASH_URL");
  if (!url || parse_url(url)) return logf_("DASH_URL must be http://host[:port]"), 2;
  refresh_s = getenv("DASH_REFRESH") ? atoi(getenv("DASH_REFRESH")) : 30;
  if (refresh_s < 5) refresh_s = 5;
  int frame_ms = getenv("DASH_RADAR_MS") ? atoi(getenv("DASH_RADAR_MS")) : 300;
  if (frame_ms < 50) frame_ms = 50;
  const char *sd = getenv("DASH_SD") ? getenv("DASH_SD") : "/mnt/extsd";
  if (fb_open()) return 1;
  touch_open();
  fill(0, 0, LW, LH, 11, 17, 32);
  present();
  const char *key = getenv("DASH_KEY");
  if (key && *key && strspn(key, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == strlen(key) && strlen(key) < 64)
    snprintf(key_q, sizeof key_q, "&key=%s", key);
  snprintf(settings_sd, sizeof settings_sd, "%s/dash/settings", sd);
  settings_load();
  load_layout();
  pthread_t th;
  if (pthread_create(&th, NULL, fetcher, NULL)) return logf_("pthread_create failed"), 1;

  char page[24] = "weather";
  unsigned shown_gen = 0, shown_rgen = 0;
  int shown_bad = -1, rcur = 0, need = 1;
  double rnext = 0;
  for (;;) {
    double t = now_s();
    pthread_mutex_lock(&mu);
    page_t *p = page_slot(page);
    int on_radar = !strcmp(page, "radar");
    if (p->rgb && (need || p->gen != shown_gen || bad != shown_bad || (on_radar && rad.gen != shown_rgen))) {
      blit_rgb(p->rgb, p->w > LW ? LW : p->w, p->h > LH ? LH : p->h);
      if (on_radar && rad.n) {
        if (rad.gen != shown_rgen) rcur = rad.n - 1, rnext = t + 2.0;  // start on the newest
        radar_paint(rcur);
      }
      status_dot(bad);
      present();
      shown_gen = p->gen, shown_bad = bad, shown_rgen = rad.gen, need = 0;
    } else if (on_radar && rad.n && p->rgb && t >= rnext) {
      rcur = (rcur + 1) % rad.n;
      radar_paint(rcur);
      present();
      rnext = t + (rcur == rad.n - 1 ? (frame_ms > 2000 ? frame_ms : 2000) : frame_ms) / 1000.0;
    }
    pthread_mutex_unlock(&mu);

    sd_check(sd);
    int wait_ms = 1000;
    if (on_radar && rad.n) {
      int r = (int)((rnext - now_s()) * 1000);
      wait_ms = r < 0 ? 0 : r < wait_ms ? r : wait_ms;
    }
    struct pollfd pf = {.fd = ts.fd, .events = POLLIN};
    if (ts.fd >= 0 && poll(&pf, 1, wait_ms) > 0) {
      int x, y;
      char pg[40] = "";
      if (touch_read(&x, &y) && tap_page_locked(x, y, page, pg, sizeof pg) && !strncmp(pg, "set:", 4)) {
        pthread_mutex_lock(&mu);
        if (settings_set(pg + 4)) {  // every stored page and the radar labels are now stale
          for (int i = 0; i < npages; i++) pages[i].at = 0, pages[i].retry = 0;
          rad.at = 0, rad.retry = 0;
          kick = 1;
          pthread_cond_signal(&wake);
        }
        pthread_mutex_unlock(&mu);
      } else if (!strncmp(pg, "act:", 4)) {
        pthread_mutex_lock(&mu);
        if (strspn(pg + 4, "abcdefghijklmnopqrstuvwxyz") == strlen(pg + 4)) snprintf(pending_act, sizeof pending_act, "%s", pg + 4);
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&mu);
      } else if (*pg && strncmp(pg, "set:", 4) && strcmp(pg, page)) {
        snprintf(page, sizeof page, "%s", pg);
        pthread_mutex_lock(&mu);
        snprintf(want, sizeof want, "%s", page);
        kick = 1, bad = 0;
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&mu);
        need = 1, shown_rgen = 0;  // the stored copy goes up at once; a fresh one follows
      }
    } else if (ts.fd < 0) {
      usleep(wait_ms * 1000);
    }
  }
}
