// The Space page's other views (included by space.c): the Moon, the space station, launches, meteor
// showers and eclipses. The Worker sends the facts (/space/sky.txt, "|" between fields); this works out
// where things are, draws the panel beside the scene, and counts down. The Moon needs only the clock.
#define PAN_X 1284  // the panel: over the page's own, which is about space weather
#define PAN_W 308
#define PAN_ROW 376  // the list's first row, screen pixels
#define PAN_ROWH 50
#define PAN_ROWS 4
enum { V_OVER, V_AURORA, V_MOON, V_ISS, V_LAUNCH, V_METEOR, V_ECLIPSE, NVIEW };
#define V_OWN V_MOON  // from here on: views with a panel of their own
static const char *const SP_VIEW[NVIEW] = {"Overview", "Aurora", "Moon", "ISS", "Launches", "Meteors", "Eclipses"};
static int pan_top(int v) { return v == V_MOON ? PAN_ROW - PAN_ROWH : PAN_ROW; }  // the Moon has a row more: now
static int pan_max(int v) { return v == V_MOON ? PAN_ROWS + 1 : PAN_ROWS; }

typedef struct { double t; char id[12], state[20], rocket[32], mission[64], site[48], when[32]; int exact, phase; float lat, lon; } sky_launch_t;  // phase: 0 to come, 1 live, 2 over
typedef struct { double t; char name[24], sky[24], when[24]; int on, zhr, moon; float ra, dec; } sky_shower_t;
typedef struct { sp_ecl_t e; char kind[12], name[28], day[20], see[80]; int tz, seen; } sky_ecl_t;
#define SKY_N 5
typedef struct {
  char place[24], tle[72];
  float lat, lon;
  int has_home, has_orb, known, nl, ns, ne, pass_ok;  // known: the launch list arrived (it may be empty)
  double shift;  // the clocks change then, to shift_tz minutes from UTC; 0 = not soon
  int shift_tz;
  orbit_t orb;
  pass_t pass;
  sky_launch_t l[SKY_N];
  sky_shower_t s[SKY_N];
  sky_ecl_t e[SKY_N];
} sky_t;

static int sky_parse(char *b, sky_t *k) {
  memset(k, 0, sizeof *k);
  char *save = NULL;
  for (char *l = strtok_r(b, "\r\n", &save); l; l = strtok_r(NULL, "\r\n", &save)) {
    char *f[24] = {l}, none[1] = "";
    int n = 1;
    for (char *c = l; *c && n < 24; c++)
      if (*c == '|') *c = 0, f[n++] = c + 1;
    for (int i = n; i < 24; i++) f[i] = none;
#define STR(d, i) snprintf(d, sizeof d, "%s", f[i])
    if (!strcmp(l, "place") && n >= 4) STR(k->place, 1), k->lat = atof(f[2]), k->lon = atof(f[3]), k->has_home = 1;
    else if (!strcmp(l, "iss") && n >= 3) k->has_orb = orbit_init(&k->orb, f[1], f[2]), STR(k->tle, 1);
    else if (!strcmp(l, "clocks") && n >= 3) k->shift = atof(f[1]), k->shift_tz = atoi(f[2]);
    else if (!strcmp(l, "launches")) k->known = 1;
    else if (!strcmp(l, "launch") && n >= 12 && k->nl < SKY_N) {
      sky_launch_t *q = &k->l[k->nl++];
      STR(q->id, 1), q->t = atof(f[2]), q->exact = atoi(f[3]), q->phase = atoi(f[4]);
      STR(q->state, 5), STR(q->rocket, 6), STR(q->mission, 7), STR(q->site, 8), q->lat = atof(f[9]), q->lon = atof(f[10]), STR(q->when, 11);
    } else if (!strcmp(l, "shower") && n >= 11 && k->ns < SKY_N) {
      sky_shower_t *q = &k->s[k->ns++];
      STR(q->name, 1), q->t = atof(f[2]), q->on = atoi(f[3]), q->zhr = atoi(f[4]), q->ra = atof(f[5]), q->dec = atof(f[6]), q->moon = atoi(f[8]), STR(q->sky, 9), STR(q->when, 10);
    } else if (!strcmp(l, "eclipse") && n >= 19 && k->ne < SKY_N) {
      sky_ecl_t *q = &k->e[k->ne];
      q->e.sun = atoi(f[1]), STR(q->kind, 2), q->e.t = atof(f[3]), q->tz = atoi(f[4]);
      for (int i = 0; i < 4; i++) q->e.x[i] = atof(f[5 + i]), q->e.y[i] = atof(f[9 + i]);
      q->e.pen = atof(f[13]), q->e.umb = atof(f[14]), STR(q->name, 15), STR(q->day, 16), STR(q->see, 17), q->seen = atoi(f[18]);
      if (q->e.pen > 0.3f && q->e.pen < 2 && fabsf(q->e.umb) < q->e.pen) k->ne++;
    }
  }
  return k->has_home || k->ns || k->ne;
}

