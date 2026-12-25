// The Moon after Meeus, "Astronomical Algorithms", 2nd ed.: position from chapter 47 (the ELP-2000/82
// terms, about 10 arcseconds), the Sun from chapter 25, which way the Moon faces from chapter 53.
#include "moon.h"
#include "orbit.h"
#include <math.h>
#define RAD (M_PI / 180)
#define AU 149597870.7

// D, M, M', F; then the sine terms of the longitude (1e-6 degree) and the cosine terms of the distance (m)
static const struct { signed char d, m, n, f; int l, r; } LR[60] = {
  {0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968}, {0, 0, 2, 0, 213618, -569925}, {0, 1, 0, 0, -185116, 48888},
  {0, 0, 0, 2, -114332, -3149}, {2, 0, -2, 0, 58793, 246158}, {2, -1, -1, 0, 57066, -152138}, {2, 0, 1, 0, 53322, -170733}, {2, -1, 0, 0, 45758, -204586},
  {0, 1, -1, 0, -40923, -129620}, {1, 0, 0, 0, -34720, 108743}, {0, 1, 1, 0, -30383, 104755}, {2, 0, 0, -2, 15327, 10321}, {0, 0, 1, 2, -12528, 0},
  {0, 0, 1, -2, 10980, 79661}, {4, 0, -1, 0, 10675, -34782}, {0, 0, 3, 0, 10034, -23210}, {4, 0, -2, 0, 8548, -21636}, {2, 1, -1, 0, -7888, 24208},
  {2, 1, 0, 0, -6766, 30824}, {1, 0, -1, 0, -5163, -8379}, {1, 1, 0, 0, 4987, -16675}, {2, -1, 1, 0, 4036, -12831}, {2, 0, 2, 0, 3994, -10445},
  {4, 0, 0, 0, 3861, -11650}, {2, 0, -3, 0, 3665, 14403}, {0, 1, -2, 0, -2689, -7003}, {2, 0, -1, 2, -2602, 0}, {2, -1, -2, 0, 2390, 10056},
  {1, 0, 1, 0, -2348, 6322}, {2, -2, 0, 0, 2236, -9884}, {0, 1, 2, 0, -2120, 5751}, {0, 2, 0, 0, -2069, 0}, {2, -2, -1, 0, 2048, -4950},
  {2, 0, 1, -2, -1773, 4130}, {2, 0, 0, 2, -1595, 0}, {4, -1, -1, 0, 1215, -3958}, {0, 0, 2, 2, -1110, 0}, {3, 0, -1, 0, -892, 3258},
  {2, 1, 1, 0, -810, 2616}, {4, -1, -2, 0, 759, -1897}, {0, 2, -1, 0, -713, -2117}, {2, 2, -1, 0, -700, 2354}, {2, 1, -2, 0, 691, 0},
  {2, -1, 0, -2, 596, 0}, {4, 0, 1, 0, 549, -1423}, {0, 0, 4, 0, 537, -1117}, {4, -1, 0, 0, 520, -1571}, {1, 0, -2, 0, -487, -1739},
  {2, 1, 0, -2, -399, 0}, {0, 0, 2, -2, -381, -4421}, {1, 1, 1, 0, 351, 0}, {3, 0, -2, 0, -340, 0}, {4, 0, -3, 0, 330, 0},
  {2, -1, 2, 0, 327, 0}, {0, 2, 1, 0, -323, 1165}, {1, 1, -1, 0, 299, 0}, {2, 0, 3, 0, 294, 0}, {2, 0, -1, -2, 0, 8752}};
