// DU3210 dashboard client: fetch the page PNG from the Worker over plain HTTP,
// draw it on /dev/fb0, switch pages on taps in the nav rail, scroll the Music page's
// playlist under a finger, and hand newer firmware images on the SD card to the stock updater.
//
// Static musl armhf build (see build.sh). Settings come from the environment:
//   DASH_URL      http://host[:port]   (required)
//   DASH_REFRESH  seconds between refreshes (default 30)
//   DASH_ROTATE   0/90/180/270 to override the automatic framebuffer rotation
//   DASH_TOUCH    "swap", "invx", "invy" (comma list) to fix touch orientation
//   DASH_SD       SD mount point for firmware updates (default /mnt/extsd)
//   DASH_RADAR_MS ms per radar frame (default 300); the newest frame holds 2 s
//   DASH_KEY      dashboard key, sent with Worker requests (needed for the Claude and Music data)
// Settings chosen on the Settings page (font, bright) are kept in /etc/dash/settings, with a copy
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
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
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
#define STBI_ONLY_JPEG  // the screensaver's photos (saver.c)
#if defined(__ARM_NEON) && !defined(STBI_NEON)
#define STBI_NEON
#endif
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
static int sw_dim = 256;      // software dimming, /256 (Night, or no backlight control); see backlight()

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
  if (sw_dim < 256) r = r * sw_dim >> 8, g = g * sw_dim >> 8, b = b * sw_dim >> 8;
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
static struct { uint32_t *px; int x, y, w, h, done; } ov;  // px: the drawing goes here instead (lit() below); done: what is behind it is there
static inline void plot(int x, int y, uint32_t p) {
  if (__builtin_expect(ov.px != NULL, 0)) {
    x -= ov.x, y -= ov.y;
    if (x >= 0 && y >= 0 && x < ov.w && y < ov.h) ov.px[(size_t)y * ov.w + x] = p;
    return;
  }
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

static void blit_part(const uint8_t *img, int x0, int y0, int w, int h) {  // a rectangle of a LWxLH image
  const struct fb_var_screeninfo *v = &fb.v;
  if (fb.rot == 0 && v->bits_per_pixel == 32 && sw_dim >= 256 && g2d_swizzle <= 0 && v->red.length == 8 && v->green.length == 8 &&
      v->blue.length == 8 && x0 >= 0 && y0 >= 0 && x0 + w <= (int)v->xres && y0 + h <= (int)v->yres) {
    // The mirror's case, straight rows: the splash copies ~200k pixels a frame at 60 fps.
    uint32_t a = v->transp.length ? ((1u << v->transp.length) - 1) << v->transp.offset : 0;
    int ro = v->red.offset, go = v->green.offset, bo = v->blue.offset;
    for (int y = y0; y < y0 + h; y++) {
      const uint8_t *s = img + ((size_t)y * LW + x0) * 3;
      uint32_t *d = (uint32_t *)(fb.vis + (size_t)y * fb.f.line_length) + x0;
      for (int x = 0; x < w; x++, s += 3) d[x] = (uint32_t)s[0] << ro | (uint32_t)s[1] << go | (uint32_t)s[2] << bo | a;
    }
    return;
  }
  for (int y = y0; y < y0 + h; y++) {
    const uint8_t *s = img + ((size_t)y * LW + x0) * 3;
    for (int x = x0; x < x0 + w; x++, s += 3) plot(x, y, pack(s[0], s[1], s[2]));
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
static int present_rect[4];  // x,y,w,h for the next present() only; w 0 = the whole screen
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
      if (present_rect[2] > 0) {  // only this part changed: the kernel rotates just that (the splash: ~2 ms instead of ~7)
        for (int i = 0; i < 4; i++) v.reserved[i] = (unsigned)present_rect[i];
        present_rect[2] = 0;
      }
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

// The time of day: the mirror's own clock is never set, so it comes from the Worker's Date
// header plus the layout's "! tz MINUTES". Guarded by mu.
#define CLK_NO_TZ 9999
static pthread_mutex_t mu;  // defined below
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static long long clk_utc;   // unix time at monotonic clk_at; 0 = not known yet
static double clk_at;
static int clk_tz = CLK_NO_TZ;
static void clk_header(const uint8_t *buf, const uint8_t *end) {  // "Date: Tue, 15 Dec 2026 17:03:09 GMT"
  for (const char *q = (const char *)buf; q && q < (const char *)end; q = memchr(q, '\n', (const char *)end - q)) {
    while (q < (const char *)end && (*q == '\n' || *q == '\r')) q++;
    if ((const char *)end - q < 35 || strncasecmp(q, "Date:", 5)) continue;
    char line[48] = "", mon[4];
    memcpy(line, q + 5, 30);
    struct tm tm = {0};
    if (sscanf(line, " %*3s, %d %3s %d %d:%d:%d", &tm.tm_mday, mon, &tm.tm_year, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6) return;
    const char *names = "JanFebMarAprMayJunJulAugSepOctNovDec", *m = strstr(names, mon);
    if (!m) return;
    tm.tm_mon = (int)(m - names) / 3, tm.tm_year -= 1900;
    pthread_mutex_lock(&mu);
    clk_utc = timegm(&tm), clk_at = now_s();
    pthread_mutex_unlock(&mu);
    return;
  }
}

static char key_q[80];  // "&key=..." from DASH_KEY, or empty

// Conditional page fetches (this thread only): send req_inm as If-None-Match; a 304 answer
// returns NULL with resp_304 set, and a 200's ETag lands in resp_etag.
static __thread const char *req_inm;
static __thread char resp_etag[24];
static __thread char resp_layout[24];  // X-Layout: which tap regions this page (or /layout.txt) goes with
static __thread int resp_304;
static __thread int resp_stalled;  // the connection went quiet before the answer was whole

// On some networks a connection freezes mid-download and never recovers (measured 12-15: 1 in 8,
// from the Mac too), while a healthy one never pauses more than ~0.3 s. Give up after STALL_S of
// silence; http_get then asks again at once.
#define STALL_S 2

// GET path from h:pt (timeout in s); returns body (malloc'd) and its length, or NULL.
// GET, or POST when body is given (text/plain).
static uint8_t *http_req(const char *h, const char *pt, const char *path, const char *body, size_t bodylen, size_t *outlen, int timeout) {
  resp_304 = 0, resp_etag[0] = 0, resp_layout[0] = 0, resp_stalled = 0;
  struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *ai = NULL;
  int e = getaddrinfo(h, pt, &hints, &ai);
  if (e) return logf_("dns %s: %s", h, gai_strerror(e)), NULL;
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct timeval tv = {timeout, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  if (connect(s, ai->ai_addr, ai->ai_addrlen)) {
    logf_("connect: %s", strerror(errno));
    freeaddrinfo(ai);
    close(s);
    return NULL;
  }
  freeaddrinfo(ai);
  char req[1024], extra[160] = "";
  // The key goes on Worker pages and actions, not on the radar frames (shared edge cache).
  int keyed = *key_q && strncmp(path, "/radar/", 7);
  if (body) snprintf(extra, sizeof extra, "Content-Type: text/plain\r\nContent-Length: %zu\r\n", bodylen);
  else if (req_inm && *req_inm) snprintf(extra, sizeof extra, "If-None-Match: %s\r\n", req_inm);
  int n = snprintf(req, sizeof req,
                   "%s %s%s%s HTTP/1.0\r\nHost: %s\r\nUser-Agent: du3210-dash/1\r\nAccept: */*\r\n%sConnection: close\r\n\r\n",
                   body ? "POST" : "GET", path, keyed ? (strchr(path, '?') ? "" : "?") : "", keyed ? (strchr(path, '?') ? key_q : key_q + 1) : "", h, extra);
  if (n >= (int)sizeof req) return logf_("path too long"), close(s), NULL;
  if (write(s, req, n) != n) return logf_("send failed"), close(s), NULL;
  if (body && bodylen && write(s, body, bodylen) != (ssize_t)bodylen) return logf_("send failed"), close(s), NULL;
  size_t cap = 256 << 10, len = 0;
  uint8_t *buf = malloc(cap);
  int eof = 0;  // the server closed the connection: the whole answer is here
  for (;;) {
    if (len == cap) {
      if (cap >= MAX_BODY) break;
      cap *= 2;
      buf = realloc(buf, cap);
    }
    ssize_t r = read(s, buf + len, cap - len);
    if (r == 0) eof = 1;
    if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) resp_stalled = 1;
    if (r > 0 && !len && timeout > STALL_S) {  // answering: from here a long silence means a dead connection
      struct timeval st = {STALL_S, 0};
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &st, sizeof st);
    }
    if (r <= 0) break;
    len += r;
  }
  close(s);
  uint8_t *hdr_end = memmem(buf, len, "\r\n\r\n", 4);
  if (hdr_end && h == host) clk_header(buf, hdr_end);
  if (hdr_end && h == host) for (const char *q = (const char *)buf; q && q < (const char *)hdr_end; q = memchr(q, '\n', (const char *)hdr_end - q)) {
    while (q < (const char *)hdr_end && (*q == '\n' || *q == '\r')) q++;
    if (strncasecmp(q, "X-Layout:", 9)) continue;
    const char *v = q + 9 + strspn(q + 9, " ");
    size_t vl = strcspn(v, "\r\n");
    if (vl < sizeof resp_layout) memcpy(resp_layout, v, vl), resp_layout[vl] = 0;
  }
  if (hdr_end && len >= 12 && !memcmp(buf + 9, "304", 3)) {  // unchanged since req_inm
    resp_304 = 1;
    free(buf);
    return NULL;
  }
  if (!hdr_end || len < 12 || memcmp(buf + 9, "200", 3)) {
    logf_("http %s: bad response (%zu bytes) %.12s", path, len, (char *)buf);
    free(buf);
    return NULL;
  }
  size_t hl = hdr_end + 4 - buf;
  int chunked = memmem(buf, hl, "chunked", 7) != NULL;
  size_t blen = len - hl;
  // A read timeout or a dropped connection used to pass a partial body as the whole thing
  // (cut-off PNGs, a layout missing its last rows). Insist on Content-Length when sent, and
  // otherwise on the server closing the connection.
  long clen = -1;
  for (const char *q = (const char *)buf; q && q < (const char *)hdr_end; q = memchr(q, '\n', (const char *)hdr_end - q)) {
    while (q < (const char *)hdr_end && (*q == '\n' || *q == '\r')) q++;
    if (!strncasecmp(q, "Content-Length:", 15)) clen = strtol(q + 15, NULL, 10);
    else if (!strncasecmp(q, "ETag:", 5)) {
      const char *v = q + 5;
      while (*v == ' ') v++;
      size_t vl = strcspn(v, "\r\n");
      if (vl < sizeof resp_etag) memcpy(resp_etag, v, vl), resp_etag[vl] = 0;
    }
  }
  if (clen >= 0 ? (size_t)clen > blen : !eof) {
    logf_("http %s: cut off (%zu of %ld bytes)", path, blen, clen);
    free(buf);
    return NULL;
  }
  if (clen >= 0) blen = clen;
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

static uint8_t *http_get_at(const char *h, const char *pt, const char *path, size_t *outlen, int timeout) {
  return http_req(h, pt, path, NULL, 0, outlen, timeout);
}
static uint8_t *http_get(const char *path, size_t *outlen) {
  uint8_t *b = http_get_at(host, port, path, outlen, strstr(path, "/act?") ? 15 : 8);
  for (int i = 0; i < 3 && !b && resp_stalled && !strstr(path, "/act?"); i++)  // never repeat an action (next track...)
    b = http_get_at(host, port, path, outlen, 8);
  return b;
}

// ---------------------------------------------------------------- logs page
// The Logs page (Settings > Logs) is drawn by the Worker from what the device POSTs:
// "#now EPOCH", a few "#k value" status lines, then the tail of the log file.
#define LOG_TAIL (20 << 10)
static size_t first_line(const char *path, const char *prefix, char *out, size_t cap) {
  FILE *f = fopen(path, "r");
  char line[256];
  size_t n = 0;
  out[0] = 0;
  while (f && fgets(line, sizeof line, f))
    if (!prefix || !strncmp(line, prefix, strlen(prefix))) {
      line[strcspn(line, "\n")] = 0;
      n = snprintf(out, cap, "%s", line + (prefix ? strlen(prefix) : 0));
      break;
    }
  if (f) fclose(f);
  return n;
}

static pthread_mutex_t mu;                 // defined below
static char launch_host[48], launch_port[8];  // defined below (from the layout)

static void logs_lines_fetch(const char *body, size_t bl);  // below

static char *logs_body(size_t *outlen) {
  const char *log = getenv("DASH_LOG") ? getenv("DASH_LOG") : "/tmp/dash.log";
  char *b = malloc(LOG_TAIL + 1024), v[128];
  size_t n = snprintf(b, 1024, "#now %ld\n", (long)time(NULL));
  if (first_line("/etc/img_config.cfg", "version=", v, sizeof v)) n += snprintf(b + n, 1024 - n, "#fw %s\n", v);
  if (first_line("/proc/uptime", NULL, v, sizeof v)) n += snprintf(b + n, 1024 - n, "#up %ld\n", atol(v));
  if (first_line("/proc/meminfo", "MemAvailable:", v, sizeof v)) n += snprintf(b + n, 1024 - n, "#mem %ld\n", atol(v) / 1024);
  FILE *w = popen("wpa_cli -i wlan0 signal_poll 2>/dev/null", "r");  // "RSSI=-56" among others
  char line[128];
  while (w && fgets(line, sizeof line, w))
    if (!strncmp(line, "RSSI=", 5)) n += snprintf(b + n, 1024 - n, "#sig %d\n", atoi(line + 5));
  if (w) pclose(w);
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs) == 0) {
    for (struct ifaddrs *i = ifs; i; i = i->ifa_next)
      if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && !strcmp(i->ifa_name, "wlan0")) {
        n += snprintf(b + n, 1024 - n, "#ip %s\n", inet_ntoa(((struct sockaddr_in *)i->ifa_addr)->sin_addr));
        break;
      }
    freeifaddrs(ifs);
  }
  char lh[48], lpt[8];  // the launch pad Mac: is its helper answering from here?
  pthread_mutex_lock(&mu);
  snprintf(lh, sizeof lh, "%s", launch_host), snprintf(lpt, sizeof lpt, "%s", launch_port);
  pthread_mutex_unlock(&mu);
  if (*lh) {
    size_t pn;
    double t0 = now_s();
    uint8_t *r = http_get_at(lh, lpt, "/ping", &pn, 2);
    n += snprintf(b + n, 1024 - n, "#mac %s %s %d\n", lh, r ? "ok" : "fail", (int)((now_s() - t0) * 1000));
    free(r);
  }
  FILE *f = fopen(log, "r");
  if (f) {
    fseek(f, 0, SEEK_END);
    long sz = ftell(f), from = sz > LOG_TAIL ? sz - LOG_TAIL : 0;
    fseek(f, from, SEEK_SET);
    size_t r = fread(b + n, 1, LOG_TAIL, f);
    fclose(f);
    if (from) {  // drop the partial first line
      char *nl = memchr(b + n, '\n', r);
      size_t cut = nl ? (size_t)(nl + 1 - (b + n)) : r;
      memmove(b + n, b + n + cut, r - cut);
      r -= cut;
    }
    n += r;
  }
  *outlen = n;
  return b;
}

// ---------------------------------------------------------------- tap layout
#define MAXT 160
typedef struct { int x, y, w, h; char page[40], only[24]; } tap_t;  // only: active on that page
static tap_t taps[MAXT];
static int ntaps;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;  // guards taps and the fetch state below
static struct { char page[24]; int s; } refresh_hint[8];  // per-page refresh, from the layout
static int nhints;
static int prefetch_s = 300;  // refresh of pages not on screen; "! prefetch SECONDS" in the layout
static char launch_host[48], launch_port[8];  // the Mac running the launch pad helper (from the layout)
static int launch_icon = 0, launch_icon_top = 0;  // icon box in a launch cell (flash); 0 = the whole cell

// The font list on Settings > Display: "! fonts X Y W H ROWH ID..." gives its box and rows, and
// /fonts.png every row twice, plain (left half) and picked (right). Scrolled like the playlist,
// painted and fetched by fonts_*() below. Guarded by mu.
#define FMAX 40
static struct {
  int x, y, w, h, rowh, n;
  char id[FMAX][16];
  uint8_t *img, *next;         // on screen; waiting for the page in its look, or the last one shown
  const void *of, *next_of;    // the looks (skin_t) they were drawn in
  double retry;
  unsigned gen;
} fl;
static void fonts_layout(const char *p) {
  int v[5], k = 0, at = 0, len;
  char id[FMAX][16];
  if (sscanf(p, "%d %d %d %d %d%n", &v[0], &v[1], &v[2], &v[3], &v[4], &at) != 5) return;
  if (v[0] < 0 || v[1] < 0 || v[2] < 20 || v[3] < 20 || v[4] < 20 || v[0] + v[2] > LW || v[1] + v[3] > LH) return;
  while (k < FMAX && sscanf(p + at, " %15s%n", id[k], &len) == 1) at += len, k++;
  pthread_mutex_lock(&mu);
  if (k != fl.n || v[2] != fl.w || v[4] != fl.rowh || memcmp(id, fl.id, sizeof id[0] * k)) free(fl.img), free(fl.next), fl.img = fl.next = NULL, fl.of = fl.next_of = NULL, fl.gen++;
  fl.x = v[0], fl.y = v[1], fl.w = v[2], fl.h = v[3], fl.rowh = v[4], fl.n = k;
  memset(fl.id, 0, sizeof fl.id);
  for (int i = 0; i < k; i++) snprintf(fl.id[i], sizeof fl.id[i], "%s", id[i]);
  pthread_mutex_unlock(&mu);
}

static char layout_tag[24];  // the X-Layout of the regions in taps (guarded by mu)
static void load_layout(void) {
  size_t n;
  char *b = (char *)http_get("/layout.txt?v=11", &n), tag[24];
  if (!b) return;
  snprintf(tag, sizeof tag, "%s", resp_layout);
  b = realloc(b, n + 1);
  b[n] = 0;
  tap_t t[MAXT];
  struct { char page[24]; int s; } hint[8];
  int k = 0, nh = 0;
  char *save = NULL;
  for (char *line = strtok_r(b, "\n", &save); line && k < MAXT; line = strtok_r(NULL, "\n", &save)) {
    if (line[0] == '!') {  // "! refresh PAGE SECONDS" or "! launch IP PORT"
      char lh[48], lp[8];
      int pf;
      if (nh < 8 && sscanf(line, "! refresh %23s %d", hint[nh].page, &hint[nh].s) == 2 && hint[nh].s >= 2) nh++;
      else if (sscanf(line, "! tz %d", &pf) == 1 && abs(pf) <= 14 * 60) {  // local time, minutes from UTC
        pthread_mutex_lock(&mu);
        clk_tz = pf;
        pthread_mutex_unlock(&mu);
      } else if (sscanf(line, "! prefetch %d", &pf) == 1 && pf >= 30) prefetch_s = pf;
      else if (!strncmp(line, "! fonts ", 8)) fonts_layout(line + 8);
      else if (sscanf(line, "! launchicon %d %d", &launch_icon, &launch_icon_top) == 2) continue;
      else if (sscanf(line, "! launch %47s %7s", lh, lp) == 2 && strspn(lh, "0123456789.") == strlen(lh) && strspn(lp, "0123456789") == strlen(lp)) {
        pthread_mutex_lock(&mu);
        snprintf(launch_host, sizeof launch_host, "%s", lh), snprintf(launch_port, sizeof launch_port, "%s", lp);
        pthread_mutex_unlock(&mu);
      }
      continue;
    }
    if (t[k].only[0] = 0, sscanf(line, "%d %d %d %d %39s %23s", &t[k].x, &t[k].y, &t[k].w, &t[k].h, t[k].page, t[k].only) >= 5) k++;
  }
  free(b);
  if (!k) return;
  pthread_mutex_lock(&mu);
  memcpy(taps, t, sizeof t[0] * k);
  ntaps = k;
  snprintf(layout_tag, sizeof layout_tag, "%s", tag);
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

static void touch_logical(int *lx, int *ly) {
  double fx = (double)(ts.x - ts.xmin) / (ts.xmax - ts.xmin + 1);
  double fy = (double)(ts.y - ts.ymin) / (ts.ymax - ts.ymin + 1);
  if (ts.swap) { double t = fx; fx = fy; fy = t; }
  if (ts.invx) fx = 1 - fx;
  if (ts.invy) fy = 1 - fy;
  *lx = (int)(fx * LW), *ly = (int)(fy * LH);
}

// Reads every pending touch event. Returns TOUCH_* bits for what happened (a quick tap can
// be DOWN|UP at once) and sets *lx,*ly to the latest position in logical coordinates.
#define TOUCH_DOWN 1
#define TOUCH_MOVE 2
#define TOUCH_UP 4
static int touch_quiet;  // the Wi-Fi keyboard is up: don't log where taps land
static double last_active;  // last touch; see sleep.c
static int touch_events(int *lx, int *ly) {
  struct input_event ev[32];
  int out = 0;
  for (;;) {
    ssize_t n = read(ts.fd, ev, sizeof ev);
    if (n <= 0) break;
    for (int i = 0; i < n / (ssize_t)sizeof ev[0]; i++) {
      struct input_event *e = &ev[i];
      if (e->type == EV_ABS) {
        if (e->code == ABS_MT_POSITION_X || e->code == ABS_X) ts.x = e->value, out |= ts.down ? TOUCH_MOVE : 0;
        else if (e->code == ABS_MT_POSITION_Y || e->code == ABS_Y) ts.y = e->value, out |= ts.down ? TOUCH_MOVE : 0;
        else if (e->code == ABS_MT_TRACKING_ID) {
          if (e->value < 0 && ts.down) out |= TOUCH_UP, ts.down = 0;
          else if (e->value >= 0 && !ts.down) out |= TOUCH_DOWN, ts.down = 1, last_active = now_s();
        }
      } else if (e->type == EV_KEY && e->code == BTN_TOUCH) {
        if (e->value && !ts.down) out |= TOUCH_DOWN, ts.down = 1, last_active = now_s();
        else if (!e->value && ts.down) out |= TOUCH_UP, ts.down = 0;
      }
    }
    if (n < (ssize_t)sizeof ev) break;
  }
  if (out) touch_logical(lx, ly);
  if ((out & TOUCH_UP) && !touch_quiet) logf_("touch up raw %d,%d -> %d,%d", ts.x, ts.y, *lx, *ly);
  return out;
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
    if (!strcmp(line, "font=lcars")) strcpy(line, "skin=lcars");  // how it was saved for a day
    if (setting_ok(line) && strlen(settings_q) + strlen(line) + 2 < sizeof settings_q)
      strcat(settings_q, "&"), strcat(settings_q, line);
  }
  fclose(f);
  logf_("settings: %s", settings_q[0] ? settings_q + 1 : "(defaults)");
}

// Replace or add key=value; returns 1 if anything changed. Call with mu held.
static void settings_save(void);
static int settings_put(const char *kv) {  // in memory only; settings_save() writes it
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
  logf_("setting %s", kv);
  return 1;
}
static void settings_save(void) {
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
}

#include "wifi.c"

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
  char etag[24];  // the Worker's tag for rgb: an unchanged page comes back as a 304
  // Memory (128 MB): every page keeps its PNG (~75-230 KB); only the KEEP_RGB most recently
  // shown also stay decoded (2.9 MB each). A page decodes again in ~70 ms when shown.
  uint8_t *png;
  size_t pnglen;
  double used;  // last shown
  const void *look;  // the look (skin_t) it was asked for in
  int lit;  // rgb has the look's glow in it
} page_t;
#define KEEP_RGB 3
static page_t pages[MAXT];
static int npages, kick, refresh_s = 30;
static char pending_act[240];  // "act:" tap (an action name) or a list pick (a path), for the fetch thread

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