// ---- what the scene shows
static struct {
  sky_t k;
  int have, pick[NVIEW], row, half_of;  // pick: which launch, shower or eclipse; row: the list row under the finger
  double pickt[NVIEW], pan_at, half;    // pickt: the picked one's time, to find it again in a new list
  float orb[97][3], pads[SKY_N][3];
  double orb_at, ecl_t;
  sp_scene_t s;
  uint32_t *pan, bg[600];
  uint8_t *places;
  char *names, *name[256];
  int nnames;
  double lat, lon, alt, speed;
  sp_luna_t luna;
  double ph[4], up_at, up_end, rise, set;  // the next quarters; when the Moon is up, worked out for up_at, good until up_end
  int phq[4], nph, isup, moving, upick;
  double mt, mfrom, mgoal, mgo, luna_at, mlit, mang, mkm;  // the time shown, on its way from mfrom to mgoal since mgo
  float ty, tp;                                            // the finger's turn, eased
} sk = {.row = -1};
static double sky_utc(void) {
  pthread_mutex_lock(&mu);
  double u = clk_utc ? clk_utc + (now_s() - clk_at) : 0;
  pthread_mutex_unlock(&mu);
  return u;
}
static int sky_count(int v) { return v == V_MOON ? sk.nph + 1 : v == V_LAUNCH ? sk.k.nl : v == V_METEOR ? sk.k.ns : v == V_ECLIPSE ? sk.k.ne : 0; }
static double sky_time(int v, int i) { return v == V_MOON ? sk.ph[i - 1] : v == V_LAUNCH ? sk.k.l[i].t : v == V_METEOR ? sk.k.s[i].t : sk.k.e[i].e.t; }
static void sky_pick(int v, int i) { sk.pick[v] = i, sk.pickt[v] = i ? sky_time(v, i) : 0; }  // the first one stays "the next one"
static void sky_adopt(const sky_t *k) {
  sk.k = *k, sk.have = 1, sk.orb_at = 0, sk.pan_at = 0;
  for (int v = V_LAUNCH; v <= V_ECLIPSE; v++) {
    int n = sky_count(v), at = 0;
    for (int i = 1; i < n && sk.pickt[v]; i++)
      if (fabs(sky_time(v, i) - sk.pickt[v]) < (v == V_LAUNCH ? 7200 : 60)) at = i;
    sk.pick[v] = at;
    if (!at) sk.pickt[v] = 0;
  }
  for (int i = 0; i < sk.k.nl; i++) sp_dir(sk.k.l[i].lat, sk.k.l[i].lon, sk.pads[i]);
}
static const char *sky_place(double lat, double lon) {
  if (!sk.places || !sk.nnames) return "";
  int y = (int)clampd((90 - lat) * 2, 0, 359), x = (int)((lon + 180) * 2) % 720;
  int i = sk.places[y * 720 + (x < 0 ? x + 720 : x)];
  return i < sk.nnames ? sk.name[i] : "";
}
static void moon_list(double utc) {  // the next four quarters; the picked one stays picked until it has passed
  if (sk.nph && utc < sk.ph[0] && sk.ph[0] - utc < 9 * 86400) return;
  double t = utc;
  for (int i = 0; i < 4; i++) sk.ph[i] = moon_phase(t, &sk.phq[i]), t = sk.ph[i] + 3600;
  sk.nph = 4, sk.pick[V_MOON] = 0;
  for (int i = 1; i <= 4; i++)
    if (sk.pickt[V_MOON] && fabs(sk.ph[i - 1] - sk.pickt[V_MOON]) < 3600) sk.pick[V_MOON] = i;
  if (!sk.pick[V_MOON]) sk.pickt[V_MOON] = 0;
}
static double moon_goal(double utc) { return sk.pick[V_MOON] ? sk.ph[sk.pick[V_MOON] - 1] : utc; }
static void moon_time(double utc, double now) {  // sweeps to the picked date
  double to = moon_goal(utc);
  if (!sk.mt) sk.mt = sk.mgoal = to, sk.mgo = 0;
  if (fabs(to - sk.mgoal) > 600) sk.mfrom = sk.mt, sk.mgo = now;
  sk.mgoal = to;
  double q = sk.mgo ? (now - sk.mgo) / clampd(1.0 + fabs(to - sk.mfrom) / 86400 * 0.14, 1, 4.5) : 1;
  sk.moving = q < 1, q = clampd(q, 0, 1), q = q * q * q * (q * (q * 6 - 15) + 10);
  sk.mt = q < 1 ? sk.mfrom + (to - sk.mfrom) * q : to;
}
static void moon_scene(void) {  // the Earth turned to that time, the Moon where it hangs then
  if (fabs(sk.mt - sk.luna_at) > 20) {
    moon_t m;
    moon_at(sk.mt, &m), sk.luna_at = sk.mt;
    sk.mlit = m.lit, sk.mang = m.angle, sk.mkm = m.km;
    sp_attitude(sk.mt);
    float v[3];
    sp_luna_t *l = &sk.luna;
#define TO_WORLD(d, o) (v[0] = d[0], v[1] = d[1], v[2] = d[2], sp_e2w(v, o))
    TO_WORLD(m.dir, l->pos), TO_WORLD(m.sun, l->sun);
    for (int i = 0; i < 3; i++) TO_WORLD(m.axis[i], l->axis[i]), l->pos[i] *= SP_MOON_D;
    l->shine = 1 - (float)m.lit;
  } else sp_attitude(sk.luna_at);
}
static void sky_dir_cam(const float w[3], sp_cam_t *g) { g->yaw = atan2f(w[1], w[0]), g->pitch = asinf(clampd(w[2], -1, 1)); }
// Fills sk.s and the camera for the view; t: the animation's clock. Turns the Earth to the right time.
static void sky_scene(int v, double utc, double t, double in_view, sp_cam_t *g) {
  sp_scene_t *s = &sk.s;
  float wx = s->wx, w[3];
  memset(s, 0, sizeof *s);
  s->wx = wx, s->has_home = v >= V_ISS && sk.k.has_home;
  sp_dir(sk.k.lat, sk.k.lon, s->home);
  *g = (sp_cam_t){.yaw = 2.6f, .pitch = 0.3f, .dist = 4.6f, .uz = 1};
  if (v == V_MOON && utc) {
    moon_list(utc), moon_time(utc, now_s()), moon_scene();
    const sp_luna_t *l = &sk.luna;
    float d[3] = {-l->pos[0] / SP_MOON_D, -l->pos[1] / SP_MOON_D, -l->pos[2] / SP_MOON_D};
    float px = 206 * 384400 / (float)sk.mkm, far = SP_MOON_R * sqrtf(1 + 950 * 950 / (px * px)), low = far * 21 / 950;  // nearer is bigger, as in the sky
    sky_dir_cam(d, g);
    g->pitch += 0.05f * sin(t * 0.11), g->yaw += 0.13f * sin(t * 0.083);
    g->dist = far, g->tx = l->pos[0] - l->axis[2][0] * low, g->ty = l->pos[1] - l->axis[2][1] * low, g->tz = l->pos[2] - l->axis[2][2] * low;
    g->ux = l->axis[2][0], g->uy = l->axis[2][1], g->uz = l->axis[2][2], s->luna = l;
    return;
  }
  if (v != V_ECLIPSE && utc) sp_attitude(utc);
  if (v == V_ISS && sk.k.has_orb && utc) {
    double r[3], vel[3], p[3], q[3], gm = orbit_gmst(utc);
    orbit_at(&sk.k.orb, utc, r, vel), orbit_earth(r, gm, p), orbit_earth(vel, gm, q), orbit_geo(p, &sk.lat, &sk.lon, &sk.alt);
    double d = sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), sp = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), sun[3];
    sk.speed = sp;
    orbit_sun(utc, sun), s->lit = orbit_lit(p, sun);
    for (int i = 0; i < 3; i++) s->iss[i] = p[i] / d * SP_ISS_R, s->fwd[i] = q[i] / sp;
    if (fabs(utc - sk.orb_at) > 3) {  // half an orbit back to half an orbit ahead
      sk.orb_at = utc;
      for (int k = 0; k < 97; k++) {
        orbit_at(&sk.k.orb, utc + (k - 48) * 58.0, r, vel), orbit_earth(r, gm, p), d = sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        for (int i = 0; i < 3; i++) sk.orb[k][i] = p[i] / d * SP_ISS_R;
      }
    }
    s->norbit = 97, s->orbit = (const float(*)[3])sk.orb;
    sp_e2w(s->iss, w);
    float m = 1 / SP_ISS_R, n[3] = {w[0] * m, w[1] * m, w[2] * m};
    sky_dir_cam(n, g);
    // from the south, so north stays up; over the north the station also stands upright on the horizon
    float h = (float)clampd(n[2] * 2.5, 0, 1);
    g->pitch = clampd(g->pitch - 0.62f + 0.05f * sin(t * 0.11), -1.30, 1.35), g->yaw += 0.42f + 0.12f * sin(t * 0.07);
    g->dist = 2.7f, g->tx = n[0] * 0.80f, g->ty = n[1] * 0.80f, g->tz = n[2] * 0.80f, g->ux = n[0] * h, g->uy = n[1] * h, g->uz = n[2] * h + 1 - h;
  } else if (v == V_LAUNCH && sk.k.nl) {
    const sky_launch_t *l = &sk.k.l[sk.pick[v]];
    s->npad = sk.k.nl, s->pad = sk.pick[v], s->pads = (const float(*)[3])sk.pads;
    int gone = l->phase == 2, up = l->phase == 1;  // lifts off once it is confirmed, not at the planned second
    double c = fmod(in_view, 10);
    s->up = gone ? -1 : up ? (c < 1 ? 0.0004f : 0.0004f + 0.022f * (c - 1) * (c - 1)) : 0;
    if (up && c > 9.4) s->up = -1;
    sp_e2w(sk.pads[s->pad], w), sky_dir_cam(w, g);  // from the south: the rocket and north both point up
    g->pitch -= 0.80f + 0.05f * sin(t * 0.09), g->yaw += 0.22f * sin(t * 0.075);
    g->dist = 2.75f, g->tx = w[0] * 0.92f, g->ty = w[1] * 0.92f, g->tz = w[2] * 0.92f, g->ux = w[0], g->uy = w[1], g->uz = w[2];
  } else if (v == V_METEOR && sk.k.ns) {
    const sky_shower_t *m = &sk.k.s[sk.pick[v]];
    sp_dir(m->dec, m->ra - (float)(orbit_gmst(utc ? utc : 1.8e9) * 180 / M_PI), s->rad);
    s->zhr = m->zhr > 0 ? m->zhr : 1;
    sp_e2w(s->rad, w);
    float x = w[0] * 0.55f - 0.60f, y = w[1] * 0.55f + 0.62f, z = w[2] * 0.30f, n = 1 / sqrtf(x * x + y * y + z * z + 1e-6f), d[3] = {x * n, y * n, z * n};
    sky_dir_cam(d, g);  // from the night side, with the stream coming in across the picture
    g->pitch = clampd(g->pitch + 0.05f * sin(t * 0.08), -1.1, 1.1), g->yaw += 0.12f * sin(t * 0.06), g->dist = 5.0f;
  } else if (v == V_ECLIPSE && sk.k.ne) {
    const sky_ecl_t *q = &sk.k.e[sk.pick[v]];
    if (sk.ecl_t != q->e.t) sk.ecl_t = q->e.t, sk.half = sp_ecl_half(&q->e), sp_ecl_path(&q->e);
    double c = fmod(in_view, 26);
    s->ecl = &q->e, s->ecl_h = (float)(sk.half * (clampd(c / 24, 0, 1) * 2 - 1));
    sp_attitude(q->e.t + s->ecl_h * 3600);
    if (q->e.sun) *g = (sp_cam_t){0.74f + 0.08f * sin(t * 0.09), 0.24f + 0.05f * sin(t * 0.07), 4.9f, 1.10f, 0.12f, 0, 0, 0, 1};
    else *g = (sp_cam_t){0.10f * sin(t * 0.09), 0.06f, 4.5f, SP_LUNAR_X, 0, q->e.y[0] * 0.35f, 0, 0, 1}, s->has_home = 0;
  }
}

