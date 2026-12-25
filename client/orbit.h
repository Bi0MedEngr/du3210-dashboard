// The space station's position (SGP4) and when it can be seen from a place. No dependencies.
#pragma once
typedef struct {
  double epoch;  // Unix time
  double no, e, i, node, argp, m, bstar, ao, con41, x1mth2, x7thm1, cosi, sini, eta, cc1, cc4, cc5, d2, d3, d4, delmo, sinm0, mdot, argpdot, nodedot, omgcof, xmcof, nodecf,
      t2cof, t3cof, t4cof, t5cof, xlcof, aycof;
  int simple;
} orbit_t;
typedef struct { double start, end, peak; float el, az0, az, az1; } pass_t;  // Unix times; degrees, azimuth from north by east
int orbit_init(orbit_t *o, const char *line1, const char *line2);  // 0 = not a (low) orbit this can do, or a bad checksum
void orbit_at(const orbit_t *o, double unix_time, double r[3], double v[3]);  // km, km/s; inertial (TEME)
double orbit_gmst(double unix_time);  // radians
void orbit_earth(const double in[3], double gmst, double out[3]);  // inertial -> turning with the Earth
void orbit_geo(const double ef[3], double *lat, double *lon, double *alt_km);  // degrees, above the ellipsoid
void orbit_sun(double unix_time, double s[3]);  // unit vector to the Sun, Earth-fixed
int orbit_lit(const double ef[3], const double sun[3]);  // out of the Earth's shadow?
int orbit_pass(const orbit_t *o, double from, double days, double lat, double lon, double min_el, pass_t *p);  // the next one to be seen in a dark sky