// The choice rows on the Settings pages (brightness, screensaver): the Worker draws them, but the
// highlight follows settings_q here, so a tap shows at once and a page fetched before the tap
// can't move it back. A button's fill tells whether the picture has it highlighted; if that's
// wrong it is recolored in place. Colors as in skin.c. Call with mu held.
static const struct { const char *key, *dflt; int big; double r; } CHOICE[] = {{"set:bright=", "", 0, 16}, {"set:saver=", "5", 1, 20}, {"set:slide=", "15", 1, 20}, {"set:glitch=", "60", 0, 16}};
static int settings_fix(page_t *p, int look) {  // returns how many buttons changed; look: would change
  const skin_t *sk = skin_in(settings_q);  // not the one on screen: this runs in the fetch thread too
  const uint8_t *card = sk->off, *dim = sk->on;
  int changed = 0;
  for (int i = 0; p->rgb && i < ntaps; i++) {
    const tap_t *b = &taps[i];
    if (strcmp(b->only, p->name) || b->x < 6 || b->y < 4 || b->w < 40 || b->h < 40 || b->x + b->w + 4 > p->w || b->y + b->h + 4 > p->h) continue;
    for (int k = 0; k < (int)(sizeof CHOICE / sizeof *CHOICE); k++) {
      size_t kl = strlen(CHOICE[k].key);
      if (strncmp(b->page, CHOICE[k].key, kl)) continue;
      if (!strcmp(CHOICE[k].key, "set:glitch=") && strcmp(sk->font, "cyber")) continue;  // only drawn in that look
      char want_v[12], key[20];
      snprintf(want_v, sizeof want_v, "%s", CHOICE[k].dflt);
      snprintf(key, sizeof key, "&%s", CHOICE[k].key + 4);
      const char *q = strstr(settings_q, key);
      if (q) snprintf(want_v, sizeof want_v, "%.*s", (int)strcspn(q + strlen(key), "&"), q + strlen(key));
      int on = !strcmp(b->page + kl, want_v);
      const uint8_t *fs = p->rgb + ((size_t)(b->y + 8) * p->w + b->x + b->w / 2) * 3;
      int dc = 0, dd = 0;
      for (int c = 0; c < 3; c++) dc += abs(fs[c] - card[c]), dd += abs(fs[c] - dim[c]);
      if ((dc > (p->lit ? 90 : 12) && dd > (p->lit ? 90 : 12)) || (dd < dc) == on) continue;  // not a button as we know it, or already right
      changed++;
      if (look) continue;
      const uint8_t *f0 = on ? card : dim, *f1 = on ? dim : card, *off = CHOICE[k].big ? sk->offtext2 : sk->offtext, *t0 = on ? off : sk->ontext, *t1 = on ? sk->ontext : off, *e1 = on ? sk->onedge : sk->offedge;
      if (sk->light) {  // a Windows button: up, or down and navy
        int x0 = (b->x + 1) & ~1, y0 = (b->y + 1) & ~1, U = (b->w + 1) / 2, V = (b->h + 1) / 2;
        for (int y = 0; y < V * 2; y++)
          for (int x = 0; x < U * 2; x++) {
            int now = win_px(x / 2, y / 2, U, V, on, on), was = win_px(x / 2, y / 2, U, V, !on, !on);
            uint8_t *d = p->rgb + ((size_t)(y0 + y) * p->w + x0 + x) * 3;
            if (now < 0) continue;
            if (now != (on ? 4 : 1) || was != (on ? 1 : 4)) memcpy(d, WIN[now], 3);
            else memcpy(d, abs(d[0] - f0[0]) + abs(d[1] - f0[1]) + abs(d[2] - f0[2]) < abs(d[0] - t0[0]) + abs(d[1] - t0[1]) + abs(d[2] - t0[2]) ? f1 : t1, 3);
          }
        continue;
      }
      double half = on ? 1.5 : 0.75, r = sk->blocks ? b->h / 2.0 : sk->max_r && CHOICE[k].r > sk->max_r ? sk->max_r : CHOICE[k].r;
      int den = 0;
      for (int c = 0; c < 3; c++) den += (t0[c] - f0[c]) * (t0[c] - f0[c]);
      for (int y = b->y - 3; y < b->y + b->h + 3; y++)
        for (int x = b->x - 3; x < b->x + b->w + 3; x++) {
          uint8_t *d = p->rgb + ((size_t)y * p->w + x) * 3, o[3];
          double s = sd_rrect(x + 0.5f, y + 0.5f, b->x, b->y, b->w, b->h, r);  // < 0 inside
          if (s > 2.5) continue;
          if (s < -2.5) {  // how far from fill to text this pixel is, between the new pair
            int num = 0;
            for (int c = 0; c < 3; c++) num += (d[c] - f0[c]) * (t0[c] - f0[c]);
            double a = num <= 0 ? 0 : num >= den ? 1 : (double)num / den;
            for (int c = 0; c < 3; c++) d[c] = (uint8_t)(f1[c] + (t1[c] - f1[c]) * a + 0.5);
            continue;
          }
          const uint8_t *l = p->rgb + ((size_t)y * p->w + b->x - 6) * 3;  // the page behind, beside the button: the
          int bg[3];                                                      // middle of three, so a line there doesn't count
          for (int c = 0; c < 3; c++) {
            int lo = l[c] < l[c + 3] ? l[c] : l[c + 3], hi = l[c] + l[c + 3] - lo;
            bg[c] = l[c + 6] < lo ? lo : l[c + 6] > hi ? hi : l[c + 6];
          }
          double in = clampd(0.5 - s, 0, 1), ring = clampd(half + 0.5 - fabs(s), 0, 1);
          for (int c = 0; c < 3; c++) {
            double v = bg[c] + (f1[c] - bg[c]) * in;
            o[c] = (uint8_t)(v + (e1[c] - v) * ring + 0.5);
          }
          memcpy(d, o, 3);
        }
    }
  }
  return changed;
}

// A decoded page as this look shows it: the picked buttons, then the glow. Call with mu held.
static void page_light(page_t *p) {
  settings_fix(p, 0);
  if (!p->rgb || !p->look || !((const skin_t *)p->look)->glow) return;
  glow_box_t skip[24];
  p->lit = glow_add(p->rgb, p->rgb, p->w, p->h, skip, glow_skips(p->png, p->pnglen, skip, 24));
}
static int settings_sync(page_t *p) {
  if (!p->lit) return settings_fix(p, 0);
  int n = settings_fix(p, 1), w, h, c;
  uint8_t *rgb = n ? stbi_load_from_memory(p->png, (int)p->pnglen, &w, &h, &c, 3) : NULL;  // from the start: the glow is around the old ones
  if (rgb) free(p->rgb), p->rgb = rgb, p->lit = 0, page_light(p);
  return n;
}

// The page on screen must be decoded; past KEEP_RGB decoded pages, drop the least recently
// shown (its PNG stays). Call with mu held.
static void page_hot(page_t *p, double t) {
  if (!p->rgb && p->png) {
    int w, h, c;
    p->rgb = stbi_load_from_memory(p->png, (int)p->pnglen, &w, &h, &c, 3);
    if (p->rgb) p->w = w, p->h = h, p->gen++, p->lit = 0, page_light(p);
  }
  p->used = t;
  for (;;) {
    page_t *lru = NULL;
    int n = 0;
    for (int i = 0; i < npages; i++)
      if (pages[i].rgb) {
        n++;
        if (&pages[i] != p && pages[i].png && (!lru || pages[i].used < lru->used)) lru = &pages[i];
      }
    if (n <= KEEP_RGB || !lru) break;
    free(lru->rgb), lru->rgb = NULL;
  }
}

static int list_mode;  // Music list: 0 the playing playlist's tracks, 1 the user's playlists (guarded by mu)

