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
//   DASH_RADAR_MS minimum ms per radar frame (default 300); the newest frame holds 2 s
//   DASH_RADAR_DARK 0 to keep the NWS light base map (default 1: dark)
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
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

static void blit_rgba(const uint8_t *img, int w, int h) {
  int ox = (LW - w) / 2, oy = (LH - h) / 2;
  for (int y = 0; y < h; y++) {
    const uint8_t *s = img + (size_t)y * w * 4;
    for (int x = 0; x < w; x++, s += 4) plot(ox + x, oy + y, pack(s[0], s[1], s[2]));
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
  char req[512];
  int n = snprintf(req, sizeof req,
                   "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: du3210-dash/1\r\nAccept: */*\r\nConnection: close\r\n\r\n",
                   path, host);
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
static struct { int x, y, w, h; char page[24]; } taps[MAXT];
static int ntaps;

static void load_layout(void) {
  size_t n;
  char *b = (char *)http_get("/layout.txt", &n);
  if (!b) return;
  b = realloc(b, n + 1);
  b[n] = 0;
  int k = 0;
  for (char *line = strtok(b, "\n"); line && k < MAXT; line = strtok(NULL, "\n"))
    if (sscanf(line, "%d %d %d %d %23s", &taps[k].x, &taps[k].y, &taps[k].w, &taps[k].h, taps[k].page) == 5) k++;
  if (k) ntaps = k;
  logf_("layout: %d tap regions", ntaps);
  free(b);
}

static const char *tap_page(int x, int y) {
  for (int i = 0; i < ntaps; i++)
    if (x >= taps[i].x && x < taps[i].x + taps[i].w && y >= taps[i].y && y < taps[i].y + taps[i].h)
      return taps[i].page;
  return NULL;
}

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

// ---------------------------------------------------------------- radar animation
// On the radar page the Worker's PNG shows the newest frame; this plays the NWS loop
// GIF (/radar.gif, passed through by the Worker) into the same box. /radar.txt gives
// "dx dy dw dh sx sy sw sh tx ty tw th tdx tdy": crop sx,sy,sw,sh of the GIF is scaled
// into dx,dy,dw,dh, and its timestamp box tx,ty,tw,th is copied 1:1 to tdx,tdy.
static struct {
  int g[14], n, cur, w, h;
  uint8_t *frames;  // n full GIF frames, RGBA
  int *delay;
  double next, loaded_at;
  int *x0, *wx, *y0, *wy;  // bilinear tables for the scaled crop
} rad;

static void radar_free(void) {
  free(rad.frames), free(rad.delay), free(rad.x0), free(rad.wx), free(rad.y0), free(rad.wy);
  rad.frames = NULL, rad.delay = NULL, rad.x0 = rad.wx = rad.y0 = rad.wy = NULL;
  rad.n = 0;
}

static void radar_tables(int *i0, int *w8, int dst, int src_off, int src_len, int src_max) {
  for (int d = 0; d < dst; d++) {
    double f = src_off + (d + 0.5) * src_len / dst - 0.5;
    if (f < 0) f = 0;
    int i = (int)f;
    if (i >= src_max - 1) i = src_max - 2, f = i + 1;
    i0[d] = i, w8[d] = (int)((f - i) * 256 + 0.5);
  }
}

// Dark base map: the NWS map is white land, light-blue water, gray county lines, black
// labels/borders and red highways; none of those are reflectivity colors. Grays are
// remapped light<->dark onto the dashboard's palette, water to navy, highways a touch
// brighter; everything else (the echoes) is left alone.
static void radar_darken(uint8_t *px, size_t n) {
  static const int land[3] = {24, 32, 48}, ink[3] = {168, 182, 206}, water[3] = {14, 30, 56};
  for (size_t i = 0; i < n; i++, px += 4) {
    int r = px[0], g = px[1], b = px[2];
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (mx - mn <= 14) {  // gray: land, county lines, labels, borders
      int t = ((mx + mn) / 2 - 11) * 256 / 243;
      if (t < 0) t = 0;
      if (t > 256) t = 256;
      for (int k = 0; k < 3; k++) px[k] = (uint8_t)((ink[k] * (256 - t) + land[k] * t) >> 8);
    } else if (r >= 180 && r <= 210 && g >= 222 && b >= 228) {  // water
      for (int k = 0; k < 3; k++) px[k] = (uint8_t)water[k];
    } else if (r >= 140 && g <= 60 && b <= 60) {  // highways
      px[0] = 214, px[1] = 72, px[2] = 72;
    }
  }
}

static void radar_load(void) {
  rad.loaded_at = now_s();
  size_t n;
  char *t = (char *)http_get("/radar.txt", &n);
  if (!t) return;
  t = realloc(t, n + 1);
  t[n] = 0;
  int g[14], k = sscanf(t, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d", &g[0], &g[1], &g[2], &g[3], &g[4], &g[5],
                        &g[6], &g[7], &g[8], &g[9], &g[10], &g[11], &g[12], &g[13]);
  free(t);
  if (k != 14 || g[2] <= 0 || g[3] <= 0 || g[6] <= 1 || g[7] <= 1) return logf_("radar.txt: bad geometry");
  uint8_t *gif = http_get("/radar.gif", &n);
  if (!gif) return;
  int *delay = NULL, w, h, z, c;
  uint8_t *fr = stbi_load_gif_from_memory(gif, (int)n, &delay, &w, &h, &z, &c, 4);
  free(gif);
  if (!fr || z < 1 || g[4] < 0 || g[5] < 0 || g[4] + g[6] > w || g[5] + g[7] > h ||
      g[8] < 0 || g[9] < 0 || g[8] + g[10] > w || g[9] + g[11] > h) {
    logf_("radar.gif: decode failed or geometry outside %dx%d", w, h);
    stbi_image_free(fr), free(delay);
    return;
  }
  if (!getenv("DASH_RADAR_DARK") || atoi(getenv("DASH_RADAR_DARK")))
    for (int i = 0; i < z; i++)  // only the map crop; the timestamp box keeps its colors
      radar_darken(fr + ((size_t)i * w * h + (size_t)g[5] * w) * 4, (size_t)g[7] * w);
  radar_free();
  memcpy(rad.g, g, sizeof g);
  rad.frames = fr, rad.delay = delay, rad.n = z, rad.w = w, rad.h = h;
  rad.x0 = malloc(g[2] * sizeof(int)), rad.wx = malloc(g[2] * sizeof(int));
  rad.y0 = malloc(g[3] * sizeof(int)), rad.wy = malloc(g[3] * sizeof(int));
  radar_tables(rad.x0, rad.wx, g[2], g[4], g[6], w);
  radar_tables(rad.y0, rad.wy, g[3], g[5], g[7], h);
  rad.cur = 0, rad.next = 0;
  logf_("radar: %d frames %dx%d", z, w, h);
}

static void radar_paint(int i) {
  const int *g = rad.g;
  const uint8_t *f = rad.frames + (size_t)i * rad.w * rad.h * 4;
  size_t stride = (size_t)rad.w * 4;
  for (int y = 0; y < g[3]; y++) {
    const uint8_t *r0 = f + rad.y0[y] * stride, *r1 = r0 + stride;
    int wy = rad.wy[y];
    for (int x = 0; x < g[2]; x++) {
      const uint8_t *a = r0 + rad.x0[x] * 4, *b = r1 + rad.x0[x] * 4;
      int wx = rad.wx[x], p[3];
      for (int k = 0; k < 3; k++) {
        int top = a[k] * (256 - wx) + a[k + 4] * wx, bot = b[k] * (256 - wx) + b[k + 4] * wx;
        p[k] = (top * (256 - wy) + bot * wy) >> 16;
      }
      plot(g[0] + x, g[1] + y, pack(p[0], p[1], p[2]));
    }
  }
  for (int y = 0; y < g[11]; y++) {
    const uint8_t *s = f + (g[9] + y) * stride + g[8] * 4;
    for (int x = 0; x < g[10]; x++, s += 4) plot(g[12] + x, g[13] + y, pack(s[0], s[1], s[2]));
  }
}

// Draw the next frame when it is due; returns ms until the one after (or -1 if idle).
static int radar_tick(void) {
  if (!rad.n) return -1;
  double t = now_s();
  if (t >= rad.next) {
    radar_paint(rad.cur);
    present();
    int min_ms = getenv("DASH_RADAR_MS") ? atoi(getenv("DASH_RADAR_MS")) : 300;
    int ms = rad.delay ? rad.delay[rad.cur] : 0;
    if (ms < min_ms) ms = min_ms;
    if (rad.cur == rad.n - 1 && ms < 2000) ms = 2000;
    rad.next = t + ms / 1000.0;
    rad.cur = (rad.cur + 1) % rad.n;
  }
  return (int)((rad.next - now_s()) * 1000);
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
  int refresh = getenv("DASH_REFRESH") ? atoi(getenv("DASH_REFRESH")) : 30;
  if (refresh < 5) refresh = 5;
  const char *sd = getenv("DASH_SD") ? getenv("DASH_SD") : "/mnt/extsd";
  if (fb_open()) return 1;
  touch_open();

  char page[24] = "weather";
  int bad = 0, shown = 0;
  double next = 0, layout_at = 0;
  for (;;) {
    double t = now_s();
    if (t >= layout_at) load_layout(), layout_at = t + (ntaps ? 600 : 30);
    if (t >= next) {
      char path[64];
      snprintf(path, sizeof path, "/?page=%s", page);
      // The Worker sometimes runs out of CPU time (Cloudflare 1102 -> HTTP 503) and a
      // download can come back short; retry a few times before keeping the old frame.
      size_t n = 0;
      uint8_t *png = NULL, *img = NULL;
      int w, h, c;
      for (int attempt = 0; attempt < 4 && !img; attempt++) {
        if (attempt) free(png), usleep(1500 * 1000);
        png = http_get(path, &n);
        img = png ? stbi_load_from_memory(png, (int)n, &w, &h, &c, 4) : NULL;
        if (png && !img) logf_("png decode failed (%zu bytes)", n);
      }
      int on_radar = !strcmp(page, "radar");
      if (on_radar && (!rad.n || now_s() - rad.loaded_at > 180)) radar_load();
      if (img) {
        blit_rgba(img, w > LW ? LW : w, h > LH ? LH : h);
        if (on_radar && rad.n) radar_paint((rad.cur + rad.n - 1) % rad.n);  // no jump back to the PNG's frame
        stbi_image_free(img);
        bad = 0, shown = 1;
      } else {
        if (!shown) fill(0, 0, LW, LH, 11, 17, 32);
        bad = 1;
      }
      free(png);
      status_dot(bad);
      present();
      next = now_s() + (bad ? 10 : refresh);
    }
    sd_check(sd);
    int wait_ms = (int)((next - now_s()) * 1000);
    if (wait_ms < 0) wait_ms = 0;
    if (wait_ms > 5000) wait_ms = 5000;  // wake regularly for the SD check
    if (!strcmp(page, "radar")) {
      int r = radar_tick();
      if (r >= 0 && r < wait_ms) wait_ms = r < 0 ? 0 : r;
    }
    struct pollfd p = {.fd = ts.fd, .events = POLLIN};
    if (ts.fd >= 0 && poll(&p, 1, wait_ms) > 0) {
      int x, y;
      if (touch_read(&x, &y)) {
        const char *pg = tap_page(x, y);
        if (pg && strcmp(pg, page)) {
          if (!strcmp(page, "radar")) radar_free();  // ~12 MB; reloaded on the next visit
          snprintf(page, sizeof page, "%s", pg);
          next = 0;
        }
      }
    } else if (ts.fd < 0) {
      usleep(wait_ms * 1000);
    }
  }
}
