// Where the Moon is, which way it faces, its phases, and when it is up. No dependencies.
#pragma once
typedef struct {
  double dir[3], axis[3][3], sun[3];  // Earth-fixed: to the Moon; its own axes (x: the side facing us, z: its north); from it to the Sun
  double km, angle, lit;              // distance; 0 new, 90 first quarter, 180 full, 270 last; the lit part of what we see, 0..1
} moon_t;
void moon_at(double unix_time, moon_t *m);
double moon_phase(double unix_time, int *quarter);  // the next quarter's time (0 new, 1 first quarter, 2 full, 3 last quarter)
int moon_up(double unix_time, double lat, double lon, double *rise, double *set);  // 1: up now, with that rise and set; 0: the next ones. Unix times, 0 = none in 2 days