// After a page has come in, before it is shown: if the Worker's buttons have moved since the tap
// regions were loaded, load them again and forget the other pages, whose pictures are as old.
static void layout_check(const char *name) {
  static double again;  // fetch thread only
  char tag[24], was[24];
  snprintf(tag, sizeof tag, "%s", resp_layout);
  pthread_mutex_lock(&mu);
  snprintf(was, sizeof was, "%s", layout_tag);
  pthread_mutex_unlock(&mu);
  if (!*tag || !strcmp(tag, was) || now_s() < again) return;
  again = now_s() + 10;  // two Worker versions can answer in turn for a moment
  load_layout();
  pthread_mutex_lock(&mu);
  int moved = *was && strcmp(layout_tag, was);
  for (int i = 0; moved && i < npages; i++) {
    page_t *p = &pages[i];
    if (!strcmp(p->name, name)) continue;
    p->at = p->retry = 0, p->etag[0] = 0;
    if (strcmp(p->name, want)) free(p->rgb), free(p->png), p->rgb = p->png = NULL;
  }
  pthread_mutex_unlock(&mu);
  if (moved) logf_("layout: buttons moved, tap regions loaded again");
}

static int fetch_page(const char *name) {
  char path[256], q[sizeof settings_q];
  pthread_mutex_lock(&mu);
  snprintf(q, sizeof q, "%s", settings_q);
  int pls = list_mode;
  pthread_mutex_unlock(&mu);
  // radar=0: the client draws the radar map and frames itself (see radar_fetch).
  // wifi=1: this client has the Wi-Fi screen (Settings shows its tab); photos=1: the screensaver;
  // glow=1: it adds the look's glow (glow.c);
  // space=1: it draws the Space page's scene (space.c); looks=1: Settings' font list; viz=1: the visualizer.
  snprintf(path, sizeof path, "/?page=%s%s%s&wifi=1&games=1&photos=1&space=1&looks=1%s%s", name, strcmp(name, "radar") ? "" : "&radar=0",
           strcmp(name, "music") ? (strcmp(name, "logs") ? "" : "&lines=1") : pls ? "&np=1&viz=1&list=playlists" : "&np=1&viz=1", skin_in(q)->glow ? "&glow=1" : "", q);
  size_t n;
  uint8_t *png;
  char inm[24] = "";
  pthread_mutex_lock(&mu);
  page_t *had = page_slot(name);
  if (had->png) snprintf(inm, sizeof inm, "%s", had->etag);
  pthread_mutex_unlock(&mu);
  if (!strcmp(name, "logs")) {
    size_t bl;
    char *body = logs_body(&bl);
    png = http_req(host, port, path, body, bl, &n, 8);
    for (int i = 0; i < 3 && !png && resp_stalled; i++) png = http_req(host, port, path, body, bl, &n, 8);
    if (png) logs_lines_fetch(body, bl);
    free(body);
  } else {
    req_inm = inm;
    png = http_get(path, &n);
    req_inm = NULL;
  }
  char tag[24];
  snprintf(tag, sizeof tag, "%s", resp_etag);
  int same = resp_304;
  if (png || same) layout_check(name);
  if (!png && same) {  // the page on hand is still current
    pthread_mutex_lock(&mu);
    page_t *p = page_slot(name);
    if (p->png) p->at = now_s(), p->retry = 0;
    pthread_mutex_unlock(&mu);
    return 0;
  }
  if (!png) return -1;
  int w, h, c;
  uint8_t *rgb = stbi_load_from_memory(png, (int)n, &w, &h, &c, 3);  // also proves the PNG whole
  if (!rgb) return free(png), logf_("%s: png decode failed (%zu bytes)", name, n), -1;
  pthread_mutex_lock(&mu);
  page_t *p = page_slot(name);
  int hot = p->rgb || !strcmp(name, want);  // decoded now, or on screen: keep it decoded
  free(p->rgb), free(p->png);
  if (!hot) free(rgb), rgb = NULL;
  p->png = png, p->pnglen = n;
  p->rgb = rgb, p->w = w, p->h = h, p->at = now_s(), p->retry = 0, p->gen++;
  p->look = skin_in(q), p->lit = 0;
  page_light(p);
  snprintf(p->etag, sizeof p->etag, "%s", tag);
  pthread_mutex_unlock(&mu);
  return 0;
}

static uint8_t *get_png(const char *path, int want_c, int *w, int *h);

// What draw() puts over the picture bg, and in a look that glows the light it throws on the box around
// it. bg is bw wide with its first pixel at bx, by; the box lies within it. Main thread.
static void lit(const uint8_t *bg, int bw, int bx, int by, int x, int y, int w, int h, void (*draw)(const void *), const void *arg) {
  uint32_t *px = skin->glow && w > 0 && h > 0 ? calloc((size_t)w * h, sizeof *px) : NULL;
  uint8_t *src = px ? calloc((size_t)w * h, 6) : NULL, *dst = src ? src + (size_t)w * h * 3 : NULL;
  if (src) {
    ov.px = px, ov.x = x, ov.y = y, ov.w = w, ov.h = h;
    draw(arg);
    ov.px = NULL;
    const struct fb_var_screeninfo *v = &fb.v;
    int rs = g2d_swizzle > 0 ? 8 : v->red.offset, gs = g2d_swizzle > 0 ? 16 : v->green.offset, bs = g2d_swizzle > 0 ? 24 : v->blue.offset;
    for (size_t i = 0; i < (size_t)w * h; i++) src[i * 3] = px[i] >> rs, src[i * 3 + 1] = px[i] >> gs, src[i * 3 + 2] = px[i] >> bs;
    for (int j = 0; j < h; j++) memcpy(dst + (size_t)j * w * 3, bg + ((size_t)(y - by + j) * bw + x - bx) * 3, (size_t)w * 3);
    glow_add(dst, src, w, h, NULL, 0);
    const uint8_t *s = dst;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++, s += 3) plot(x + i, y + j, pack(s[0], s[1], s[2]));
  }
  ov.done = src != NULL;
  free(src), free(px);
  draw(arg);
  ov.done = 0;
}

// ---------------------------------------------------------------- Logs page lines
// The device draws the log itself so it can scroll: /logs.txt (POSTed the same body as the
// page) gives the box, a glyph sheet (one 1-channel cell per printable ASCII character,
// index 95 = ellipsis, sent as 0x7f) and the lines; the page PNG leaves the box empty.
// Guarded by mu. While the log is scrolled or touched, new lines wait (hold).
#define LOG_MAXN 400
static struct {
  int x, y, w, h, rowh, cw, ch, aw;
  uint8_t col[5][3];  // ink, bad, info, time, scrollbar
  uint8_t *glyphs;
  char gpath[64];
  int n, hold;
  char *line[LOG_MAXN];
  uint8_t kind[LOG_MAXN];
  unsigned gen;
} lg;

static void hexcol(const char *h, uint8_t *c) {
  unsigned v = (unsigned)strtoul(h, NULL, 16);
  c[0] = v >> 16, c[1] = v >> 8, c[2] = v;
}