// ---- the panel
#define K_INK INK
#define K_SUB SUB
#define K_FAINT (skin->faint2)
#define K_ACC ACC
#define K_OK OK
#define K_WARN (skin->warn)
#define K_BAD BAD
static uint32_t *tx_buf;  // where text goes
static int tx_w, tx_h;
static void tx_to(uint32_t *b, int w, int h) { tx_buf = b, tx_w = w, tx_h = h; }
static int px(int x) { return x - PAN_X; }
static void pt(face_t *f, int y, const char *s, const uint8_t *c) { sp_text(f, px(1292), y - SPY, s, c); }
static void fit_to(face_t *f, const char *s, int w, char *o, size_t n) {  // cut short with ".." to fit
  snprintf(o, n, "%s", s);
  if (text_w(f, o) <= w) return;
  for (int k = (int)strlen(o); k > 0; k--) {
    o[k] = 0;
    while (k > 0 && o[k - 1] == ' ') o[--k] = 0;
    if (text_w(f, o) + text_w(f, "..") <= w && (size_t)k + 3 < n) return (void)strcat(o, "..");
  }
}
#define PAN_TW 268
static int pt_wrap(face_t *f, int y, int dy, int max, const char *s, const uint8_t *c) {  // words over up to max lines; the next free baseline
  char l[96], o[100];
  for (int n = 0; n < max && *s; n++, y += dy) {
    int k = 0, cut = 0;
    if (n == max - 1) { fit_to(f, s, PAN_TW, o, sizeof o), pt(f, y, o, c); return y + dy; }
    for (; s[k] && k < 95; k++) {
      l[k] = s[k], l[k + 1] = 0;
      if (text_w(f, l) > PAN_TW) break;
      if (s[k] == ' ' || s[k] == '-') cut = k + (s[k] == '-');
    }
    if (s[k] && cut) k = cut;
    snprintf(l, sizeof l, "%.*s", k, s), pt(f, y, l, c);
    for (s += k; *s == ' ';) s++;
  }
  return y;
}
static void pan_card(int y, int h, const uint8_t *fill, const uint8_t *edge) {
  int w = PAN_W - 4, y0 = y - SPY;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      double d = sd_rrect(i + 0.5f, j + 0.5f, 1, 1, w - 2, h - 2, corner(12));
      int a = (int)(clampd(0.5 - d, 0, 1) * 255), r = (int)(clampd(1.0 - fabs(d), 0, 1) * 255);
      if (y0 + j < 0 || y0 + j >= SP_H) continue;
      uint32_t *p = &sk.pan[(y0 + j) * PAN_W + i];
      if (a) *p = sp_over(*p, fill, a);
      if (r) *p = sp_over(*p, edge, r);
    }
}
static void sky_fixed(double t, int tz, struct tm *m) {
  time_t u = (time_t)t + tz * 60;
  gmtime_r(&u, m);
}
static void sky_local(double t, int tz, struct tm *m) { sky_fixed(t, sk.k.shift && t >= sk.k.shift ? sk.k.shift_tz : tz, m); }  // tz: today's
static void sky_clock(const struct tm *m, char *o, size_t n) { snprintf(o, n, "%d:%02d %s", m->tm_hour % 12 ? m->tm_hour % 12 : 12, m->tm_min, m->tm_hour < 12 ? "AM" : "PM"); }
static const char *const DAY3[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, *const MON3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *compass(double az) {
  static const char *const N[8] = {"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"};
  return N[(int)floor(az / 45 + 0.5) & 7];
}
static void pan_title(const char *s) {  // Windows writes "Meteor shower"
  char o[24];
  snprintf(o, sizeof o, "%s", s);
  for (char *c = o + 1; skin->light && *o && *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
  if (skin->light && !strcmp(o, "The moon")) o[4] = 'M';
  pt(&F_b24, 54, o, K_SUB);
}
static void pan_big(int y, const char *big, const char *unit, const uint8_t *c) {
  face_t *f = text_w(&F_b76, big) + (*unit ? text_w(&F_r24, unit) + 12 : 0) <= PAN_TW ? &F_b76 : &F_b40;
  pt(f, y, big, c);
  if (*unit) sp_text(&F_r24, px(1292) + text_w(f, big) + 12, y - SPY, unit, K_SUB);
}
static void pan_days(double d, char *b, size_t n, const char **unit) {
  int k = (int)(d / 86400 + 0.5);
  snprintf(b, n, "%d", k), *unit = k == 1 ? "day" : "days";
}
static const char *const QUARTER[4] = {"New Moon", "First quarter", "Full Moon", "Last quarter"};
static void pan_disc(int cx, int y, int r, double ang) {  // a little Moon, lit as at that angle from the Sun
  static const rgb_t blue = {44, 60, 92}, white = {236, 238, 244};
  const uint8_t *dark = skin->tube ? ACCDIM : blue, *lite = skin->tube ? ACC : white;
  double k = cos(ang * M_PI / 180), side = ang < 180 ? 1 : -1;
  for (int j = -r - 1; j <= r + 1; j++)
    for (int i = -r - 1; i <= r + 1; i++) {
      double a = clampd(r + 0.5 - hypot(i, j), 0, 1), w = sqrt(clampd(r * r - j * j, 0, 1e9)), l = clampd(side * i - k * w + 0.5, 0, 1);
      int px0 = px(cx) + i, py0 = y - SPY + j;
      if (a <= 0 || px0 < 0 || px0 >= PAN_W || py0 < 0 || py0 >= SP_H) continue;
      uint32_t *p = &sk.pan[py0 * PAN_W + px0];
      *p = sp_over(sp_over(*p, dark, (int)(a * 255)), lite, (int)(a * l * 255));
    }
}
static void sky_when(double t, double utc, int tz, char *o, size_t n) {  // "Tonight, 7:28 PM"
  struct tm m, d;
  char c[16];
  sky_local(t, tz, &m), sky_local(utc, tz, &d), sky_clock(&m, c, sizeof c);
  if (m.tm_yday == d.tm_yday && fabs(t - utc) < 2 * 86400) snprintf(o, n, "%s, %s", m.tm_hour >= 17 ? "Tonight" : "Today", c);
  else if (sky_local(utc + 86400, tz, &d), m.tm_yday == d.tm_yday && fabs(t - utc) < 3 * 86400) snprintf(o, n, "Tomorrow, %s", c);
  else snprintf(o, n, "%s %d, %s", MON3[m.tm_mon], m.tm_mday, c);
}
static const char *moon_name(double ang) {
  int q = (int)floor(ang / 90 + 0.5) & 3;
  if (fabs(remainder(ang - q * 90, 360)) < 6.1) return QUARTER[q];  // within half a day
  return ang < 90 ? "Waxing crescent" : ang < 180 ? "Waxing gibbous" : ang < 270 ? "Waning gibbous" : "Waning crescent";
}
static const char *moon_full_name(const struct tm *m) {  // the harvest Moon is the one nearest the equinox
  static const char *const N[12] = {"Wolf", "Snow", "Worm", "Pink", "Flower", "Strawberry", "Buck", "Sturgeon", "Corn", "Hunter's", "Beaver", "Cold"};
  if ((m->tm_mon == 8 && m->tm_mday >= 8) || (m->tm_mon == 9 && m->tm_mday <= 7)) return "Harvest";
  return N[m->tm_mon];
}
static void pan_rows(int v, double utc, int tz) {
  int n = sky_count(v);
  if (n > pan_max(v)) n = pan_max(v);
  int l1 = all_caps ? 20 : 21, l2 = all_caps ? 43 : 42;  // capitals need more room between the lines
  for (int i = 0; i < n; i++) {
    int y = pan_top(v) + i * PAN_ROWH, on = sk.pick[v] == i;
    char a[80], b[80], o[80];
    if (v == V_MOON) {
      moon_t m;
      if (on) pan_card(y, PAN_ROWH - 2, ACCDIM, K_ACC);
      if (i) snprintf(a, sizeof a, "%s", QUARTER[sk.phq[i - 1]]), sky_when(sk.ph[i - 1], utc, tz, b, sizeof b);
      else moon_at(utc, &m), snprintf(a, sizeof a, "Now"), snprintf(b, sizeof b, "%s", moon_name(m.angle));
      pan_disc(1310, y + 24, 15, i ? sk.phq[i - 1] * 90 : m.angle);
      sp_text(&F_r20, px(1340), y + l1 - SPY, a, on ? P_ACC : K_INK), sp_text(&F_r20, px(1340), y + l2 - SPY, b, on ? P_SUB : K_FAINT);
      continue;
    }
    if (v == V_LAUNCH) snprintf(a, sizeof a, "%s", sk.k.l[i].rocket), snprintf(b, sizeof b, "%s", sk.k.l[i].when);
    else if (v == V_METEOR) snprintf(a, sizeof a, "%s", sk.k.s[i].name), snprintf(b, sizeof b, "%s, %d an hour", sk.k.s[i].when, sk.k.s[i].zhr);
    else snprintf(a, sizeof a, "%s", sk.k.e[i].name), snprintf(b, sizeof b, "%s%s", sk.k.e[i].day, sk.k.e[i].seen ? ", visible here" : "");
    if (on) pan_card(y, PAN_ROWH - 2, ACCDIM, K_ACC);
    fit_to(&F_r20, a, PAN_TW + 8, o, sizeof o), pt(&F_r20, y + l1, o, on ? P_ACC : K_INK);
    fit_to(&F_r20, b, PAN_TW + 8, o, sizeof o), pt(&F_r20, y + l2, o, v == V_ECLIPSE && sk.k.e[i].seen ? on ? P_OK : K_OK : on ? P_SUB : K_FAINT);
  }
}
static void pan_moon(double utc, int tz) {
  char b[96], c[32];
  pan_title("THE MOON");
  if (!utc) return (void)pt(&F_r20, 88, "Loading", K_FAINT);
  moon_list(utc);
  int p = sk.pick[V_MOON];
  double t = moon_goal(utc);
  moon_t m;
  moon_at(t, &m);
  if (p) sky_when(t, utc, tz, b, sizeof b);
  pt(&F_r20, 88, p ? b : "Right now", K_FAINT);
  pt(&F_b30, 124, moon_name(m.angle), K_INK);
  snprintf(b, sizeof b, "%d%%", (int)(m.lit * 100 + 0.5)), pan_big(198, b, "lit", K_INK);
  if (sk.k.has_home) {
    if (sk.upick != p || fabs(t - sk.up_at) > 86400 || t > sk.up_end || t < sk.up_at) {
      sk.isup = moon_up(t, sk.k.lat, sk.k.lon, &sk.rise, &sk.set), sk.upick = p, sk.up_at = t;
      sk.up_end = sk.isup ? sk.set : sk.rise ? sk.rise : t + 3600;
    }
    struct tm q;
    int now = !p && sk.isup;
    sky_local(sk.rise, tz, &q), sky_clock(&q, c, sizeof c), snprintf(b, sizeof b, sk.rise ? "Rises at %s" : "Doesn't rise", c);
    pt(&F_r20, 236, now ? "Up now" : b, now ? K_OK : K_SUB);
    sky_local(sk.set, tz, &q), sky_clock(&q, c, sizeof c), snprintf(b, sizeof b, "Sets at %s", c);
    if (sk.set) pt(&F_r20, 262, b, K_SUB);
  }
  int mi = (int)(m.km * 0.621371 / 100 + 0.5) * 100;
  snprintf(b, sizeof b, "%d,%03d miles away", mi / 1000, mi % 1000), pt(&F_r20, 296, b, K_FAINT);
}
static void pan_iss(double utc, int tz) {
  char b[96], c[32];
  pan_title("SPACE STATION");
  if (!sk.k.has_orb || !utc) return (void)pt(&F_r20, 88, sk.have ? "No orbit data right now" : "Loading", K_FAINT);
  pt(&F_r20, 88, "Right now over", K_FAINT);
  pt_wrap(&F_b30, 124, 36, 2, sky_place(sk.lat, sk.lon), K_INK);
  pt(&F_r20, 214, "Height", K_FAINT), snprintf(b, sizeof b, "%.0f miles", sk.alt * 0.621371), pt(&F_b24, 242, b, K_INK);
  int v = (int)(sk.speed * 0.621371 * 3600 / 10 + 0.5) * 10;  // over the ground
  pt(&F_r20, 280, "Speed", K_FAINT), snprintf(b, sizeof b, "%d,%03d mph", v / 1000, v % 1000), pt(&F_b24, 308, b, K_INK);
  pt(&F_r20, 362, "See it from here", K_FAINT);
  const pass_t *p = &sk.k.pass;
  if (!sk.k.pass_ok || p->end < utc) {
    pt_wrap(&F_b24, 394, 30, 2, sk.k.pass_ok ? "Working it out" : "Not in the next 10 days", K_INK);
    return;
  }
  struct tm m, n;
  sky_local(p->start + 30, tz, &m), sky_local(utc, tz, &n), sky_clock(&m, c, sizeof c);
  double d = p->start - utc;
  int today = m.tm_yday == n.tm_yday, tom = !today && d < 2 * 86400 && (m.tm_wday + 6) % 7 == n.tm_wday;
  if (d <= 0) snprintf(b, sizeof b, "Look up now!");
  else if (today || tom) snprintf(b, sizeof b, "%s %s", today ? "Today" : "Tomorrow", c);
  else snprintf(b, sizeof b, "%s %d, %s", MON3[m.tm_mon], m.tm_mday, c);
  pt(&F_b24, 394, b, d <= 0 || today ? K_OK : K_INK);
  if (d > 0 && !today && !tom) snprintf(c, sizeof c, "%s, ", DAY3[m.tm_wday]); else *c = 0;
  int mins = (int)((p->end - p->start) / 60 + 0.5);
  snprintf(b, sizeof b, "%sfor %d minute%s", c, mins, mins == 1 ? "" : "s"), pt(&F_r20, 424, b, K_SUB);
  snprintf(b, sizeof b, "Starts in the %s", compass(p->az0)), pt(&F_r20, 450, b, K_SUB);
  snprintf(b, sizeof b, "%s", p->el >= 70 ? "Passes almost overhead" : p->el >= 45 ? "Passes high in the" : "Passes low in the");
  if (p->el < 70) strcat(b, " "), strcat(b, compass(p->az));
  pt_wrap(&F_r20, 476, 26, 2, b, K_SUB);
  pt_wrap(&F_r20, 540, 26, 2, "It looks like a bright star that doesn't blink", K_FAINT);
}
static void pan_launch(double utc) {
  char b[96];
  const char *u = "";
  const sky_launch_t *l = &sk.k.l[sk.pick[V_LAUNCH]];
  pan_title(sk.pick[V_LAUNCH] ? "LAUNCH" : "NEXT LAUNCH");
  if (!sk.k.nl) return (void)pt(&F_r20, 88, sk.k.known ? "None announced" : sk.have ? "No launch data right now" : "Loading", K_FAINT);
  double d = l->t - utc;
  int live = l->phase == 1, over = l->phase == 2, now = !live && !over && l->exact && d <= 0;
  if (live) pan_big(150, "LIVE", "", K_BAD);
  else if (over) pan_big(150, l->state, "", l->state[0] == 'L' ? K_OK : K_BAD);
  else if (now) pan_big(150, "Any minute", "", K_WARN);
  else if (!l->exact || !utc) pt_wrap(&F_b30, 124, 36, 2, l->when, K_INK);
  else if (d > 2 * 86400) pan_days(d, b, sizeof b, &u), pan_big(150, b, u, K_INK);
  else {
    int s = (int)d;
    s >= 3600 ? snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    pan_big(150, b, "", d < 3600 ? K_WARN : K_INK);
  }
  const uint8_t *c = !strcmp(l->state, "Go") ? K_OK : l->state[0] == 'O' || !strcmp(l->state, "Failed") ? K_BAD : K_WARN;
  int y = pt_wrap(&F_b24, 196, 30, 1, l->rocket, K_INK);
  y = pt_wrap(&F_r20, y - 2, 25, 2, l->mission, K_SUB);
  y = pt_wrap(&F_r20, y + 5, 25, 1, l->site, K_SUB);
  if (l->exact || over) y = pt_wrap(&F_r20, y + 5, 25, 1, l->when, K_SUB);
  if (!over) pt_wrap(&F_r20, y + 5, 25, 1, !strcmp(l->state, "Go") ? "Go for launch" : l->state, l->state[0] == 'L' || live ? K_BAD : c);
}
static void pan_meteor(double utc) {
  char b[96];
  pan_title("METEOR SHOWER");
  if (!sk.k.ns) return (void)pt(&F_r20, 88, sk.have ? "No data right now" : "Loading", K_FAINT);
  const sky_shower_t *m = &sk.k.s[sk.pick[V_METEOR]];
  double d = m->t - utc;
  int soon = utc && d < 20 * 3600 && d > -20 * 3600;
  pt(&F_r20, 88, m->on ? "Falling now" : "Coming up", m->on ? K_OK : K_FAINT);
  fit_to(&F_b30, m->name, PAN_TW, b, sizeof b), pt(&F_b30, 128, b, K_INK);
  snprintf(b, sizeof b, "%d", m->zhr), pan_big(212, b, "an hour", K_INK);
  if (soon) snprintf(b, sizeof b, d < 0 ? "Still good tonight" : "Best tonight");
  else if (d < 0) snprintf(b, sizeof b, "Past its best");
  else if (!strcmp(m->when, "Tomorrow")) snprintf(b, sizeof b, "Best tomorrow night");
  else snprintf(b, sizeof b, "Best the night of %s", m->when);
  int y = pt_wrap(&F_r20, 252, 25, 2, b, soon ? K_OK : K_SUB);
  snprintf(b, sizeof b, m->moon >= 60 ? "Bright Moon (%d%%): only the brightest will show" : m->moon >= 25 ? "Some moonlight (%d%%)" : "Dark sky, Moon only %d%% lit", m->moon);
  pt_wrap(&F_r20, y + 7, 25, 2, b, m->moon >= 60 ? K_WARN : K_SUB);
}
static void pan_eclipse(double utc) {
  char b[96];
  const char *u;
  pan_title(sk.pick[V_ECLIPSE] ? "ECLIPSE" : "NEXT ECLIPSE");
  if (!sk.k.ne) return (void)pt(&F_r20, 88, sk.have ? "No data right now" : "Loading", K_FAINT);
  const sky_ecl_t *q = &sk.k.e[sk.pick[V_ECLIPSE]];
  double d = q->e.t - utc;
  if (!utc) pan_big(150, "--", "days", K_FAINT);
  else if (fabs(d) < 3 * 3600) pan_big(150, "Now", "", K_OK);
  else if (d < 2 * 86400) snprintf(b, sizeof b, "%d", (int)(d / 3600)), pan_big(150, b, "hours", K_WARN);
  else pan_days(d, b, sizeof b, &u), pan_big(150, b, u, K_INK);
  pt(&F_b24, 196, q->name, K_INK);
  int tot = !strcmp(q->kind, "total");
  int y = pt_wrap(&F_r20, 226, 25, 1, q->day, K_SUB);
  y = pt_wrap(&F_r20, y + 4, 25, 2, q->e.sun ? tot ? "The Moon covers the whole Sun" : !strcmp(q->kind, "annular") ? "The Sun is left as a ring around the Moon" : "The Moon covers part of the Sun"
              : tot ? "The Moon turns copper red" : !strcmp(q->kind, "partial") ? "Part of the Moon goes dark" : "The Moon dims a little", K_SUB);
  pt_wrap(&F_r20, y + 4, 25, 3, q->see, q->seen ? K_OK : K_FAINT);
}
static int sky_panel(int v, double utc) {  // redraws it once a second; 1 = it changed
  if (v < V_OWN || (utc && floor(utc) == sk.pan_at)) return 0;
  if (!sk.pan && !(sk.pan = malloc((size_t)PAN_W * SP_H * 4))) return 0;
  sk.pan_at = floor(utc);
  for (int y = 0; y < SP_H; y++)
    for (int x = 0; x < PAN_W; x++) sk.pan[y * PAN_W + x] = sk.bg[SPY + y];
  pthread_mutex_lock(&mu);
  int tz = clk_tz == CLK_NO_TZ ? 0 : clk_tz;
  pthread_mutex_unlock(&mu);
  tx_to(sk.pan, PAN_W, SP_H);
  if (v == V_MOON) pan_moon(utc, tz);
  else if (v == V_ISS) pan_iss(utc, tz);
  else if (v == V_LAUNCH) pan_launch(utc);
  else if (v == V_METEOR) pan_meteor(utc);
  else pan_eclipse(utc);
  if (v != V_ISS && (v != V_MOON || utc)) pan_rows(v, utc, tz);
  tx_to(sc.buf, SP_W, SP_H);
  return 1;
}
static int sky_row(int v, int x, int y) {  // the list row there, screen pixels; -1 = none
  int i = (y - pan_top(v)) / PAN_ROWH, n = sky_count(v);
  return v >= V_OWN && v != V_ISS && x >= PAN_X && y >= pan_top(v) && i < n && i < pan_max(v) ? i : -1;
}
static void sky_caption(int v, double utc, char *s, size_t n) {  // the line in the scene's top left corner
  if (v == V_MOON && sk.s.luna) {
    struct tm m;
    char c[16];
    pthread_mutex_lock(&mu);
    int tz = clk_tz == CLK_NO_TZ ? 0 : clk_tz;
    pthread_mutex_unlock(&mu);
    sky_local(sk.mt, tz, &m), sky_clock(&m, c, sizeof c);
    if (sk.moving) snprintf(s, n, "%s %d, %s", MON3[m.tm_mon], m.tm_mday, c);
    else if (fabs(sk.mang - 180) < 6.1) snprintf(s, n, "The %s Moon%s", moon_full_name(&m), sk.mkm < 360000 ? ", and a supermoon" : "");
    else if (!sk.pick[v]) snprintf(s, n, "How it looks right now");
  } else if (v == V_ISS && sk.s.norbit) snprintf(s, n, sk.s.lit ? "Now in sunlight" : "Now in the Earth's shadow");
  else if (v == V_METEOR && sk.k.ns) snprintf(s, n, "They seem to come from %s", sk.k.s[sk.pick[v]].sky);
  else if (v == V_ECLIPSE && sk.s.ecl) {
    const sky_ecl_t *q = &sk.k.e[sk.pick[v]];
    struct tm m;
    char c[16];
    sky_fixed(q->e.t + sk.s.ecl_h * 3600, q->tz, &m), sky_clock(&m, c, sizeof c);
    snprintf(s, n, "%s %d, %s here", MON3[m.tm_mon], m.tm_mday, c);
  }
}
static void moon_labels(void) {  // names stay put at the sides; their lines follow the places
  static const struct { const char *name; float lat, lon; int left, y; } P[6] = {
    {"Sea of Showers", 33, -16, 1, 140}, {"Ocean of Storms", 18, -57, 1, 262}, {"Tycho", -43.3, -11.4, 1, 400},
    {"Sea of Serenity", 28, 18, 0, 140}, {"Sea of Tranquility", 8.5, 31, 0, 262}, {"Apollo 11 landing", 0.7, 23.5, 0, 384}};
  for (int i = 0; i < 6 && !sk.moving; i++) {
    float x, y, lit;
    if (!sp_moon_spot(&sk.luna, P[i].lat, P[i].lon, &x, &y, &lit)) continue;
    int w = text_w(&F_r20, P[i].name), tx = P[i].left ? 238 - w : 806, on = lit > 0.02f;
    sp_leader(P[i].left ? 248 : 796, P[i].y - 7, x, y, on ? 0xa9d4ff : 0x5d7396);
    sp_text(&F_r20, tx, P[i].y, P[i].name, on ? S_INK : S_FAINT);
  }
}
static void sky_labels(int v) {  // names beside things in the scene
  float x, y, w[3];
  if (sk.s.luna) return moon_labels();
  if (sk.s.has_home) {
    sp_e2w(sk.s.home, w);
    if (sp_project(w[0] * 1.003f, w[1] * 1.003f, w[2] * 1.003f, &x, &y) && x > 10 && x < SP_W - 90 && y > 60 && y < SP_H - 90) sp_text(&F_r20, (int)x + 16, (int)y + 7, sk.k.place, S_INK);
  }
  int low = v == V_ECLIPSE && sk.s.ecl && sk.s.ecl->y[0] > 0;  // the label stays clear of the Moon
  if (v == V_ECLIPSE && sk.s.ecl && !sk.s.ecl->sun && sp_project(SP_LUNAR_X, 0, low ? -sk.s.ecl->umb : sk.s.ecl->umb, &x, &y)) {
    const char *t = "The Earth's shadow";
    sp_text(&F_r20, (int)x - text_w(&F_r20, t) / 2, (int)clampd(low ? y - 20 : y + 34, 100, SP_H - 100), t, S_BAD);
  }
  if (v == V_LAUNCH && sk.s.npad) {
    const sky_launch_t *l = &sk.k.l[sk.s.pad];
    sp_e2w(sk.s.pads[sk.s.pad], w);
    if (sp_project(w[0] * 1.003f, w[1] * 1.003f, w[2] * 1.003f, &x, &y)) sp_caption((int)clampd(x - text_w(&F_r20, l->site) / 2, 20, SP_W - 20 - text_w(&F_r20, l->site)), (int)clampd(y + 62, 60, SP_H - 90), l->site, S_INK);
  }
}