static const struct { signed char d, m, n, f; int b; } LB[60] = {  // the sine terms of the latitude
  {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602}, {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237}, {2, 0, -1, 1, 55413}, {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573}, {0, 0, 2, 1, 17198},
  {2, 0, 1, -1, 9266}, {0, 0, 2, -1, 8822}, {2, -1, 0, -1, 8216}, {2, 0, -2, -1, 4324}, {2, 0, 1, 1, 4200}, {2, 1, 0, -1, -3359}, {2, -1, -1, 1, 2463}, {2, -1, 0, 1, 2211},
  {2, -1, -1, -1, 2065}, {0, 1, -1, -1, -1870}, {4, 0, -1, -1, 1828}, {0, 1, 0, 1, -1794}, {0, 0, 0, 3, -1749}, {0, 1, -1, 1, -1565}, {1, 0, 0, 1, -1491}, {0, 1, 1, 1, -1475},
  {0, 1, 1, -1, -1410}, {0, 1, 0, -1, -1344}, {1, 0, 0, -1, -1335}, {0, 0, 3, 1, 1107}, {4, 0, 0, -1, 1021}, {4, 0, -1, 1, 833}, {0, 0, 1, -3, 777}, {4, 0, -2, 1, 671},
  {2, 0, 0, -3, 607}, {2, 0, 2, -1, 596}, {2, -1, 1, -1, 491}, {2, 0, -2, 1, -451}, {0, 0, 3, -1, 439}, {2, 0, 2, 1, 422}, {2, 0, -3, -1, 421}, {2, 1, -1, 1, -366},
  {2, 1, 0, 1, -351}, {4, 0, 0, 1, 331}, {2, -1, 1, 1, 315}, {2, -2, 0, -1, 302}, {0, 0, 1, 3, -283}, {2, 1, 1, -1, -229}, {1, 1, 0, -1, 223}, {1, 1, 0, 1, 223},
  {0, 1, -2, -1, -220}, {2, 1, -1, -1, -220}, {1, 0, 1, 1, -185}, {2, -1, -2, -1, 181}, {0, 1, 2, 1, -177}, {4, 0, -2, -1, 176}, {4, -1, -1, -1, 166}, {1, 0, 1, -1, -164},
  {4, 0, 1, -1, 132}, {1, 0, -1, -1, -119}, {4, -1, 0, -1, 115}, {2, -2, 0, 1, 107}};