static void logs_lines_fetch(const char *body, size_t bl) {
  size_t n;
  char path[sizeof settings_q + 16];
  pthread_mutex_lock(&mu);
  snprintf(path, sizeof path, "/logs.txt?v=2%s", settings_q);  // the colors go with the font
  pthread_mutex_unlock(&mu);
  char *r = (char *)http_req(host, port, path, body, bl, &n, 15);
  if (!r) return;
  r = realloc(r, n + 1), r[n] = 0;
  int bx = 0, by = 0, bw = 0, bh = 0, rowh = 0, cw = 0, ch = 0, k = 0;
  char gpath[64] = "", c[5][8] = {{0}};
  char *line[LOG_MAXN];
  uint8_t kind[LOG_MAXN];
  char *save = NULL;
  for (char *l = strtok_r(r, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
    if (sscanf(l, "box %d %d %d %d %d", &bx, &by, &bw, &bh, &rowh) == 5) continue;
    if (sscanf(l, "glyphs %63s %d %d", gpath, &cw, &ch) == 3) continue;
    if (sscanf(l, "colors %7s %7s %7s %7s %7s", c[0], c[1], c[2], c[3], c[4]) == 5) continue;
    if (!strncmp(l, "n ", 2)) continue;
    if (k < LOG_MAXN && l[0] >= '0' && l[0] <= '2' && l[1] == ' ') kind[k] = l[0] - '0', line[k++] = strdup(l + 2);
  }
  free(r);
  uint8_t *gl = NULL;
  int gw = 0, gh = 0;
  pthread_mutex_lock(&mu);
  int need_glyphs = !lg.glyphs || strcmp(gpath, lg.gpath);
  pthread_mutex_unlock(&mu);
  if (need_glyphs && *gpath && cw > 0 && ch > 0) {
    gl = get_png(gpath, 1, &gw, &gh);
    if (gl && (gh != ch || gw < 96 * cw)) logf_("log glyphs %dx%d, expected %dx%d", gw, gh, 96 * cw, ch), free(gl), gl = NULL;
  }
  pthread_mutex_lock(&mu);
  if (gl) free(lg.glyphs), lg.glyphs = gl, lg.aw = gw, snprintf(lg.gpath, sizeof lg.gpath, "%s", gpath);
  if (bw > 0 && bh > 0 && rowh > 0 && cw > 0 && !lg.hold) {
    lg.x = bx, lg.y = by, lg.w = bw, lg.h = bh, lg.rowh = rowh, lg.cw = cw, lg.ch = ch;
    for (int i = 0; i < 5; i++) hexcol(c[i], lg.col[i]);
    for (int i = 0; i < lg.n; i++) free(lg.line[i]);
    memcpy(lg.line, line, sizeof line[0] * k), memcpy(lg.kind, kind, k);
    lg.n = k, lg.gen++;
  } else {
    for (int i = 0; i < k; i++) free(line[i]);
  }
  pthread_mutex_unlock(&mu);
}

// Draw the log at scroll offset `scroll` over the page's own pixels (call with mu held).
typedef struct { const uint8_t *rgb; int pw, scroll; } lg_arg_t;
static void logs_draw(const void *arg);
static void logs_paint(const uint8_t *rgb, int pw, int scroll) {
  if (!lg.w || !rgb) return;
  for (int y = 0; y < lg.h; y++) {
    const uint8_t *s = rgb + ((size_t)(lg.y + y) * pw + lg.x) * 3;
    for (int x = 0; x < lg.w; x++, s += 3) plot(lg.x + x, lg.y + y, pack(s[0], s[1], s[2]));
  }
  if (lg.glyphs && lg.n) lit(rgb, pw, 0, 0, lg.x, lg.y, lg.w, lg.h, logs_draw, &(lg_arg_t){rgb, pw, scroll});
}
static void logs_draw(const void *arg) {
  const uint8_t *rgb = ((const lg_arg_t *)arg)->rgb;
  int pw = ((const lg_arg_t *)arg)->pw, scroll = ((const lg_arg_t *)arg)->scroll, cols = (lg.w - 14) / lg.cw;
  for (int i = scroll / lg.rowh; i < lg.n && i * lg.rowh - scroll < lg.h; i++) {
    int ty = lg.y + i * lg.rowh - scroll + (lg.rowh - lg.ch) / 2;
    const unsigned char *t = (const unsigned char *)lg.line[i];
    for (int c = 0; t[c] && c < cols; c++) {
      int g = t[c] == 0x7f ? 95 : t[c] >= 32 && t[c] < 127 ? t[c] - 32 : '?' - 32;
      if (g == 0) continue;  // space
      const uint8_t *col = lg.col[c < 13 ? 3 : lg.kind[i]];
      for (int gy = 0; gy < lg.ch; gy++) {
        int py = ty + gy;
        if (py < lg.y || py >= lg.y + lg.h) continue;
        const uint8_t *a = lg.glyphs + (size_t)gy * lg.aw + g * lg.cw;
        for (int gx = 0; gx < lg.cw; gx++) {
          if (!a[gx]) continue;
          int px = lg.x + c * lg.cw + gx;
          const uint8_t *b = rgb + ((size_t)py * pw + px) * 3;
          unsigned al = a[gx];
          plot(px, py, pack((uint8_t)((b[0] * (255 - al) + col[0] * al) / 255), (uint8_t)((b[1] * (255 - al) + col[1] * al) / 255),
                            (uint8_t)((b[2] * (255 - al) + col[2] * al) / 255)));
        }
      }
    }
  }
  int total = lg.n * lg.rowh;
  if (total > lg.h) {  // scrollbar
    int bh = lg.h * lg.h / total, track = lg.h - 12;
    if (bh < 28) bh = 28;
    int by = 6 + (int)((long long)(track - bh) * scroll / (total - lg.h));
    fill(lg.x + lg.w - 6, lg.y + by, 4, bh, lg.col[4][0], lg.col[4][1], lg.col[4][2]);
  }
}

// ---------------------------------------------------------------- playlist (Music page)
// /music/list.txt gives the list's box on screen and the playlist; the rows come as
// PNG tiles of PERTILE rows (/music/tile.png...&t=K), fetched around what is on screen.
// The device scrolls them under a finger and tints the playing row itself, so neither
// a scroll nor a new song needs the Worker. Guarded by mu.
#define LTILES 6
static struct {
  int x, y, w, h, rowh, per;  // the scrolling view, logical coords
  uint8_t card[3], hl[3], bar[3];
  int hx, hy, hw, hh;  // the card header (tap: switch list mode)
  char id[48], tile[200], pick[200], q[sizeof settings_q];  // tile path; pick path (+&i=ROW); settings (font)
  int n, cur;  // rows, playing row (-1 none)
  struct { int t; uint8_t *rgb; } tl[LTILES];  // t = -1: empty slot
  int lo, hi;  // tiles wanted around the view (set by the main thread)
  double tile_retry;
  unsigned gen;
  // The player, for the progress bar and clock the device draws (the page leaves them out):
  // track id, playing, position at np_at (monotonic s), length; what the page on screen shows.
  char np_id[48], pg_id[48];
  int np_playing, pg_playing, np_prog, np_dur, pg_set;
  double np_at, np_due;
  int bx, by, bw, bh, cx, cy;  // bar box; clock left x and baseline
  int vk, vx, vy, vw, vh, kw, kh;  // the look's visualizer: kind (viz.h) and box; its slider's handle
  const skin_t *look;  // the look all this is for
  uint8_t fillc[3], pausedc[3];
  char digits_path[120];
  uint8_t *digits;  // RGBA sprite, dw x dh
  int dw, dh, dbase, dcw[11];
  unsigned npgen;
} lst = {.lo = -1, .hi = -1};

static void list_drop_tiles(void) {  // call with mu held
  for (int i = 0; i < LTILES; i++) free(lst.tl[i].rgb), lst.tl[i].rgb = NULL, lst.tl[i].t = -1;
}

static int hexrgb(const char *h, uint8_t *c) {
  unsigned v;
  if (strlen(h) != 6 || sscanf(h, "%6x", &v) != 1) return -1;
  c[0] = v >> 16, c[1] = v >> 8, c[2] = v;
  return 0;
}

// from_page: called right after the Music page was fetched (so the page matches this state).
static void list_fetch(int from_page) {
  size_t n;
  char path[sizeof settings_q + 48];
  pthread_mutex_lock(&mu);
  int mode = list_mode;
  snprintf(path, sizeof path, "/music/list.txt?v=2%s%s", mode ? "&mode=playlists" : "", settings_q);  // the bar and clock go with the look
  const skin_t *look = skin_in(settings_q);
  pthread_mutex_unlock(&mu);
  char *b = (char *)http_get(path, &n);
  if (!b) return;
  b = realloc(b, n + 1);
  b[n] = 0;
  int viz[5] = {0}, knob[2] = {0};
  int box[6] = {0}, head[4] = {0}, rows = 0, cur = -1, ok = 0;
  char id[48] = "", tile[200] = "", pick[200] = "", c1[8] = "", c2[8] = "", c3[8] = "";
  char np_id[48] = "-", f1[8] = "", f2[8] = "", dpath[120] = "";
  int np_playing = 0, np_prog = 0, np_dur = 0, bar[4] = {0}, clk[2] = {0}, dg[13] = {0}, has_np = 0, ndg = 0;
  char *save = NULL;
  for (char *line = strtok_r(b, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    if (!strncmp(line, "box ", 4)) ok = sscanf(line + 4, "%d %d %d %d %d %d", &box[0], &box[1], &box[2], &box[3], &box[4], &box[5]) == 6;
    else if (!strncmp(line, "colors ", 7)) sscanf(line + 7, "%7s %7s %7s", c1, c2, c3);
    else if (!strncmp(line, "list ", 5) && sscanf(line + 5, "%47s %d %d", id, &rows, &cur) < 3) id[0] = 0, rows = 0;
    else if (!strncmp(line, "tile ", 5)) snprintf(tile, sizeof tile, "%s", line + 5);
    else if (!strncmp(line, "pick ", 5)) snprintf(pick, sizeof pick, "%s", line + 5);
    else if (!strncmp(line, "head ", 5)) sscanf(line + 5, "%d %d %d %d", &head[0], &head[1], &head[2], &head[3]);
    else if (!strncmp(line, "np ", 3)) has_np = sscanf(line + 3, "%47s %d %d %d", np_id, &np_playing, &np_prog, &np_dur) == 4;
    else if (!strncmp(line, "bar ", 4)) sscanf(line + 4, "%d %d %d %d %7s %7s", &bar[0], &bar[1], &bar[2], &bar[3], f1, f2);
    else if (!strncmp(line, "clock ", 6)) sscanf(line + 6, "%d %d", &clk[0], &clk[1]);
    else if (!strncmp(line, "viz ", 4)) sscanf(line + 4, "%d %d %d %d %d", &viz[0], &viz[1], &viz[2], &viz[3], &viz[4]);
    else if (!strncmp(line, "knob ", 5)) sscanf(line + 5, "%d %d", &knob[0], &knob[1]);
    else if (!strncmp(line, "digits ", 7))
      ndg = sscanf(line + 7, "%119s %d %d %d %d %d %d %d %d %d %d %d %d %d", dpath, &dg[0], &dg[1], &dg[2], &dg[3], &dg[4], &dg[5],
                   &dg[6], &dg[7], &dg[8], &dg[9], &dg[10], &dg[11], &dg[12]);
  }
  free(b);
  if (!ok || box[2] <= 0 || box[3] <= 0 || box[4] <= 0 || box[5] <= 0 || box[0] < 0 || box[1] < 0 ||
      box[0] + box[2] > LW || box[1] + box[3] > LH) return (void)logf_("list.txt: bad box");
  if (!*tile || !strcmp(id, "none") || rows <= 0) id[0] = 0, rows = 0, tile[0] = 0;
  pthread_mutex_lock(&mu);
  if (has_np) {  // the player: draw from it, and refetch the page when the track or play state changed
    int changed = strcmp(np_id, lst.np_id) || np_playing != lst.np_playing || abs(np_prog - lst.np_prog) > 3000;
    snprintf(lst.np_id, sizeof lst.np_id, "%s", np_id);
    lst.np_playing = np_playing, lst.np_prog = np_prog, lst.np_dur = np_dur, lst.np_at = now_s();
    if (changed) lst.npgen++;
    if (bar[2] > 0 && bar[1] + bar[3] <= LH && bar[0] + bar[2] <= LW && bar[0] >= 0 && bar[1] >= 0)
      lst.bx = bar[0], lst.by = bar[1], lst.bw = bar[2], lst.bh = bar[3], hexrgb(f1, lst.fillc), hexrgb(f2, lst.pausedc);
    lst.cx = clk[0], lst.cy = clk[1], lst.look = look;
    int fits = viz[1] >= 0 && viz[2] >= 0 && viz[3] >= 40 && viz[4] >= 20 && viz[1] + viz[3] <= LW && viz[2] + viz[4] <= LH;
    lst.vk = fits ? viz[0] : 0, lst.vx = viz[1], lst.vy = viz[2], lst.vw = viz[3], lst.vh = viz[4];
    int ok_knob = knob[0] > 8 && knob[1] > 8 && knob[0] < lst.bw / 2 && knob[1] < 60 && lst.by >= knob[1];
    lst.kw = ok_knob ? knob[0] : 0, lst.kh = ok_knob ? knob[1] : 0;
    if (ndg == 14 && strcmp(dpath, lst.digits_path)) {  // fetched by the fetch thread (job 7)
      snprintf(lst.digits_path, sizeof lst.digits_path, "%s", dpath);
      free(lst.digits), lst.digits = NULL, lst.np_due = 0;
      lst.dh = dg[0], lst.dbase = dg[1];
      for (int i = 0; i < 11; i++) lst.dcw[i] = dg[2 + i];
    }
    if (from_page) {
      snprintf(lst.pg_id, sizeof lst.pg_id, "%s", np_id), lst.pg_playing = np_playing, lst.pg_set = 1;
    } else if (lst.pg_set && (strcmp(lst.pg_id, np_id) || lst.pg_playing != np_playing)) {
      snprintf(lst.pg_id, sizeof lst.pg_id, "%s", np_id), lst.pg_playing = np_playing;
      page_slot("music")->at = 0, kick = 1;
      logf_("music: %s %s, redrawing the page", np_id, np_playing ? "playing" : "paused");
    }
  }
  if (mode != list_mode) return (void)pthread_mutex_unlock(&mu);  // switched while asking; this answer is stale
  if (strcmp(id, lst.id) || strcmp(tile, lst.tile) || strcmp(settings_q, lst.q) || box[2] != lst.w || box[4] != lst.rowh || box[5] != lst.per) {
    list_drop_tiles();
    logf_("list: %s, %d rows, playing %d", *id ? id : "none", rows, cur);
  }
  lst.x = box[0], lst.y = box[1], lst.w = box[2], lst.h = box[3], lst.rowh = box[4], lst.per = box[5];
  hexrgb(c1, lst.card), hexrgb(c2, lst.hl), hexrgb(c3, lst.bar);
  snprintf(lst.id, sizeof lst.id, "%s", id);
  snprintf(lst.tile, sizeof lst.tile, "%s", tile);
  snprintf(lst.pick, sizeof lst.pick, "%s", pick);
  lst.hx = head[0], lst.hy = head[1], lst.hw = head[2], lst.hh = head[3];
  snprintf(lst.q, sizeof lst.q, "%s", settings_q);
  lst.n = rows, lst.cur = cur < rows ? cur : -1, lst.tile_retry = 0;
  lst.gen++;
  pthread_mutex_unlock(&mu);
}

static int list_has_tile(int t) {  // call with mu held
  for (int i = 0; i < LTILES; i++)
    if (lst.tl[i].rgb && lst.tl[i].t == t) return 1;
  return 0;
}

// The wanted tile to fetch next (nearest the view first), or -1. Call with mu held.
static int list_missing_tile(void) {
  if (!lst.n || lst.lo < 0 || now_s() < lst.tile_retry) return -1;
  int mid = (lst.lo + lst.hi) / 2;
  for (int d = 0; d <= lst.hi - lst.lo; d++)
    for (int s = -1; s <= 1; s += 2) {
      int t = mid + s * d;
      if (t >= lst.lo && t <= lst.hi && !list_has_tile(t)) return t;
    }
  return -1;
}

static void list_tile_fetch(int t) {
  char path[420], id[48];
  pthread_mutex_lock(&mu);
  snprintf(path, sizeof path, "%s&t=%d%s", lst.tile, t, lst.q);
  snprintf(id, sizeof id, "%s", lst.id);
  int want_w = lst.w, want_h = lst.rowh * lst.per, glow = lst.look && lst.look->glow;
  pthread_mutex_unlock(&mu);
  int w, h;
  uint8_t *img = get_png(path, 3, &w, &h);
  if (img && glow) glow_add(img, img, w, h, NULL, 0);
  pthread_mutex_lock(&mu);
  if (!img || w != want_w || h != want_h || strcmp(id, lst.id)) {
    if (img && strcmp(id, lst.id) == 0) logf_("list tile %d: %dx%d, expected %dx%d", t, w, h, want_w, want_h);
    free(img);
    if (!strcmp(id, lst.id)) lst.tile_retry = now_s() + 5;
  } else {
    int slot = -1, far = -1, mid = (lst.lo + lst.hi) / 2;
    for (int i = 0; i < LTILES && slot < 0; i++) if (!lst.tl[i].rgb) slot = i;
    for (int i = 0; slot < 0 && i < LTILES; i++)  // evict the tile farthest from the view
      if (far < 0 || abs(lst.tl[i].t - mid) > abs(lst.tl[far].t - mid)) far = i;
    if (slot < 0) slot = far, free(lst.tl[slot].rgb);
    lst.tl[slot].t = t, lst.tl[slot].rgb = img;
    lst.gen++;
  }
  pthread_mutex_unlock(&mu);
}

// Paint the list at scroll offset `scroll` (px from the top; call with mu held).
static void list_paint(int scroll) {
  if (!lst.n || lst.w <= 0) return;
  int th = lst.rowh * lst.per, total = lst.n * lst.rowh;
  uint32_t card = pack(lst.card[0], lst.card[1], lst.card[2]), hl = pack(lst.hl[0], lst.hl[1], lst.hl[2]);
  const uint8_t *tile = NULL;
  int tile_t = -2;
  for (int y = 0; y < lst.h; y++) {
    int cy = scroll + y, row = cy / lst.rowh, t = cy / th;
    if (t != tile_t) {
      tile_t = t, tile = NULL;
      for (int i = 0; i < LTILES; i++)
        if (lst.tl[i].rgb && lst.tl[i].t == t) tile = lst.tl[i].rgb;
    }
    int px = lst.x, py = lst.y + y;
    if (cy >= total || !tile) {
      for (int x = 0; x < lst.w; x++) plot(px + x, py, card);
      continue;
    }
    const uint8_t *s = tile + (size_t)(cy - t * th) * lst.w * 3;
    if (row == lst.cur && (cy % lst.rowh) < lst.rowh - 1) {  // playing: accent bar, then a light tint
      for (int x = 0; x < 4; x++) plot(px + x, py, hl);
      for (int x = 4; x < lst.w; x++) {
        const uint8_t *p = s + x * 3;
        plot(px + x, py, pack((uint8_t)((p[0] * 215 + lst.hl[0] * 41) >> 8), (uint8_t)((p[1] * 215 + lst.hl[1] * 41) >> 8), (uint8_t)((p[2] * 215 + lst.hl[2] * 41) >> 8)));
      }
    } else {
      for (int x = 0; x < lst.w; x++, s += 3) plot(px + x, py, pack(s[0], s[1], s[2]));
    }
  }
  if (total > lst.h) {  // scrollbar
    int bh = lst.h * lst.h / total, track = lst.h - 12;
    if (bh < 28) bh = 28;
    int by = 6 + (int)((long long)(track - bh) * scroll / (total - lst.h));
    fill(lst.x + lst.w - 8, lst.y + by, 4, bh, lst.bar[0], lst.bar[1], lst.bar[2]);
  }
}

static void digits_fetch(void) {
  char path[120];
  pthread_mutex_lock(&mu);
  snprintf(path, sizeof path, "%s", lst.digits_path);
  pthread_mutex_unlock(&mu);
  int w, h;
  uint8_t *img = get_png(path, 4, &w, &h);
  pthread_mutex_lock(&mu);
  if (img && !strcmp(path, lst.digits_path) && h == lst.dh) free(lst.digits), lst.digits = img, lst.dw = w, lst.npgen++;
  else free(img), lst.np_due = now_s() + 10;
  pthread_mutex_unlock(&mu);
}

// Scrubbing: a finger on the progress bar moves the bar and clock; letting go seeks there.
static struct { int active, pos; } scrub;  // main thread (read under mu by np_pos)

// Where the player is now, in ms (call with mu held).
static int np_pos(double t) {
  if (scrub.active) return scrub.pos;
  double p = lst.np_prog + (lst.np_playing ? (t - lst.np_at) * 1000 : 0);
  return p < 0 ? 0 : p > lst.np_dur ? lst.np_dur : (int)p;
}

// Copy a box of the page back to the screen (erases what the device drew there).
static void restore(const page_t *p, int x0, int y0, int w, int h) {
  if (ov.px || ov.done) return;  // only what is drawn
  for (int y = y0; y < y0 + h && y < p->h; y++)
    for (int x = x0; x < x0 + w && x < p->w; x++) {
      const uint8_t *s = p->rgb + ((size_t)y * p->w + x) * 3;
      plot(x, y, pack(s[0], s[1], s[2]));
    }
}

// A slider's handle instead of the fill (handle() in winamp.mjs).
static void knob_paint(const page_t *p, int pos_ms) {
  static const uint8_t C[4][3] = {{180, 184, 202}, {242, 244, 251}, {86, 90, 114}, {28, 30, 46}};
  int w = lst.kw, h = lst.kh, x0 = lst.bx + (int)((long long)(lst.bw - w) * pos_ms / lst.np_dur), y0 = lst.by + (lst.bh - h) / 2;
  restore(p, lst.bx - 2, y0 - 1, lst.bw + 4, h + 2);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int lo = x >= w - 2 || y >= h - 2, hi = x < 2 || y < 2, in = y >= 7 && y < h - 7 && (x == w / 2 - 5 || x == w / 2 - 4 || x == w / 2 + 3 || x == w / 2 + 4);
      const uint8_t *c = C[hi && !(lo && x + y >= w) ? 1 : lo ? 2 : in ? 2 : 0];
      plot(x0 + x, y0 + y, pack(c[0], c[1], c[2]));
    }
}
// Progress bar fill and elapsed time at position pos_ms over the page p (call with mu held).
typedef struct { const page_t *p; int pos; } np_arg_t;
static void np_draw(const void *arg);
static void np_paint(const page_t *p, int pos_ms) {
  int x0 = lst.bx - 28 > 0 ? lst.bx - 28 : 0, y0 = lst.by - 24 > 0 ? lst.by - 24 : 0, x1 = lst.bx + lst.bw + 28, y1 = lst.cy + 24;
  if (y1 < lst.by + lst.bh + 24) y1 = lst.by + lst.bh + 24;
  if (lst.vk && lst.vy + lst.vh <= lst.by && y0 < lst.vy + lst.vh) y0 = lst.vy + lst.vh;  // not over the visualizer
  if (p->rgb) lit(p->rgb, p->w, 0, 0, x0, y0, (x1 < p->w ? x1 : p->w) - x0, (y1 < p->h ? y1 : p->h) - y0, np_draw, &(np_arg_t){p, pos_ms});
}
static void np_draw(const void *arg) {
  const page_t *p = ((const np_arg_t *)arg)->p;
  int pos_ms = ((const np_arg_t *)arg)->pos;
  if (!lst.bw || !p->rgb || strcmp(lst.np_id, "-") == 0 || lst.np_dur <= 0) return;
  if (lst.kw) knob_paint(p, pos_ms);
  else restore(p, lst.bx, lst.by, lst.bw, lst.bh);
  int fw = (int)((long long)lst.bw * pos_ms / lst.np_dur), r = skin->max_r && skin->max_r < 4 ? 0 : lst.bh / 2;
  if (fw > 0 && fw < lst.bh) fw = lst.bh;
  const uint8_t *c = lst.np_playing ? lst.fillc : lst.pausedc;
  for (int y = 0; y < lst.bh && !lst.kw; y++) {  // rounded ends
    double dy = y + 0.5 - lst.bh / 2.0;
    int in = r ? r - (int)(sqrt((double)r * r - dy * dy) + 0.5) : 0;
    for (int x = in; x < fw - in; x++) plot(lst.bx + x, lst.by + y, pack(c[0], c[1], c[2]));
  }
  if (!lst.digits || !lst.dh) return;
  int top = lst.cy - lst.dbase, s = pos_ms / 1000;
  char txt[16];
  snprintf(txt, sizeof txt, "%d:%02d", s / 60, s % 60);
  restore(p, lst.cx, top, 7 * lst.dcw[0] + lst.dcw[10], lst.dh);
  int x = lst.cx;
  for (const char *q = txt; *q; q++) {
    int k = *q == ':' ? 10 : *q - '0', sx = 0;
    if (k < 0 || k > 10) continue;
    for (int i = 0; i < k; i++) sx += lst.dcw[i];
    for (int y = 0; y < lst.dh && top + y < p->h; y++)
      for (int xx = 0; xx < lst.dcw[k] && x + xx < p->w; xx++) {
        const uint8_t *g = lst.digits + ((size_t)y * lst.dw + sx + xx) * 4, *b = p->rgb + ((size_t)(top + y) * p->w + x + xx) * 3;
        if (!g[3]) continue;
        uint8_t o[3];
        for (int j = 0; j < 3; j++) o[j] = (uint8_t)((b[j] * (255 - g[3]) + g[j] * g[3] + 127) / 255);
        plot(x + xx, top + y, pack(o[0], o[1], o[2]));
      }
    x += lst.dcw[k];
  }
}

// ---------------------------------------------------------------- the visualizer (viz.c)
#include "viz.h"
static struct {  // main thread
  uint32_t *px, *bg;
  int on, rest, kind, mode, x, y, w, h, pos, dur, playing, frames;
  unsigned gen;  // the page bg is from
  char id[48];
  double due, at, busy;
} vz;
static void viz_off(void) { free(vz.px), free(vz.bg), memset(&vz, 0, sizeof vz); }
static void viz_look(const page_t *p, double t) {  // is there one on this page, and for what; call with mu held
  int on = lst.vk && lst.look == p->look && lst.np_dur > 0 && strcmp(lst.np_id, "-") && lst.vx + lst.vw <= p->w && lst.vy + lst.vh <= p->h;
  if (!on) { if (vz.px) viz_off(); return; }
  if (!vz.on || vz.gen != p->gen || vz.x != lst.vx || vz.y != lst.vy || vz.w != lst.vw || vz.h != lst.vh) {
    size_t n = (size_t)lst.vw * lst.vh * 4;
    if (vz.w != lst.vw || vz.h != lst.vh || !vz.px) free(vz.px), free(vz.bg), vz.px = malloc(n), vz.bg = malloc(n);
    if (!vz.px || !vz.bg) return viz_off();
    vz.on = 1, vz.kind = lst.vk, vz.x = lst.vx, vz.y = lst.vy, vz.w = lst.vw, vz.h = lst.vh, vz.gen = p->gen, vz.rest = 0;
    for (int y = 0; y < vz.h; y++) {
      const uint8_t *s = p->rgb + ((size_t)(vz.y + y) * p->w + vz.x) * 3;
      for (int x = 0; x < vz.w; x++, s += 3) vz.bg[y * vz.w + x] = (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2];
    }
    const char *q = strstr(settings_q, "&vmode=");
    vz.mode = q && q[7] >= '0' && q[7] < '0' + VIZ_MODES ? q[7] - '0' : 0;
  }
  snprintf(vz.id, sizeof vz.id, "%s", lst.np_id);
  static int demo = -1;  // to see it move with nothing playing: touch /tmp/viz_demo, restart the client
  if (demo < 0) demo = !access("/tmp/viz_demo", F_OK);
  vz.pos = np_pos(t), vz.dur = lst.np_dur;
  if (demo) vz.pos = (int)fmod(t * 1000, vz.dur);
  if ((lst.np_playing || demo) != vz.playing) vz.playing = lst.np_playing || demo, vz.rest = 0;
}
static void viz_show(void) {  // the next frame, straight to the screen
  double t = now_s();
  if (!vz.on || vz.rest || t < vz.due) return;
  vz.due = t + 0.030;
  viz_song(vz.id);
  static const uint8_t bright[3] = {0, 255, 0};
  vz.rest = !viz_frame(vz.px, vz.bg, vz.w, vz.h, vz.kind, vz.mode, skin->light ? bright : ACC, vz.pos, vz.dur, vz.playing, t);
  for (int y = 0; y < vz.h; y++)
    for (int x = 0; x < vz.w; x++) {
      uint32_t c = vz.px[y * vz.w + x];
      plot(vz.x + x, vz.y + y, pack(c >> 16, c >> 8, c));
    }
  vz.busy += now_s() - t;
  if (fb.rot == 0) present_rect[0] = vz.x, present_rect[1] = vz.y, present_rect[2] = vz.w, present_rect[3] = vz.h;
  present();
  if (!vz.frames++) vz.at = t;
  if (vz.frames == 301) logf_("visualizer: %.1f fps, %.1f ms drawing", 300 / (now_s() - vz.at), vz.busy / 301 * 1000), vz.frames = 0, vz.busy = 0;
}
static int viz_tap(int x, int y) {  // the next style
  if (!vz.on || vz.kind != VIZ_FULL || x < vz.x || y < vz.y || x >= vz.x + vz.w || y >= vz.y + vz.h) return 0;
  char kv[16];
  vz.mode = (vz.mode + 1) % VIZ_MODES, vz.rest = 0, vz.due = 0;
  snprintf(kv, sizeof kv, "vmode=%d", vz.mode);
  pthread_mutex_lock(&mu);
  int same = !strcmp(lst.q, settings_q);
  if (settings_put(kv)) settings_save();
  if (same) snprintf(lst.q, sizeof lst.q, "%s", settings_q);  // the list's tiles are still good
  pthread_mutex_unlock(&mu);
  return 1;
}

// ---------------------------------------------------------------- launch pad
// A tap on a Launch tile goes straight to the Mac's helper (GET /run?id=ID&key=...); the tile
// tints while it is sent, then green (ran) or red (failed). Guarded by mu.
static struct { int x, y, w, h, state; double until; } lp;  // state: 0 none, 1 sending, 2 ok, 3 failed
static char pending_launch[28];

// Tint a rounded box of page p toward rgb c by a/256 (call with mu held).
static void tint(const page_t *p, int x0, int y0, int w, int h, int r, const uint8_t *c, int a) {
  for (int y = 0; y < h && y0 + y < p->h; y++) {
    int in = 0;
    if (r && (y < r || y >= h - r)) {
      double dy = (y < r ? r - y : y - (h - r) + 1) - 0.5;
      in = (int)(r - sqrt((double)r * r - dy * dy) + 0.5);
    }
    for (int x = in; x < w - in && x0 + x < p->w; x++) {
      const uint8_t *s = p->rgb + ((size_t)(y0 + y) * p->w + x0 + x) * 3;
      plot(x0 + x, y0 + y, pack((uint8_t)((s[0] * (256 - a) + c[0] * a) >> 8), (uint8_t)((s[1] * (256 - a) + c[1] * a) >> 8), (uint8_t)((s[2] * (256 - a) + c[2] * a) >> 8)));
    }
  }
}

static void lp_paint(const page_t *p) {  // call with mu held
  static const uint8_t green[3] = {52, 211, 153}, red[3] = {248, 113, 113};
  if (!p->rgb || lp.w <= 0) return;
  if (lp.state == 0) restore(p, lp.x, lp.y, lp.w, lp.h);
  else tint(p, lp.x, lp.y, lp.w, lp.h, lp.w < 120 ? lp.w * 9 / 40 : 20, lp.state == 1 ? ACC : lp.state == 2 ? green : red, lp.state == 1 ? 90 : 130);
}

static void launch_send(void) {
  char id[28], h[48], pt[8], path[64];
  pthread_mutex_lock(&mu);
  snprintf(id, sizeof id, "%s", pending_launch), pending_launch[0] = 0;
  snprintf(h, sizeof h, "%s", launch_host), snprintf(pt, sizeof pt, "%s", launch_port);
  pthread_mutex_unlock(&mu);
  snprintf(path, sizeof path, "/run?id=%s", id);
  size_t n;
  uint8_t *r = *h ? http_get_at(h, pt, path, &n, 8) : NULL;
  logf_("launch %s on %s:%s: %s", id, h, pt, r ? "ok" : "failed");
  free(r);
  pthread_mutex_lock(&mu);
  lp.state = r ? 2 : 3, lp.until = now_s() + (r ? 0.6 : 1.5);
  pthread_mutex_unlock(&mu);
}

// ---- rearranging: long-press a tile to lift it, drag, drop. The device reorders the page and its
// tap targets at once (all cells are the same size), then tells the Mac (/move?id=&to=), which
// rewrites its button file and re-registers; the layout is reloaded shortly after.
static char pending_move[80];
static double layout_due;  // reload the layout at this time (0 = on the normal schedule)

static int launch_cells(int *k, int max) {  // tap indices of the launch tiles, in order (mu held)
  int n = 0;
  for (int i = 0; i < ntaps && n < max; i++)
    if (!strncmp(taps[i].page, "launch:", 7)) k[n++] = i;
  return n;
}

static void launch_move_send(void) {
  char path[sizeof pending_move], h[48], pt[8];
  pthread_mutex_lock(&mu);
  snprintf(path, sizeof path, "%s", pending_move), pending_move[0] = 0;
  snprintf(h, sizeof h, "%s", launch_host), snprintf(pt, sizeof pt, "%s", launch_port);
  pthread_mutex_unlock(&mu);
  size_t n;
  uint8_t *r = *h ? http_get_at(h, pt, path, &n, 8) : NULL;
  logf_("%s: %s", path, r ? "saved" : "failed");
  free(r);
  pthread_mutex_lock(&mu);
  layout_due = now_s() + (r ? 6 : 1);  // the Mac re-registers within ~2 s; failed: put the old order back
  pthread_mutex_unlock(&mu);
}

// Move tile `from` to position `to` on the page p and in the tap targets (mu held).
static void launch_reorder(page_t *p, int from, int to) {
  int k[MAXT], n = launch_cells(k, MAXT), order[MAXT];
  if (from < 0 || from >= n || to < 0 || to >= n || from == to || !p->rgb) return;
  for (int i = 0, j = 0; i < n; i++) if (i != from) order[j++] = i;  // order without `from`...
  memmove(order + to + 1, order + to, sizeof order[0] * (n - 1 - to));
  order[to] = from;                                                    // ...then at `to`
  uint8_t *old = malloc((size_t)p->w * p->h * 3);
  char names[MAXT][40];
  if (!old) return;
  memcpy(old, p->rgb, (size_t)p->w * p->h * 3);
  for (int i = 0; i < n; i++) snprintf(names[i], sizeof names[i], "%s", taps[k[i]].page);
  for (int i = 0; i < n; i++) {
    const tap_t *d = &taps[k[i]], *sc = &taps[k[order[i]]];
    for (int y = 0; y < d->h && d->y + y < p->h && sc->y + y < p->h; y++)
      memcpy(p->rgb + ((size_t)(d->y + y) * p->w + d->x) * 3, old + ((size_t)(sc->y + y) * p->w + sc->x) * 3, (size_t)d->w * 3);
  }
  for (int i = 0; i < n; i++) snprintf(taps[k[i]].page, sizeof taps[k[i]].page, "%s", names[order[i]]);
  free(old);
  p->gen++;
}

// Switch the Music list (0 tracks, 1 playlists): blank it now, refetch the page (its card header
// says which list) and the list. Call with mu held.
static void list_switch(int mode) {
  list_mode = mode;
  list_drop_tiles();
  if (lst.n && lst.w > 0) fill(lst.x, lst.y, lst.w, lst.h, lst.card[0], lst.card[1], lst.card[2]), present();
  lst.n = 0, lst.id[0] = 0, lst.pick[0] = 0, lst.gen++;
  page_slot("music")->at = 0;
  kick = 1;
}

// ---------------------------------------------------------------- radar
// /radar.txt: "dx dy dw dh [r]" (r = corner radius), "base PATH", "labels PATH", "frame PATH" x n (oldest first).
// Each frame is NOAA's transparent reflectivity PNG for the box, composited over the
// basemap here; labels.png holds one time label per frame, stacked.
#define RMAX 16
// Memory: a frame is NOAA's overlay, mostly transparent, kept run-length encoded over its own
// palette (rle: per pixel run "count, index", index 0 = clear; rows[y] = offset of row y), and
// composited over the one basemap into one scratch frame when painted. ~3.6 MB instead of
// ~18 MB of composited RGB frames.
typedef struct { char path[112]; uint8_t *rgb; uint32_t *rows; uint8_t pal[256][4]; } rframe_t;  // rgb = the RLE bytes
static struct {
  int g[5], n, lw, lh;
  uint8_t *base, *scratch;  // basemap RGB, and the frame being shown (both g[2] x g[3])
  int scratch_of;           // frame index in scratch, or -1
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

// Fetch the font list if the one on hand is in another look.
static int fonts_due(void) {  // call with mu held
  const void *sk = skin_in(settings_q);
  return fl.n && fl.of != sk && fl.next_of != sk;
}
static void fonts_fetch(void) {
  char path[48];
  int w, h;
  pthread_mutex_lock(&mu);
  const skin_t *sk = skin_in(settings_q);
  pthread_mutex_unlock(&mu);
  snprintf(path, sizeof path, "/fonts.png?skin=%s", sk->font);
  uint8_t *img = get_png(path, 3, &w, &h);
  pthread_mutex_lock(&mu);
  if (img && w == 2 * fl.w && h == fl.n * fl.rowh) free(fl.next), fl.next = img, fl.next_of = sk, fl.gen++;
  else free(img), logf_("fonts: no list"), fl.retry = now_s() + 5;
  pthread_mutex_unlock(&mu);
}
static int fonts_picked(void) {  // the row of the font in use, -1 in a look with its own; call with mu held
  if (skin_in(settings_q) != SKIN) return -1;
  const char *q = strstr(settings_q, "&font=");
  for (int i = 0; q && i < fl.n; i++)
    if (strlen(fl.id[i]) == strcspn(q + 6, "&") && !strncmp(q + 6, fl.id[i], strlen(fl.id[i]))) return i;
  return 0;
}
static int fonts_home(void) {  // where the list opens: the picked row in the middle; call with mu held
  int at = fonts_picked() * fl.rowh - (fl.h - fl.rowh) / 2, max = fl.n * fl.rowh - fl.h;
  return at > max ? (max > 0 ? max : 0) : at < 0 ? 0 : at;
}
static void fonts_paint(const page_t *p, int scroll) {  // call with mu held
  if (fl.next && fl.next_of == p->look) {  // the other one stays: going back needs no fetch
    uint8_t *img = fl.img;
    const void *of = fl.of;
    fl.img = fl.next, fl.of = fl.next_of, fl.next = img, fl.next_of = of;
  }
  if (!fl.img || fl.of != p->look) return;  // its page is still on the way
  int total = fl.n * fl.rowh, picked = fonts_picked();
  for (int y = 0; y < fl.h && scroll + y < total; y++) {
    const uint8_t *s = fl.img + ((size_t)(scroll + y) * 2 * fl.w + ((scroll + y) / fl.rowh == picked ? fl.w : 0)) * 3;
    for (int x = 0; x < fl.w; x++, s += 3) plot(fl.x + x, fl.y + y, pack(s[0], s[1], s[2]));
  }
  if (total > fl.h) {  // scrollbar
    int bh = fl.h * fl.h / total, by = 2 + (int)((long long)(fl.h - 4 - bh) * scroll / (total - fl.h));
    const uint8_t *c = ((const skin_t *)p->look)->faint;
    fill(fl.x + fl.w - 6, fl.y + by, 4, bh, c[0], c[1], c[2]);
  }
}
// A font or look was picked: every stored page, the radar labels and the list are now stale.
static void look_changed(void) {  // call with mu held
  for (int i = 0; i < npages; i++) pages[i].at = 0, pages[i].retry = 0;
  rad.at = 0, rad.retry = 0, fl.retry = 0;
  kick = 1;
  pthread_cond_signal(&wake);
}

// RGBA overlay -> RLE over a palette (0 = transparent). NULL if it has > 255 colors.
static int rle_encode(const uint8_t *f, int w, int h, rframe_t *fr) {
  int np = 1;
  memset(fr->pal, 0, sizeof fr->pal);
  size_t cap = 4096, len = 0;
  uint8_t *out = malloc(cap);
  fr->rows = malloc(sizeof *fr->rows * h);
  for (int y = 0; y < h; y++) {
    fr->rows[y] = (uint32_t)len;
    for (int x = 0; x < w;) {
      const uint8_t *px = f + ((size_t)y * w + x) * 4;
      int idx = 0;
      if (px[3]) {
        for (idx = 1; idx < np && memcmp(fr->pal[idx], px, 4); idx++) {}
        if (idx == np) {
          if (np == 256) return free(out), free(fr->rows), fr->rows = NULL, -1;
          memcpy(fr->pal[np++], px, 4);
        }
      }
      int run = 1;
      while (x + run < w && run < 255) {
        const uint8_t *q = px + run * 4;
        if (idx ? memcmp(q, fr->pal[idx], 4) : q[3] != 0) break;
        run++;
      }
      if (len + 2 > cap) out = realloc(out, cap *= 2);
      out[len++] = (uint8_t)run, out[len++] = (uint8_t)idx;
      x += run;
    }
  }
  fr->rgb = realloc(out, len ? len : 1);
  return 0;
}

static void radar_fetch(void) {
  static uint8_t *base;  // fetch thread's copy of the basemap (rad.base is the same pointer)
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
    uint8_t *nb = get_png(bpath, 3, &bw, &bh);
    if (!nb) return;
    pthread_mutex_lock(&mu);
    free(rad.base), free(rad.scratch);
    rad.base = base = nb, rad.scratch = NULL, rad.scratch_of = -1;
    pthread_mutex_unlock(&mu);
    snprintf(base_path, sizeof base_path, "%s", bpath);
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
      for (int k = 0; k < i; k++) free(nfr[k].rgb), free(nfr[k].rows);
      free(labels);
      return (void)logf_("radar: frame %s failed", fpath[i]);
    }
    int bad_pal = rle_encode(f, w, h, &nfr[i]);
    free(f);
    if (bad_pal) {
      for (int k = 0; k < i; k++) free(nfr[k].rgb), free(nfr[k].rows);
      free(labels);
      return (void)logf_("radar: frame %s has too many colors", fpath[i]);
    }
    fetched++;
  }
  pthread_mutex_lock(&mu);
  for (int i = 0; i < nf; i++)
    for (int j = 0; !nfr[i].rgb && j < rad.n; j++)
      if (rad.fr[j].rgb && !strcmp(rad.fr[j].path, nfr[i].path)) nfr[i] = rad.fr[j], rad.fr[j].rgb = NULL, rad.fr[j].rows = NULL;
  for (int j = 0; j < rad.n; j++) free(rad.fr[j].rgb), free(rad.fr[j].rows);
  rad.scratch_of = -1;
  free(rad.labels);
  memcpy(rad.g, g, sizeof g);
  memcpy(rad.fr, nfr, sizeof nfr);
  rad.n = nf, rad.labels = labels, rad.lw = lw, rad.lh = labels ? lh / nf : 0;
  rad.at = now_s(), rad.retry = 0, rad.gen++;
  pthread_mutex_unlock(&mu);
  logf_("radar: %d frames (%d new) in %.1fs", nf, fetched, now_s() - t0);
}

