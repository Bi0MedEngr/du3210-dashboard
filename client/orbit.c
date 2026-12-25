// SGP4 for low orbits, after Vallado et al., "Revisiting Spacetrack Report #3" (2006), WGS-72.
// The deep-space half is left out: the space station never needs it.
#include "orbit.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define TWOPI 6.283185307179586
#define RAD (TWOPI / 360)
#define RE 6378.135
#define XKE 0.0743669161331734132
#define J2 1.082616e-3
#define J3OJ2 (-2.53881e-6 / J2)
#define J4 -1.65597e-6

static double field(const char *l, int a, int n) {
  char b[24];
  memcpy(b, l + a, n), b[n] = 0;
  return atof(b);
}
static double expo(const char *l, int a) {  // " 11819-3" = 0.11819e-3
  double m = field(l, a, 6) * 1e-5;
  return m * pow(10, field(l, a + 6, 2));
}
static int sum_ok(const char *l) {
  int s = 0;
  if (strlen(l) < 69) return 0;
  for (int k = 0; k < 68; k++) s += l[k] >= '0' && l[k] <= '9' ? l[k] - '0' : l[k] == '-';
  return s % 10 == l[68] - '0';
}
int orbit_init(orbit_t *o, const char *a, const char *b) {
  memset(o, 0, sizeof *o);
  if (!sum_ok(a) || !sum_ok(b) || a[0] != '1' || b[0] != '2') return 0;
  int yr = (int)field(a, 18, 2);
  yr += yr < 57 ? 2000 : 1900;
  long days = (yr - 1970) * 365L + (yr - 1969) / 4;  // good to 2099
  o->epoch = (days + field(a, 20, 12) - 1) * 86400;
  o->bstar = expo(a, 53);
  o->i = field(b, 8, 8) * RAD, o->node = field(b, 17, 8) * RAD, o->argp = field(b, 34, 8) * RAD, o->m = field(b, 43, 8) * RAD;
  char ec[16] = "0.";
  memcpy(ec + 2, b + 26, 7), ec[9] = 0;
  o->e = atof(ec);
  double n = field(b, 52, 11) * TWOPI / 1440, e = o->e;
  if (n < TWOPI / 225 || e > 0.5) return 0;
  double om = 1 - e * e, rt = sqrt(om), c = cos(o->i), s = sin(o->i), c2 = c * c, c4 = c2 * c2;
  double ak = pow(XKE / n, 2 / 3.0), d1 = 0.75 * J2 * (3 * c2 - 1) / (rt * om), del = d1 / (ak * ak);
  double ad = ak * (1 - del * del - del * (1 / 3.0 + 134 * del * del / 81));
  del = d1 / (ad * ad), n /= 1 + del;
  double ao = pow(XKE / n, 2 / 3.0), po = ao * om, con42 = 1 - 5 * c2, con41 = 3 * c2 - 1, rp = ao * (1 - e);
  double sf = 78 / RE + 1, qz = pow((120 - 78) / RE, 4), per = (rp - 1) * RE;
  if (per < 156) {
    double h = per < 98 ? 20 : per - 78;
    qz = pow((120 - h) / RE, 4), sf = h / RE + 1;
  }
  double pi2 = 1 / (po * po), tsi = 1 / (ao - sf), eta = ao * e * tsi, es = eta * eta, ee = e * eta, psi = fabs(1 - es), coef = qz * pow(tsi, 4), coef1 = coef / pow(psi, 3.5);
  double cc2 = coef1 * n * (ao * (1 + 1.5 * es + ee * (4 + es)) + 0.375 * J2 * tsi / psi * con41 * (8 + 3 * es * (8 + es)));
  double cc1 = o->bstar * cc2, cc3 = e > 1e-4 ? -2 * coef * tsi * J3OJ2 * n * s / e : 0, x1 = 1 - c2;
  o->cc4 = 2 * n * coef1 * ao * om * (eta * (2 + 0.5 * es) + e * (0.5 + 2 * es) - J2 * tsi / (ao * psi) * (-3 * con41 * (1 - 2 * ee + es * (1.5 - 0.5 * ee)) + 0.75 * x1 * (2 * es - ee * (1 + es)) * cos(2 * o->argp)));
  o->cc5 = 2 * coef1 * ao * om * (1 + 2.75 * (es + ee) + ee * es);
  double t1 = 1.5 * J2 * pi2 * n, t2 = 0.5 * t1 * J2 * pi2, t3 = -0.46875 * J4 * pi2 * pi2 * n;
  o->mdot = n + 0.5 * t1 * rt * con41 + 0.0625 * t2 * rt * (13 - 78 * c2 + 137 * c4);
  o->argpdot = -0.5 * t1 * con42 + 0.0625 * t2 * (7 - 114 * c2 + 395 * c4) + t3 * (3 - 36 * c2 + 49 * c4);
  double xh = -t1 * c;
  o->nodedot = xh + (0.5 * t2 * (4 - 19 * c2) + 2 * t3 * (3 - 7 * c2)) * c;
  o->omgcof = o->bstar * cc3 * cos(o->argp), o->xmcof = e > 1e-4 ? -2 / 3.0 * coef * o->bstar / ee : 0;
  o->nodecf = 3.5 * om * xh * cc1, o->t2cof = 1.5 * cc1;
  o->xlcof = -0.25 * J3OJ2 * s * (3 + 5 * c) / (1 + c), o->aycof = -0.5 * J3OJ2 * s;
  o->delmo = pow(1 + eta * cos(o->m), 3), o->sinm0 = sin(o->m);
  o->no = n, o->ao = ao, o->con41 = con41, o->x1mth2 = x1, o->x7thm1 = 7 * c2 - 1, o->cosi = c, o->sini = s, o->eta = eta, o->cc1 = cc1;
  o->simple = rp < 220 / RE + 1;
  if (!o->simple) {
    double q = cc1 * cc1, d2 = 4 * ao * tsi * q, t = d2 * tsi * cc1 / 3, d3 = (17 * ao + sf) * t, d4 = 0.5 * t * ao * tsi * (221 * ao + 31 * sf) * cc1;
    o->d2 = d2, o->d3 = d3, o->d4 = d4, o->t3cof = d2 + 2 * q, o->t4cof = 0.25 * (3 * d3 + cc1 * (12 * d2 + 10 * q));
    o->t5cof = 0.2 * (3 * d4 + 12 * cc1 * d3 + 6 * d2 * d2 + 15 * q * (2 * d2 + q));
  }
  return 1;
}
void orbit_at(const orbit_t *o, double ut, double r[3], double v[3]) {
  double t = (ut - o->epoch) / 60, t2 = t * t, mdf = o->m + o->mdot * t, argp = o->argp + o->argpdot * t, node = o->node + o->nodedot * t + o->nodecf * t2, mm = mdf;
  double ta = 1 - o->cc1 * t, te = o->bstar * o->cc4 * t, tl = o->t2cof * t2;
  if (!o->simple) {
    double k = 1 + o->eta * cos(mdf), d = o->omgcof * t + o->xmcof * (k * k * k - o->delmo);
    mm = mdf + d, argp -= d;
    ta -= t2 * (o->d2 + t * (o->d3 + t * o->d4)), te += o->bstar * o->cc5 * (sin(mm) - o->sinm0), tl += t2 * t * (o->t3cof + t * (o->t4cof + t * o->t5cof));
  }
  double am = o->ao * ta * ta, nm = XKE / pow(am, 1.5), em = o->e - te;
  if (em < 1e-6) em = 1e-6;
  mm += o->no * tl;
  double ax = em * cos(argp), k = 1 / (am * (1 - em * em)), ay = em * sin(argp) + k * o->aycof, u = fmod(mm + argp + k * o->xlcof * ax, TWOPI), E = u, se = 0, ce = 1;
  for (int n = 0; n < 10; n++) {  // Kepler's equation
    se = sin(E), ce = cos(E);
    double d = (u - ay * ce + ax * se - E) / (1 - ce * ax - se * ay);
    E += d > 0.95 ? 0.95 : d < -0.95 ? -0.95 : d;
    if (fabs(d) < 1e-12) break;
  }
  double ecose = ax * ce + ay * se, esine = ax * se - ay * ce, el2 = ax * ax + ay * ay, pl = am * (1 - el2), rl = am * (1 - ecose), be = sqrt(1 - el2), q = esine / (1 + be);
  double su = am / rl * (se - ay - ax * q), cu = am / rl * (ce - ax + ay * q), s2 = 2 * cu * su, c2 = 1 - 2 * su * su, a1 = 0.5 * J2 / pl, a2 = a1 / pl;
  double R = rl * (1 - 1.5 * a2 * be * o->con41) + 0.5 * a1 * o->x1mth2 * c2, w = atan2(su, cu) - 0.25 * a2 * o->x7thm1 * s2;
  double om = node + 1.5 * a2 * o->cosi * s2, in = o->i + 1.5 * a2 * o->cosi * o->sini * c2;
  double rd = sqrt(am) * esine / rl - nm * a1 * o->x1mth2 * s2 / XKE, rv = sqrt(pl) / rl + nm * a1 * (o->x1mth2 * c2 + 1.5 * o->con41) / XKE;
  double sw = sin(w), cw = cos(w), so = sin(om), co = cos(om), si = sin(in), ci = cos(in), mx = -so * ci, my = co * ci;
  double U[3] = {mx * sw + co * cw, my * sw + so * cw, si * sw}, V[3] = {mx * cw - co * sw, my * cw - so * sw, si * cw}, kms = RE * XKE / 60;
  for (int n = 0; n < 3; n++) r[n] = R * U[n] * RE, v[n] = (rd * U[n] + rv * V[n]) * kms;
}
double orbit_gmst(double ut) {
  double d = ut / 86400 + 2440587.5 - 2451545.0, T = d / 36525;
  return fmod((280.46061837 + 360.98564736629 * d + 0.000387933 * T * T) * RAD, TWOPI);
}
void orbit_earth(const double a[3], double g, double o[3]) {
  double c = cos(g), s = sin(g), x = a[0], y = a[1];
  o[0] = c * x + s * y, o[1] = -s * x + c * y, o[2] = a[2];
}
void orbit_geo(const double p[3], double *lat, double *lon, double *alt) {
  double a = 6378.137, e2 = 0.00669437999, w = hypot(p[0], p[1]), f = atan2(p[2], w), N = a;
  for (int k = 0; k < 6; k++) N = a / sqrt(1 - e2 * sin(f) * sin(f)), f = atan2(p[2] + N * e2 * sin(f), w);
  *lat = f / RAD, *lon = atan2(p[1], p[0]) / RAD;
  *alt = fabs(cos(f)) > 0.02 ? w / cos(f) - N : fabs(p[2]) / fabs(sin(f)) - N * (1 - e2);
}
void orbit_sun(double ut, double s[3]) {  // the Astronomical Almanac's low-precision Sun, ~0.01 deg
  double n = ut / 86400 + 2440587.5 - 2451545.0, L = 280.460 + 0.9856474 * n, g = (357.528 + 0.9856003 * n) * RAD;
  double l = (L + 1.915 * sin(g) + 0.020 * sin(2 * g)) * RAD, ob = (23.439 - 4e-7 * n) * RAD, q[3] = {cos(l), cos(ob) * sin(l), sin(ob) * sin(l)};
  orbit_earth(q, orbit_gmst(ut), s);
}
int orbit_lit(const double p[3], const double s[3]) {
  double d = p[0] * s[0] + p[1] * s[1] + p[2] * s[2], r2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
  return d > 0 || r2 - d * d > 6378.0 * 6378.0;
}
typedef struct { double o[3], n[3], e[3], u[3]; } site_t;
static double look(const orbit_t *o, const site_t *w, double t, double *az, int *seen) {  // elevation, degrees
  double r[3], v[3], p[3], d[3], s[3], k[3] = {0};
  orbit_at(o, t, r, v), orbit_earth(r, orbit_gmst(t), p);
  for (int i = 0; i < 3; i++) d[i] = p[i] - w->o[i];
  for (int i = 0; i < 3; i++) k[0] += d[i] * w->n[i], k[1] += d[i] * w->e[i], k[2] += d[i] * w->u[i];
  if (az) *az = fmod(atan2(k[1], k[0]) / RAD + 360, 360);
  double el = atan2(k[2], hypot(k[0], k[1])) / RAD;
  if (seen) *seen = 0;
  if (seen && el >= 10) {
    orbit_sun(t, s);
    double sa = asin(s[0] * w->u[0] + s[1] * w->u[1] + s[2] * w->u[2]) / RAD;
    *seen = sa < -6 && orbit_lit(p, s);
  }
  return el;
}
int orbit_pass(const orbit_t *o, double from, double days, double lat, double lon, double min_el, pass_t *p) {
  double f = lat * RAD, l = lon * RAD, e2 = 0.00669437999, N = 6378.137 / sqrt(1 - e2 * sin(f) * sin(f));
  site_t w = {{N * cos(f) * cos(l), N * cos(f) * sin(l), N * (1 - e2) * sin(f)}, {-sin(f) * cos(l), -sin(f) * sin(l), cos(f)}, {-sin(l), cos(l), 0}, {cos(f) * cos(l), cos(f) * sin(l), sin(f)}};
  for (double t = from, end = from + days * 86400; t < end; t += 120) {
    if (look(o, &w, t, NULL, NULL) < 0) continue;
    while (look(o, &w, t - 10, NULL, NULL) >= 0 && t - 10 >= from - 900) t -= 10;  // to where it rises
    *p = (pass_t){0};
    double az, el;
    int on;
    for (; (el = look(o, &w, t, &az, &on)) >= 0 || !p->start; t += 5) {
      if (el < 0 && t > from + 1200 + (end - from)) return 0;
      if (el < -1) break;
      if (!on) continue;
      if (!p->start) p->start = t, p->az0 = az;
      p->end = t, p->az1 = az;
      if (el > p->el) p->el = el, p->az = az, p->peak = t;
    }
    if (p->start && p->el >= min_el && p->end - p->start >= 60 && p->end > from) return 1;
  }
  return 0;
}