typedef struct { double lon, lat, km, F, node, sun, au, ob; } ecl_t;  // degrees, of date
static void ecliptic(double ut, ecl_t *e) {
  double T = (ut + 69.2) / 86400 / 36525 + (2440587.5 - 2451545.0) / 36525, T2 = T * T;  // + 69.2 s: to dynamical time, these years
  double L = 218.3164477 + 481267.88123421 * T - 0.0015786 * T2, D = 297.8501921 + 445267.1114034 * T - 0.0018819 * T2, M = 357.5291092 + 35999.0502909 * T - 0.0001536 * T2;
  double N = 134.9633964 + 477198.8675055 * T + 0.0087414 * T2, F = 93.2720950 + 483202.0175233 * T - 0.0036539 * T2, E = 1 - 0.002516 * T;
  double A1 = (119.75 + 131.849 * T) * RAD, A2 = (53.09 + 479264.290 * T) * RAD, A3 = (313.45 + 481266.484 * T) * RAD, l = 0, b = 0, r = 0;
  for (int i = 0; i < 60; i++) {
    double a = (LR[i].d * D + LR[i].m * M + LR[i].n * N + LR[i].f * F) * RAD, k = LR[i].m ? LR[i].m % 2 ? E : E * E : 1;
    l += LR[i].l * k * sin(a), r += LR[i].r * k * cos(a);
    a = (LB[i].d * D + LB[i].m * M + LB[i].n * N + LB[i].f * F) * RAD, k = LB[i].m ? LB[i].m % 2 ? E : E * E : 1;
    b += LB[i].b * k * sin(a);
  }
  l += 3958 * sin(A1) + 1962 * sin((L - F) * RAD) + 318 * sin(A2);
  b += -2235 * sin(L * RAD) + 382 * sin(A3) + 175 * sin(A1 - F * RAD) + 175 * sin(A1 + F * RAD) + 127 * sin((L - N) * RAD) - 115 * sin((L + N) * RAD);
  e->node = 125.0445479 - 1934.1362891 * T + 0.0020754 * T2, e->F = F;
  double nut = (-17.20 * sin(e->node * RAD) - 1.32 * sin(2 * (280.4665 + 36000.7698 * T) * RAD)) / 3600;
  e->lon = L + l * 1e-6 + nut, e->lat = b * 1e-6, e->km = 385000.56 + r * 1e-3;
  double C = (1.914602 - 0.004817 * T) * sin(M * RAD) + (0.019993 - 0.000101 * T) * sin(2 * M * RAD) + 0.000289 * sin(3 * M * RAD), ec = 0.016708634 - 0.000042037 * T;
  // the planets' and the Moon's pull on the Earth: the largest terms, about 0.002 degrees each
  C += 0.00134 * cos((153.23 + 22518.7541 * (T + 1)) * RAD) + 0.00154 * cos((216.57 + 45037.5082 * (T + 1)) * RAD) + 0.00200 * cos((312.69 + 32964.3577 * (T + 1)) * RAD) + 0.00179 * sin(D * RAD);
  e->au = 1.000001018 * (1 - ec * ec) / (1 + ec * cos((M + C) * RAD));
  e->sun = 280.46646 + 36000.76983 * T + 0.0003032 * T2 + C - 0.00569 / e->au + nut;
  e->ob = 23.4392911 - 0.0130042 * T + 9.20 / 3600 * cos(e->node * RAD);
}
static void fixed(const double v[3], double ob, double g, double o[3]) {  // ecliptic -> equator -> turning with the Earth
  double c = cos(ob * RAD), s = sin(ob * RAD), q[3] = {v[0], c * v[1] - s * v[2], s * v[1] + c * v[2]};
  orbit_earth(q, g, o);
}
static void polar(double lon, double lat, double v[3]) { v[0] = cos(lat * RAD) * cos(lon * RAD), v[1] = cos(lat * RAD) * sin(lon * RAD), v[2] = sin(lat * RAD); }
void moon_at(double ut, moon_t *m) {
  ecl_t e;
  ecliptic(ut, &e);
  double g = orbit_gmst(ut), v[3], s[3], q[3], n = 0, d = 0;
  polar(e.lon, e.lat, v), fixed(v, e.ob, g, m->dir), polar(e.sun, 0, s);
  for (int i = 0; i < 3; i++) q[i] = s[i] * e.au * AU - v[i] * e.km, n += q[i] * q[i];
  for (int i = 0; i < 3; i++) q[i] /= sqrt(n), d -= q[i] * v[i];
  fixed(q, e.ob, g, m->sun);
  m->km = e.km, m->lit = (1 + d) / 2, m->angle = fmod(fmod(e.lon - e.sun, 360) + 360, 360);
  // Its equator leans 1.54 degrees on the ecliptic, along the line of its orbit's nodes (Cassini).
  double I = 1.54242 * RAD, W = (e.F + 180) * RAD, O = e.node * RAD, cI = cos(I), sI = sin(I);
  for (int k = 0; k < 3; k++) {
    double a = k == 0 ? cos(W) : k == 1 ? -sin(W) : 0, b = k == 0 ? sin(W) : k == 1 ? cos(W) : 0, c = k == 2;  // undo the turn, then the lean, then the node
    double y = b * cI + c * sI, z = -b * sI + c * cI;
    double w[3] = {a * cos(O) - y * sin(O), a * sin(O) + y * cos(O), z};
    fixed(w, e.ob, g, m->axis[k]);
  }
}
static double elong(double ut) {
  ecl_t e;
  ecliptic(ut, &e);
  return fmod(fmod(e.lon - e.sun, 360) + 360, 360);
}
double moon_phase(double ut, int *quarter) {
  double a = elong(ut);
  int q = (int)(a / 90) + 1;
  double t = ut + (q * 90 - a) / 360 * 29.530589 * 86400;
  for (int i = 0; i < 8; i++) {
    double d = remainder(q * 90 - elong(t), 360) / 360 * 29.530589 * 86400;
    t += d;
    if (fabs(d) < 0.5) break;
  }
  *quarter = q & 3;
  return t;
}
static double height(double ut, double lat, double lon) {  // degrees over the point where its upper edge meets the horizon
  moon_t m;
  double u[3], s = 0;
  moon_at(ut, &m), polar(lon, lat, u);
  for (int i = 0; i < 3; i++) s += u[i] * m.dir[i];
  return asin(s) / RAD - (0.7275 * asin(6378.14 / m.km) / RAD - 0.5667);
}
static double cross0(double t, double dir, double lat, double lon, int up) {  // the first time after (dir 1) or before (-1) t it crosses the horizon, going up or down
  double h = height(t, lat, lon);
  for (double k = 600; k <= 2 * 86400; k += 600) {
    double u = t + dir * k, g = height(u, lat, lon), a = u - dir * 600, b = u, ga = h;
    h = g;
    if ((ga < 0) == (g < 0) || (dir > 0 ? g > ga : g < ga) != up) continue;
    for (int i = 0; i < 12; i++) {
      double c = (a + b) / 2, gc = height(c, lat, lon);
      if ((gc < 0) == (ga < 0)) a = c; else b = c;
    }
    return (a + b) / 2;
  }
  return 0;
}
int moon_up(double ut, double lat, double lon, double *rise, double *set) {
  int up = height(ut, lat, lon) >= 0;
  *rise = cross0(ut, up ? -1 : 1, lat, lon, 1), *set = cross0(up || !*rise ? ut : *rise + 60, 1, lat, lon, 0);
  return up;
}