// The rain's colors as a 1993 screen had them: the nearest of the sixteen, there or not.
static void sixteen(const uint8_t in[256][4], uint8_t out[256][4]) {
  static const uint8_t V[16][3] = {{0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128}, {0, 128, 128}, {192, 192, 192}, {128, 128, 128}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
  for (int i = 0; i < 256; i++) {
    int best = 1 << 30;
    for (int k = 0; k < 16; k++) {
      int d = 0;
      for (int c = 0; c < 3; c++) d += (in[i][c] - V[k][c]) * (in[i][c] - V[k][c]);
      if (d < best) best = d, memcpy(out[i], V[k], 3);
    }
    out[i][3] = in[i][3] > 90 ? 255 : 0;
  }
}

// Paint radar frame i (call with mu held): the frame, its time label and a progress bar.
static void radar_time(const void *arg);
static void radar_paint(int i) {
  if (i < 0 || i >= rad.n || !rad.fr[i].rgb || !rad.base) return;
  const int *g = rad.g;
  if (!rad.scratch) rad.scratch = malloc((size_t)g[2] * g[3] * 3), rad.scratch_of = -1;
  if (!rad.scratch) return;
  if (rad.scratch_of != i) {  // basemap + this frame's overlay
    const rframe_t *fr = &rad.fr[i];
    uint8_t vga[256][4];
    if (skin->light) sixteen(fr->pal, vga);
    for (int y = 0; y < g[3]; y++) {
      if (skin->light && y & 1) {  // its pixels are two by two of ours
        memcpy(rad.scratch + (size_t)y * g[2] * 3, rad.scratch + (size_t)(y - 1) * g[2] * 3, (size_t)g[2] * 3);
        continue;
      }
      const uint8_t *r = fr->rgb + fr->rows[y];
      uint8_t *o = rad.scratch + (size_t)y * g[2] * 3;
      const uint8_t *b = rad.base + (size_t)y * g[2] * 3;
      uint8_t *m = skin->tube ? o : (uint8_t *)b;
      for (int x = 0; x < g[2];) {
        int run = r[0], idx = r[1];
        r += 2;
        if (skin->tube)  // the map in green, the rain in its own colors
          for (int k = x * 3; k < (x + run) * 3; k += 3) {
            uint32_t c = tube_lut[0][LUMA(b[k], b[k + 1], b[k + 2])];
            m[k] = c >> 16, m[k + 1] = c >> 8 & 255, m[k + 2] = c & 255;
          }
        if (!idx) memcpy(o + x * 3, m + x * 3, (size_t)run * 3);
        else {
          const uint8_t *c = skin->light ? vga[idx] : fr->pal[idx];
          for (int k = x; k < x + run; k++)
            if (skin->light && !m[k * 3 + 2]) memcpy(o + k * 3, m + k * 3, 3);  // towns and roads (no blue in them) stay on top
            else for (int ch = 0; ch < 3; ch++) o[k * 3 + ch] = (uint8_t)((m[k * 3 + ch] * (255 - c[3]) + c[ch] * c[3] + 127) / 255);
        }
        x += run;
      }
      for (int x = 0; skin->light && x + 1 < g[2]; x += 2) memcpy(o + (x + 1) * 3, o + x * 3, 3);
      for (int x = 0; skin->tube && y % 3 == (301 - g[1]) % 3 && x < g[2] * 3; x++) o[x] = (uint8_t)(o[x] * 169 >> 8);  // its scan lines
    }
    rad.scratch_of = i;
  }
  const uint8_t *f = rad.scratch;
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
  int ty = g[1] + g[3] - rad.lh - 60, tw = (rad.lw ? rad.lw : 200) + 60;
  if (ty < g[1]) ty = g[1];
  lit(rad.scratch, g[2], g[0], g[1], g[0], ty, tw < g[2] ? tw : g[2], g[1] + g[3] - ty, radar_time, &i);
}
static void radar_time(const void *arg) {  // which frame it is, over the map
  const int *g = rad.g, i = *(const int *)arg;
  int lx = g[0] + 14, ly = g[1] + g[3] - rad.lh - 30;  // bottom left: open country SE of San Antonio
  if (rad.labels) {
    const uint8_t *L = rad.labels + (size_t)i * rad.lw * rad.lh * 4;
    for (int y = 0; y < rad.lh; y++)
      for (int x = 0; x < rad.lw; x++, L += 4) {
        if (!L[3]) continue;
        const uint8_t *b = rad.scratch + ((size_t)(ly - g[1] + y) * g[2] + (lx - g[0] + x)) * 3;
        uint8_t c[3];
        for (int k = 0; k < 3; k++) c[k] = (uint8_t)((b[k] * (255 - L[3]) + L[k] * L[3] + 127) / 255);
        plot(lx + x, ly + y, pack(c[0], c[1], c[2]));
      }
  }
  int bw = rad.lw ? rad.lw - 4 : 196, bx = lx + 2, seg = (bw - 4 * (rad.n - 1)) / rad.n;
  for (int k = 0; k < rad.n; k++) {
    const uint8_t *c = k == i ? ACC : k < i ? skin->past : skin->next;
    fill(bx + k * (seg + 4), g[1] + g[3] - 20, seg, 6, c[0], c[1], c[2]);
  }
}

#include "space.c"

// ---------------------------------------------------------------- fetch thread
static int bad;  // the page on screen could not be fetched

static int saver_on;  // the screensaver is up (guarded by mu)
#include "sleep.c"
#include "saver.c"
#include "glitch.c"

// Games (Settings > Games): SD dash/games/NAME.sh starts a game that takes over the screen
// and grabs the touch panel (games/common/pad.c); the dashboard waits, then redraws.
#define GAMES_DIR "/mnt/extsd/dash/games"
static void run_game(const char *name) {
  char sh[96];
  if (strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789") != strlen(name) || strlen(name) > 24) return;
  snprintf(sh, sizeof sh, GAMES_DIR "/%s.sh", name);
  if (access(sh, R_OK)) {
    logf_("game %s: %s not found (is the SD card in?)", name, sh);
    return;
  }
  logf_("game %s: starting", name);
  // 128 MB: drop the decoded pages and radar frames (~50 MB) so the game has room; they're
  // fetched again afterwards. Without this the OOM killer took the dashboard (DOSBox).
  pthread_mutex_lock(&mu);
  for (int i = 0; i < npages; i++) free(pages[i].rgb), pages[i].rgb = NULL;  // the PNGs stay
  free(rad.scratch), rad.scratch = NULL, rad.scratch_of = -1;  // the small RLE frames stay
  free(fl.img), free(fl.next), fl.img = fl.next = NULL, fl.of = fl.next_of = NULL;
  pthread_mutex_unlock(&mu);
  space_free();
  pthread_mutex_lock(&mu);
  in_game = 1;
  pthread_mutex_unlock(&mu);
  pid_t pid = fork();
  if (pid == 0) {
    setpriority(PRIO_PROCESS, 0, 0);
    FILE *oom = fopen("/proc/self/oom_score_adj", "w");  // if memory still runs out, the game goes, not us
    if (oom) fputs("900", oom), fclose(oom);
    execl("/bin/sh", "sh", sh, (char *)NULL);
    _exit(127);
  }
  int st = 0;
  if (pid > 0) waitpid(pid, &st, 0);
  logf_("game %s: ended (%d)", name, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
  last_active = now_s();
  pthread_mutex_lock(&mu);
  in_game = 0, kick = 1;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&mu);
  struct pollfd pf = {.fd = ts.fd, .events = POLLIN};  // drop touches queued meanwhile
  struct input_event ev[32];
  while (ts.fd >= 0 && poll(&pf, 1, 0) > 0 && read(ts.fd, ev, sizeof ev) > 0) {}
}

static void *fetcher(void *arg) {
  (void)arg;
  setpriority(PRIO_PROCESS, 0, 5);  // per-thread on Linux: drawing and taps come first
  double layout_at = now_s() + (ntaps ? 600 : 2), prefetch_at = 0;  // no layout = no taps work: try again at once
  for (;;) {
    char cur[24], other[24] = "";
    int job = 0, tile = -1, sps = 0;  // 1 page on screen, 2 radar, 3 prefetch another page, 4 layout, 5 act, 6 list tile
    pthread_mutex_lock(&mu);
    while (!job) {
      double t = now_s();
      snprintf(cur, sizeof cur, "%s", want);
      page_t *p = page_slot(cur);
      int on_radar = !strcmp(cur, "radar");
      if (!ntaps && t >= layout_at) job = 4;
      else if (asleep) job = t >= layout_at ? 4 : 0;  // the clock's time zone, and where the Mac is
      else if (saver_on) job = t >= layout_at ? 4 : t >= usage_due ? 11 : 0;  // just the layout (the saver's clock) and its usage bars
      else if (*pending_act) job = 5;
      else if (*pending_launch) job = 9;
      else if (*pending_move) job = 10;
      else if (!strcmp(cur, "settings") && fonts_due() && t >= fl.retry) job = 13;  // first: shown together with the page
      else if (kick || (t >= p->retry && (!p->png || t - p->at >= page_refresh(cur)))) job = 1;
      else if (!strcmp(cur, "space") && (sps = space_step(t))) job = 12;
      else if (!strcmp(cur, "music") && (tile = list_missing_tile()) >= 0) job = 6;
      else if (!strcmp(cur, "music") && *lst.digits_path && !lst.digits && t >= lst.np_due) job = 7;
      else if (!strcmp(cur, "music") && p->rgb && t >= lst.np_due) job = 8;
      else if (t >= rad.retry && (!rad.n || t - rad.at >= (on_radar ? 120 : 300))) job = 2;
      else if (t >= layout_at || (layout_due && t >= layout_due)) job = 4;
      else if (t >= prefetch_at) {
        for (int i = 0; i < ntaps && !*other; i++) {
          if (strchr(taps[i].page, ':')) continue;  // an action (set:, act:, launch:...), not a page
          if (!strcmp(taps[i].page, "logs") || !strcmp(taps[i].page, "wifi")) continue;  // only worth fetching while on screen
          if (!strcmp(taps[i].page, "back")) continue;  // the cog closing Settings, not a page
          page_t *q = page_slot(taps[i].page);
          if (strcmp(q->name, cur) && t >= q->retry && (!q->png || t - q->at >= prefetch_s)) snprintf(other, sizeof other, "%s", q->name);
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
    char act[sizeof pending_act] = "";
    if (job == 5) snprintf(act, sizeof act, "%s", pending_act), pending_act[0] = 0;
    else if (job != 9 && job != 10 && job != 13) kick = 0;
    pthread_mutex_unlock(&mu);

    if (job == 5) {  // e.g. Spotify play/pause: send it, then refresh the page it came from
      char path[300];
      if (act[0] == '/') snprintf(path, sizeof path, "%s", act);
      else snprintf(path, sizeof path, "/spotify/act?do=%s", act);
      size_t n;
      uint8_t *r = http_get(path, &n);
      logf_("act %s: %s", act, r ? "ok" : "failed");
      free(r);
      usleep(250 * 1000);  // let the player state settle
      list_fetch(0);       // redraws the page if the track or play state changed
      pthread_mutex_lock(&mu);
      lst.np_due = now_s() + 1;  // and look again shortly (Spotify can be slow to switch)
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
      if (ok && !strcmp(cur, "music")) {
        list_fetch(1);
        pthread_mutex_lock(&mu);
        lst.np_due = now_s() + 2;
        pthread_mutex_unlock(&mu);
      }
      pthread_mutex_lock(&mu);
      if (!strcmp(cur, want)) bad = !ok;
      if (!ok) page_slot(cur)->retry = now_s() + 10;
      pthread_mutex_unlock(&mu);
    } else if (job == 2) {
      radar_fetch();
    } else if (job == 3) {
      int stale = 0;  // pages emptied by a setting change (font): refill them back to back
      pthread_mutex_lock(&mu);
      for (int i = 0; i < npages; i++) stale |= pages[i].png && pages[i].at == 0;
      int list = !strcmp(other, "settings") && fonts_due();
      pthread_mutex_unlock(&mu);
      prefetch_at = now_s() + (stale ? 0.2 : 8);
      if (list) fonts_fetch();
      if (fetch_page(other)) {
        pthread_mutex_lock(&mu);
        page_slot(other)->retry = now_s() + 30;
        pthread_mutex_unlock(&mu);
      } else if (!strcmp(other, "music")) {
        list_fetch(1);
      }
    } else if (job == 6) {
      list_tile_fetch(tile);
    } else if (job == 9) {
      launch_send();
      continue;
    } else if (job == 10) {
      launch_move_send();
      continue;
    } else if (job == 11) {
      usage_fetch();
    } else if (job == 13) {
      fonts_fetch();
      continue;
    } else if (job == 12) {
      space_fetch(sps);
    } else if (job == 7) {
      digits_fetch();
    } else if (job == 8) {  // poll the player (cheap) instead of redrawing the page
      pthread_mutex_lock(&mu);
      lst.np_due = now_s() + 2;
      pthread_mutex_unlock(&mu);
      list_fetch(0);
    } else {
      pthread_mutex_lock(&mu);
      if (layout_due) page_slot("launch")->at = 0;  // after a move: the page in the saved order, too
      layout_due = 0;
      pthread_mutex_unlock(&mu);
      load_layout();
      layout_at = now_s() + (ntaps ? 600 : 4);
    }
  }
  return NULL;
}

// Screen brightness from the "bright" setting (percent, 0 = Night): the panel backlight through
// the sunxi disp driver, as the stock app does (DISP_LCD_SET_BRIGHTNESS, {screen, level}; it never
// goes below 12). Night also darkens the picture. If the driver refuses, dim the picture instead.
#define DISP_LCD_SET_BRIGHTNESS 0x102
static void backlight(void) {  // call with mu held (reads settings_q)
  const char *p = strstr(settings_q, "&bright=");
  if (!p) return;
  int pct = atoi(p + 8);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  unsigned long a[4] = {0, (unsigned long)(12 + 243 * pct / 100), 0, 0};
  int fd = open("/dev/disp", O_RDWR), ok = fd >= 0 && ioctl(fd, DISP_LCD_SET_BRIGHTNESS, a) == 0;
  if (!ok) logf_("backlight: %s; dimming the picture instead", strerror(errno));
  if (fd >= 0) close(fd);
  sw_dim = ok ? (pct == 0 ? 150 : 256) : 64 + 192 * pct / 100;
  logf_("brightness %d%% (backlight %lu, picture %d/256)", pct, ok ? a[1] : 0, sw_dim);
}

static const char *tap_page_locked(int x, int y, const char *cur, char *out, size_t n) {
  pthread_mutex_lock(&mu);
  const char *p = tap_on(x, y, cur);
  if (p) snprintf(out, n, "%s", p);
  pthread_mutex_unlock(&mu);
  return p ? out : NULL;
}

// ---------------------------------------------------------------- main
static int spl_n, spl_drew;
static double spl_first, spl_last, spl_gap, spl_r, spl_b, spl_p;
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
  wifi_init();
  const char *key = getenv("DASH_KEY");
  if (key && *key && strspn(key, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == strlen(key) && strlen(key) < 64)
    snprintf(key_q, sizeof key_q, "&key=%s", key);
  snprintf(settings_sd, sizeof settings_sd, "%s/dash/settings", sd);
  settings_load();
  light_init();
  backlight();
  load_layout();
  last_active = now_s();
  if (!pipe(poke_fd)) fcntl(poke_fd[0], F_SETFL, O_NONBLOCK), fcntl(poke_fd[1], F_SETFL, O_NONBLOCK);
  pthread_t th;
  if (pthread_create(&th, NULL, fetcher, NULL)) return logf_("pthread_create failed"), 1;
  pthread_t pw;
  if (!pthread_create(&pw, NULL, pwr_watch, NULL)) pthread_detach(pw);

  char page[24] = "weather", back_page[24] = "weather";  // back_page: where the cog returns from Settings
  unsigned shown_gen = 0, shown_rgen = 0, shown_lgen = 0, shown_npgen = 0, shown_lggen = 0, shown_flgen = 0;
  int shown_np = -1;  // progress shown: seconds * 4096 + bar pixels
  int shown_lp = 0;   // launch tile flash state on screen
  // Launch tile drag: armed on touch-down over a tile; lifted after a 0.5 s hold.
  struct { int armed, lifted, from, sx, sy, fx, fy, gx, gy, gw, gh; double t0; uint8_t *cell; } dg = {0};
  int shown_bad = -1, rcur = 0, need = 1;
  // Wi-Fi: the splash shows until the first page; with no address for a while the Wi-Fi
  // screen opens by itself.
  int ever_shown = 0, has_ip = 0, wifi_was = 0;
  double ip_check = 0, ip_seen = now_s();
  double rnext = 0, last_touch = now_s();
  int saver_now = 0;  // "Start now" was tapped
  // Playlist scrolling (main thread): position, fling speed, finger state.
  struct {
    double pos, vel, target, vy, lastt, frame_t, touched;
    int anim, armed, dragging, sy, lasty, shown, cur;
    double spos;
    char id[48];
  } ls = {.shown = -1, .cur = -2, .touched = -1e9};
  for (;;) {
    double t = now_s();
    pthread_mutex_lock(&mu);
    page_t *p = page_slot(page);
    page_hot(p, t);
    int on_radar = !strcmp(page, "radar"), on_music = !strcmp(page, "music"), on_launch = !strcmp(page, "launch");
    int on_logs = !strcmp(page, "logs"), on_space = !strcmp(page, "space"), on_fonts = !strcmp(page, "settings") && fl.n;
    int on_wifi = !strcmp(page, "wifi"), splash = !ever_shown && !on_wifi && (!p->rgb || splash_t() < SPLASH_MIN), wifi_bg = on_wifi && p->rgb && has_ip;
    if (!splash && skin_use(skin_in(settings_q))) sk.pan_at = 0, rad.scratch_of = -1;
    if (t >= ip_check) {
      has_ip = net_has_ip(), ip_check = t + 1;
      if (has_ip) ip_seen = t;
    }
    if (!on_wifi && t - ip_seen >= (ever_shown ? 60 : 45)) {  // no Wi-Fi: open the setup screen
      if (strcmp(page, "settings") && strcmp(page, "logs") && strcmp(page, "games") && strcmp(page, "photos")) snprintf(back_page, sizeof back_page, "%s", page);
      snprintf(page, sizeof page, "wifi"), snprintf(want, sizeof want, "wifi");
      kick = 1, bad = 0, need = 1, ip_seen = t;
      pthread_cond_signal(&wake);
      wifi_open(1, ever_shown);
      pthread_mutex_unlock(&mu);
      continue;
    }
    if (on_wifi && wifi_tick(has_ip)) {  // closed: back to the page it was opened from
      wifi_closed();
      snprintf(page, sizeof page, "%s", back_page), snprintf(want, sizeof want, "%s", page);
      kick = 1, bad = 0, need = 1, shown_rgen = 0;
      pthread_cond_signal(&wake);
      pthread_mutex_unlock(&mu);
      continue;
    }
    int nap = 0;
    if (!splash && !ts.down) {
      pthread_mutex_unlock(&mu);
      if ((nap = sleep_due())) sleep_run(nap, sd);
      pthread_mutex_lock(&mu);
    }
    if (nap) {
      need = 1, shown_rgen = 0, last_touch = ip_seen = now_s();
      ls.touched = -1e9, ls.vel = 0, ls.anim = 0;
      pthread_mutex_unlock(&mu);
      continue;
    }
    int idle_min = saver_min();
    if (saver_now || (idle_min && ever_shown && !on_wifi && !splash && !ts.down && t - last_touch >= idle_min * 60)) {
      pthread_mutex_unlock(&mu);
      if (!saver_run(sd) && saver_now) logf_("photos: nothing in %s", photos_dir());
      saver_now = 0, need = 1, shown_rgen = 0, last_touch = ip_seen = now_s();
      ls.touched = -1e9, ls.vel = 0, ls.anim = 0;
      continue;
    }
    int lmax = lst.n * lst.rowh - lst.h;
    if (lmax < 0) lmax = 0;
    if (on_music && lst.n) {
      double dt = ls.frame_t ? t - ls.frame_t : 0;
      if (dt > 0.1) dt = 0.1;
      if (strcmp(ls.id, lst.id)) {  // another playlist: start at the playing row
        snprintf(ls.id, sizeof ls.id, "%s", lst.id);
        ls.pos = lst.cur > 0 ? lst.cur * lst.rowh - lst.h / 3 : 0, ls.cur = lst.cur, ls.vel = 0, ls.anim = 0;
      } else if (lst.cur != ls.cur) {  // new song: follow it unless the list was touched lately
        ls.cur = lst.cur;
        if (lst.cur >= 0 && !ls.dragging && t - ls.touched > 15) ls.target = lst.cur * lst.rowh - lst.h / 3, ls.anim = 1, ls.vel = 0;
      }
      if (ls.anim) {
        if (ls.target < 0) ls.target = 0;
        if (ls.target > lmax) ls.target = lmax;
        ls.pos += (ls.target - ls.pos) * (dt > 0 ? 1 - exp(-dt * 12) : 0.3);
        if (fabs(ls.target - ls.pos) < 1) ls.pos = ls.target, ls.anim = 0;
      } else if (ls.vel && !ls.dragging) {  // fling, slowing down
        ls.pos += ls.vel * dt;
        ls.vel *= exp(-dt * 3.0);
        if (fabs(ls.vel) < 25 || ls.pos <= 0 || ls.pos >= lmax) ls.vel = 0;
      }
      if (ls.pos < 0) ls.pos = 0;
      if (ls.pos > lmax) ls.pos = lmax;
      int th = lst.rowh * lst.per, lo = ((int)ls.pos - lst.h) / th, hi = ((int)ls.pos + 2 * lst.h) / th;
      if (lo < 0) lo = 0;
      if (hi > (lst.n - 1) / lst.per) hi = (lst.n - 1) / lst.per;
      if (lo != lst.lo || hi != lst.hi) {
        lst.lo = lo, lst.hi = hi;
        pthread_cond_signal(&wake);
      }
      ls.frame_t = t;
    } else if ((on_logs && lg.n) || on_fonts) {  // the log and the fonts scroll with the same finger physics
      double dt = ls.frame_t ? t - ls.frame_t : 0;
      if (dt > 0.1) dt = 0.1;
      int gmax = on_fonts ? fl.n * fl.rowh - fl.h : lg.n * lg.rowh - lg.h;
      if (gmax < 0) gmax = 0;
      if (ls.vel && !ls.dragging) {
        ls.pos += ls.vel * dt;
        ls.vel *= exp(-dt * 3.0);
        if (fabs(ls.vel) < 25 || ls.pos <= 0 || ls.pos >= gmax) ls.vel = 0;
      }
      if (ls.pos < 0) ls.pos = 0;
      if (ls.pos > gmax) ls.pos = gmax;
      ls.frame_t = t;
    } else {
      ls.frame_t = 0;
    }
    lg.hold = on_logs && (ls.pos > 0.5 || ls.dragging || ls.vel);  // keep the lines still while read
    int moving = ls.dragging || ls.vel || ls.anim || scrub.active || dg.lifted;
    if (on_wifi || splash) {
      int rx, ry, rw, rh;
      splash_ip = has_ip;
      double t0 = now_s();
      spl_drew = 0;
      if (wifi_render(on_wifi ? p->rgb : NULL, p->w, p->h, wifi_bg, splash, need || (on_wifi && p->gen != shown_gen), &rx, &ry, &rw, &rh)) {
        double t1 = now_s();
        int ux0 = LW, uy0 = LH, ux1 = 0, uy1 = 0;
        for (int k = 0; k < wf_nrect; k++) {
          int *r = wf_rect[k];
          blit_part(wcv, r[0], r[1], r[2], r[3]);
          if (r[0] < ux0) ux0 = r[0];
          if (r[1] < uy0) uy0 = r[1];
          if (r[0] + r[2] > ux1) ux1 = r[0] + r[2];
          if (r[1] + r[3] > uy1) uy1 = r[1] + r[3];
        }
        if (splash && wf_nrect && fb.rot == 0 && !getenv("DASH_SPLASH_FULL"))  // one pan: each waits for a refresh
          present_rect[0] = ux0, present_rect[1] = uy0, present_rect[2] = ux1 - ux0, present_rect[3] = uy1 - uy0;
        double t2 = now_s();
        present();
        if (splash) {  // frame pacing, logged once when the splash ends
          spl_drew = 1;  // the pan waited for the refresh: no touch wait before the next frame
          double n = now_s();
          spl_r += t1 - t0, spl_b += t2 - t1, spl_p += n - t2;
          if (spl_n++ && n - spl_last > spl_gap) spl_gap = n - spl_last;
          if (spl_n == 1) spl_first = n;
          spl_last = n;
        }
      }
      need = 0, wifi_was = 1;
      if (on_wifi) shown_gen = p->gen;
    } else if (p->rgb && (need || wifi_was || (p->gen != shown_gen && !moving) || bad != shown_bad || (on_radar && rad.gen != shown_rgen))) {
      if (spl_n > 1) logf_("splash: %d frames, %.0f fps, longest gap %.0f ms; per frame: draw %.1f, copy %.1f, present %.1f ms", spl_n, (spl_n - 1) / (spl_last - spl_first), spl_gap * 1000, spl_r * 1000 / spl_n, spl_b * 1000 / spl_n, spl_p * 1000 / spl_n), spl_n = 0;
      if (wifi_was) wifi_release();  // 5.8 MB back
      ever_shown = 1, wifi_was = 0;
      blit_rgb(p->rgb, p->w > LW ? LW : p->w, p->h > LH ? LH : p->h);
      if (on_radar && rad.n) {
        if (rad.gen != shown_rgen) rcur = rad.n - 1, rnext = t + 2.0;  // start on the newest
        radar_paint(rcur);
      }
      if (on_launch) lp_paint(p), shown_lp = lp.state;
      if (on_space) space_bg(p->rgb, p->w, p->h), space_paint(1);
      if (on_logs) logs_paint(p->rgb, p->w, (int)ls.pos), ls.shown = (int)ls.pos, shown_lggen = lg.gen;
      if (on_fonts) fonts_paint(p, (int)ls.pos), ls.shown = (int)ls.pos, shown_flgen = fl.gen;
      if (on_music) {
        list_paint((int)ls.pos), ls.shown = (int)ls.pos, shown_lgen = lst.gen;
        np_paint(p, np_pos(t)), shown_np = -1, shown_npgen = lst.npgen;
        vz.rest = 0;
      }
      status_dot(bad);
      present();
      shown_gen = p->gen, shown_bad = bad, shown_rgen = rad.gen, need = 0;
    } else if (on_radar && rad.n && p->rgb && t >= rnext) {
      rcur = (rcur + 1) % rad.n;
      radar_paint(rcur);
      present();
      rnext = t + (rcur == rad.n - 1 ? (frame_ms > 2000 ? frame_ms : 2000) : frame_ms) / 1000.0;
    } else if (on_launch && p->rgb && (lp.state != shown_lp || (lp.state >= 2 && t >= lp.until))) {
      if (lp.state >= 2 && t >= lp.until) lp.state = 0;
      lp_paint(p);
      present();
      shown_lp = lp.state;
    } else if (on_logs && p->rgb && ((int)ls.pos != ls.shown || lg.gen != shown_lggen)) {
      logs_paint(p->rgb, p->w, (int)ls.pos);
      present();
      ls.shown = (int)ls.pos, shown_lggen = lg.gen;
    } else if (on_fonts && p->rgb && ((int)ls.pos != ls.shown || fl.gen != shown_flgen)) {
      fonts_paint(p, (int)ls.pos);
      present();
      ls.shown = (int)ls.pos, shown_flgen = fl.gen;
    } else if (on_music && p->rgb) {
      int dirty = 0;
      if (lst.n && ((int)ls.pos != ls.shown || lst.gen != shown_lgen)) {
        list_paint((int)ls.pos), dirty = 1;
        ls.shown = (int)ls.pos, shown_lgen = lst.gen;
      }
      if (lst.bw && lst.np_dur > 0) {  // the clock ticks and the bar grows here, not on the Worker
        int pos = np_pos(t), key = pos / 1000 * 4096 + (int)((long long)lst.bw * pos / lst.np_dur);
        if (key != shown_np || lst.npgen != shown_npgen) np_paint(p, pos), dirty = 1, shown_np = key, shown_npgen = lst.npgen;
      }
      if (dirty) present();
    }
    if (on_launch && dg.armed && !dg.lifted && ts.down && t - dg.t0 >= 0.5 && p->rgb) {  // lift the tile
      int k[MAXT], n = launch_cells(k, MAXT);
      if (dg.from < n) {
        const tap_t *c = &taps[k[dg.from]];
        dg.gw = c->w, dg.gh = c->h, dg.gx = dg.gy = -1;
        dg.cell = malloc((size_t)c->w * c->h * 3);
        for (int y = 0; dg.cell && y < c->h; y++) memcpy(dg.cell + (size_t)y * c->w * 3, p->rgb + ((size_t)(c->y + y) * p->w + c->x) * 3, (size_t)c->w * 3);
        if (dg.cell) dg.lifted = 1, logf_("lift %s", c->page);
      }
    }
    if (on_launch && dg.lifted && p->rgb) {  // the lifted tile follows the finger; its own cell dims
      int nx = dg.fx - dg.gw / 2, ny = dg.fy - dg.gh / 2 - 12;
      if (nx < 0) nx = 0;
      if (ny < 0) ny = 0;
      if (nx > LW - dg.gw) nx = LW - dg.gw;
      if (ny > LH - dg.gh) ny = LH - dg.gh;
      if (nx != dg.gx || ny != dg.gy) {
        int k[MAXT], n = launch_cells(k, MAXT);
        if (dg.gx >= 0) restore(p, dg.gx, dg.gy, dg.gw, dg.gh);
        if (dg.from < n) tint(p, taps[k[dg.from]].x, taps[k[dg.from]].y, taps[k[dg.from]].w, taps[k[dg.from]].h, 0, BG0, 170);
        for (int y = 0; y < dg.gh; y++)
          for (int x = 0; x < dg.gw; x++) {
            const uint8_t *c = dg.cell + ((size_t)y * dg.gw + x) * 3;
            plot(nx + x, ny + y, pack(c[0], c[1], c[2]));
          }
        dg.gx = nx, dg.gy = ny;
        present();
      }
    }
    int lx = lst.x, ly = lst.y, lw = lst.w, lh = lst.h, in_list = on_music && lst.n > 0;
    if (on_logs) lx = lg.x, ly = lg.y, lw = lg.w, lh = lg.h, in_list = lg.n > 0;
    if (on_fonts) lx = fl.x, ly = fl.y, lw = fl.w, lh = fl.h, in_list = fl.img != NULL;
    int scene = on_space && p->rgb && !need && !splash;
    if (on_music && p->rgb && !splash && !need) viz_look(p, t);
    else if (!on_music && vz.px) viz_off();
    int gl = glitch_in(settings_q), gl_ok = p->rgb && !need && !splash && !on_wifi && !moving && !ts.down;
    pthread_mutex_unlock(&mu);
    if (scene) space_frame();
    if (on_music) viz_show();
    if (glitch_due(gl, t) && gl_ok) glitch_run();

    sd_check(sd);
    int wait_ms = splash ? (spl_drew ? 0 : 4) : on_wifi ? 80 : moving ? 16 : (on_music && lst.np_playing) || (on_launch && (lp.state || dg.armed)) ? 50 : 1000;
    if (on_radar && rad.n) {
      int r = (int)((rnext - now_s()) * 1000);
      wait_ms = r < 0 ? 0 : r < wait_ms ? r : wait_ms;
    }
    if (on_music && vz.on && !vz.rest) {
      int r = (int)((vz.due - now_s()) * 1000) + 1;
      wait_ms = r < 1 ? 1 : r < wait_ms ? r : wait_ms;
    }
    if (scene) wait_ms = 4;  // the pan waited for the screen; leave the fetch thread a moment
    if (touch_poll(wait_ms)) {
      int x = 0, y = 0, ev = touch_events(&x, &y);
      double tn = now_s();
      last_touch = tn;
      if (ev && (on_wifi || splash)) {
        int r = wifi_touch(ev, x, y, wifi_bg, splash);
        if (r == 2) {  // "Choose a network" on the splash
          pthread_mutex_lock(&mu);
          snprintf(page, sizeof page, "wifi"), snprintf(want, sizeof want, "wifi");
          kick = 1, need = 1;
          pthread_cond_signal(&wake);
          pthread_mutex_unlock(&mu);
          wifi_open(1, 0);
        }
        if (r) continue;
      }
      int took = ev && on_space ? space_touch(ev, x, y) : 0;
      if (took == 2) need = 1;  // the page's own panel again
      if (took) continue;
      int inside = in_list && x >= lx && x < lx + lw && y >= ly && y < ly + lh;
      pthread_mutex_lock(&mu);
      int bx = lst.bx + lst.kw / 2, bw = lst.bw - lst.kw, by = lst.by, bh = lst.bh, dur = lst.np_dur;  // a handle's middle
      pthread_mutex_unlock(&mu);
      int on_bar = on_music && bw > 0 && dur > 0 && x >= bx - 16 && x < bx + bw + 16 && y >= by - 26 && y < by + bh + 26;
      int bar_ms = bw > 0 ? (int)((long long)dur * (x < bx ? 0 : x > bx + bw ? bw : x - bx) / bw) : 0;
      if ((ev & TOUCH_DOWN) && on_bar) scrub.active = 1, scrub.pos = bar_ms, inside = 0;
      if (scrub.active) {  // the bar owns this touch until it lifts
        if (ev & TOUCH_MOVE) scrub.pos = bar_ms;
        if (ev & TOUCH_UP) {
          pthread_mutex_lock(&mu);
          snprintf(pending_act, sizeof pending_act, "/spotify/act?do=seek&ms=%d", scrub.pos);
          lst.np_prog = scrub.pos, lst.np_at = tn, lst.npgen++;  // stay there; the poll confirms
          scrub.active = 0;
          pthread_cond_signal(&wake);
          pthread_mutex_unlock(&mu);
          logf_("seek %d:%02d", scrub.pos / 60000, scrub.pos / 1000 % 60);
        }
        ev = 0;
      }
      if (on_launch && (ev & TOUCH_DOWN)) {  // maybe a long-press on a tile
        pthread_mutex_lock(&mu);
        int k[MAXT], n = launch_cells(k, MAXT);
        dg.armed = 0;
        for (int i = 0; i < n; i++)
          if (x >= taps[k[i]].x && x < taps[k[i]].x + taps[k[i]].w && y >= taps[k[i]].y && y < taps[k[i]].y + taps[k[i]].h)
            dg.armed = 1, dg.lifted = 0, dg.from = i, dg.sx = x, dg.sy = y, dg.fx = x, dg.fy = y, dg.t0 = tn;
        pthread_mutex_unlock(&mu);
      }
      if (dg.armed && (ev & TOUCH_MOVE)) {
        dg.fx = x, dg.fy = y;
        if (!dg.lifted && (abs(x - dg.sx) > 14 || abs(y - dg.sy) > 14)) dg.armed = 0;  // moved before the hold: not a lift
      }
      if (dg.armed && (ev & TOUCH_UP)) {
        if (dg.lifted) {  // drop: the cell under the finger, or the last tile past the end
          pthread_mutex_lock(&mu);
          int k[MAXT], n = launch_cells(k, MAXT), to = n - 1;
          for (int i = 0; i < n; i++)
            if (x >= taps[k[i]].x && x < taps[k[i]].x + taps[k[i]].w && y >= taps[k[i]].y && y < taps[k[i]].y + taps[k[i]].h) to = i;
          page_t *lpg = page_slot("launch");
          if (to != dg.from && dg.from < n) {
            snprintf(pending_move, sizeof pending_move, "/move?id=%s&to=%d", taps[k[dg.from]].page + 7, to);
            launch_reorder(lpg, dg.from, to);
            lpg->at = now_s();  // this copy is current; no refetch of the old order before the Mac saves
            pthread_cond_signal(&wake);
            logf_("drop at %d", to);
          } else {
            lpg->gen++;  // put it back: redraw the page
          }
          pthread_mutex_unlock(&mu);
          ev &= ~TOUCH_UP;  // not a tap
        }
        free(dg.cell), dg.cell = NULL;
        dg.armed = dg.lifted = 0;
      }
      if (ev & TOUCH_DOWN) {
        // armed 1: may become a drag or a tap on a row; 2: this touch stopped a fling (no tap)
        ls.armed = inside ? (ls.vel || ls.anim ? 2 : 1) : 0;
        ls.dragging = 0, ls.sy = ls.lasty = y, ls.spos = ls.pos, ls.lastt = tn, ls.vy = 0;
        if (inside) ls.vel = 0, ls.anim = 0, ls.touched = tn;
      }
      if ((ev & TOUCH_MOVE) && ls.armed) {
        if (!ls.dragging && abs(y - ls.sy) > 12) ls.dragging = 1;
        if (ls.dragging) {
          ls.pos = ls.spos - (y - ls.sy);
          double dt = tn - ls.lastt;
          if (dt > 0.008) ls.vy = 0.6 * (-(y - ls.lasty) / dt) + 0.4 * ls.vy, ls.lasty = y, ls.lastt = tn;
        }
        ls.touched = tn;
      }
      if (ev & TOUCH_UP) {
        if (ls.dragging) {  // let go: keep going if the finger was still moving
          ls.vel = tn - ls.lastt < 0.1 && fabs(ls.vy) > 150 ? (ls.vy > 6000 ? 6000 : ls.vy < -6000 ? -6000 : ls.vy) : 0;
          ls.dragging = ls.armed = 0, ls.touched = tn;
        } else if (ls.armed) {  // a tap on a row: play it
          int pick = ls.armed == 1;
          ls.armed = 0;
          pthread_mutex_lock(&mu);
          int row = on_music && lst.rowh ? ((int)ls.pos + y - lst.y) / lst.rowh : on_fonts ? ((int)ls.pos + y - fl.y) / fl.rowh : -1;
          if (on_fonts && pick && row >= 0 && row < fl.n) {  // a font: the standard look in it
            char kv[24];
            snprintf(kv, sizeof kv, "font=%s", fl.id[row]);
            if (settings_put(kv) | settings_put("skin=standard")) fl.gen++, look_changed(), settings_save();
          }
          if (on_music && pick && lst.n && *lst.pick && row >= 0 && row < lst.n) {
            snprintf(pending_act, sizeof pending_act, "%s&i=%d", lst.pick, row);
            logf_("list pick %d (%s)", row, list_mode ? "playlist" : "track");
            if (list_mode) {  // a playlist: start it and go back to its tracks
              list_switch(0);
            } else {
              lst.cur = ls.cur = row, lst.gen++;  // show it at once; list.txt confirms
            }
            pthread_cond_signal(&wake);
          }
          ls.vel = 0;
          pthread_mutex_unlock(&mu);
        } else if (on_music && viz_tap(x, y)) {
        } else {
          char pg[40] = "";
          const char *got = tap_page_locked(x, y, page, pg, sizeof pg);
          if (!strcmp(pg, "back")) snprintf(pg, sizeof pg, "%s", back_page);  // the cog again: close Settings
          if (got && !strncmp(pg, "set:", 4)) {
            pthread_mutex_lock(&mu);
            int bright = !strncmp(pg + 4, "bright=", 7), glitch = !strncmp(pg + 4, "glitch=", 7);
            if (glitch && strcmp(skin_in(settings_q)->font, "cyber")) {  // that spot is empty in the other looks
            } else if (glitch || bright || !strncmp(pg + 4, "saver=", 6) || !strncmp(pg + 4, "slide=", 6)) {  // shown at once, saved after
              if (settings_put(pg + 4)) {
                page_t *cp = page_slot(page);
                if (bright) backlight();
                settings_sync(cp);
                if (cp->rgb) blit_rgb(cp->rgb, cp->w > LW ? LW : cp->w, cp->h > LH ? LH : cp->h);
                if (cp->rgb && on_fonts) fonts_paint(cp, (int)ls.pos);
                if (cp->rgb) status_dot(bad), present();
                logf_("shown in %.0f ms", (now_s() - tn) * 1000);
                settings_save();
              }
              if (glitch && (gl_every = glitch_in(settings_q))) gl_next = 0;  // one at once, to see it
            } else if (settings_put(pg + 4)) {  // a look: tint its card now; the page in it follows
              page_t *cp = page_slot(page);
              for (int i = 0; i < ntaps; i++)
                if (cp->rgb && !strcmp(taps[i].page, pg) && x >= taps[i].x && x < taps[i].x + taps[i].w && y >= taps[i].y && y < taps[i].y + taps[i].h)
                  tint(cp, taps[i].x, taps[i].y, taps[i].w, taps[i].h, corner(18), ACC, 110), present();
              look_changed();
              settings_save();
            }
            pthread_mutex_unlock(&mu);
          } else if (!strncmp(pg, "launch:", 7)) {
            pthread_mutex_lock(&mu);
            for (int i = 0; i < ntaps; i++)  // the tile's box, for the flash
              if (!strcmp(taps[i].page, pg) && x >= taps[i].x && x < taps[i].x + taps[i].w && y >= taps[i].y && y < taps[i].y + taps[i].h)
                lp.x = taps[i].x, lp.y = taps[i].y, lp.w = taps[i].w, lp.h = taps[i].h;
            if (launch_icon > 0 && launch_icon < lp.w)  // just the icon
              lp.x += (lp.w - launch_icon) / 2, lp.y += launch_icon_top, lp.w = lp.h = launch_icon;
            if (!*pending_launch && strspn(pg + 7, "abcdefghijklmnopqrstuvwxyz0123456789_-") == strlen(pg + 7)) {
              snprintf(pending_launch, sizeof pending_launch, "%s", pg + 7);
              lp.state = 1, lp.until = tn + 10;
              pthread_cond_signal(&wake);
            }
            pthread_mutex_unlock(&mu);
          } else if (!strcmp(pg, "list:toggle")) {
            pthread_mutex_lock(&mu);
            list_switch(!list_mode);
            pthread_cond_signal(&wake);
            pthread_mutex_unlock(&mu);
            ls.id[0] = 0, ls.touched = -1e9;  // start the other list at its playing row
          } else if (!strncmp(pg, "game:", 5)) {
            run_game(pg + 5);
            need = 1, last_touch = now_s();
          } else if (!strcmp(pg, "saver:start")) {
            saver_now = 1;
          } else if (!strncmp(pg, "act:", 4)) {
            pthread_mutex_lock(&mu);
            if (strspn(pg + 4, "abcdefghijklmnopqrstuvwxyz") == strlen(pg + 4)) snprintf(pending_act, sizeof pending_act, "%s", pg + 4);
            if (!strcmp(pg + 4, "toggle") && lst.np_dur > 0)  // stop or start the clock now; the poll confirms
              lst.np_prog = np_pos(tn), lst.np_at = tn, lst.np_playing = !lst.np_playing, lst.npgen++;
            pthread_cond_signal(&wake);
            pthread_mutex_unlock(&mu);
          } else if (!strcmp(pg, "logs") && !strcmp(page, "logs")) {  // the Logs tab again: back to the newest
            ls.pos = 0, ls.vel = 0, ls.dragging = 0;
          } else if (*pg && strcmp(pg, page)) {
            if (strcmp(page, "settings") && strcmp(page, "logs") && strcmp(page, "wifi") && strcmp(page, "games") && strcmp(page, "photos")) snprintf(back_page, sizeof back_page, "%s", page);
            if (!strcmp(page, "wifi")) wifi_closed();
            snprintf(page, sizeof page, "%s", pg);
            if (!strcmp(page, "wifi")) wifi_open(0, 0);
            pthread_mutex_lock(&mu);
            snprintf(want, sizeof want, "%s", page);
            kick = 1, bad = 0;
            pthread_cond_signal(&wake);
            pthread_mutex_unlock(&mu);
            need = 1, shown_rgen = 0;  // the stored copy goes up at once; a fresh one follows
            if (!strcmp(page, "music") && tn - ls.touched > 15) ls.cur = -2;  // back on Music: show the playing row
            if (!strcmp(page, "logs")) ls.pos = 0, ls.vel = 0, ls.anim = 0, ls.dragging = 0, ls.shown = -1, ls.id[0] = 0;  // newest first; Music re-finds its row after
            if (!strcmp(page, "settings")) {
              pthread_mutex_lock(&mu);
              ls.pos = fonts_home(), ls.vel = 0, ls.anim = 0, ls.dragging = 0, ls.shown = -1, ls.id[0] = 0;
              pthread_mutex_unlock(&mu);
            }
          }
        }
      }
    }
  }
}
