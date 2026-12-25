// The Space page's 3D scene (space3d.c): a small software renderer with no dependencies.
// World: the Earth at the origin with radius 1, +X to the Sun, +Z ecliptic north-ish.
#pragma once
#include <stdint.h>
#define SP_W 1044
#define SP_H 564
#define SP_OCT 1024     // Earth texture, see tools/space_earth.py
#define SP_SUN_OCT 512  // Sun texture, built from the SDO picture
#define SP_SUN_X 11.5f
#define SP_SUN_R 2.5f
#define SP_RE_MI 3959.0

typedef struct { float speed, density, bz, kp, xray; } sp_wx_t;  // km/s, /cm3, nT, 0-9, W/m2
typedef struct { float yaw, pitch, dist, tx, ty, tz, ux, uy, uz; } sp_cam_t;  // orbit around a target; radians; u: which way is up (0 = north)

uint32_t *sp_earth_tex(const uint8_t *day_rgb, const uint8_t *night_gray);  // SP_OCT squared; malloc'd: RGB + lights
typedef struct { uint32_t *oct, *img; int n; } sp_sun_t;                    // img: the picture itself (n x n), for the corona
int sp_sun_tex(const uint8_t *rgb, int n, sp_sun_t *out);
typedef struct { float x, y, z, a, h, ph; } sp_ray_t;                       // one auroral ray, Earth-fixed
sp_ray_t *sp_aurora_parse(const char *json, long len, int *count, int *peak);

// What else is in the scene, by view. Directions are Earth-fixed (x to lat 0 lon 0, z to the north
// pole); distances in Earth radii.
typedef struct { double t; float x[4], y[4], pen, umb; int sun; } sp_ecl_t;  // the shadow's track: polynomials in hours from t
typedef struct {
  float wx;                 // 0..1: the solar wind and the field lines, fading between views
  const sp_ecl_t *ecl;      // an eclipse, hours from its middle in ecl_h
  float ecl_h;
  const uint32_t *moon;     // sp_moon_tex()
  const struct sp_luna *luna;  // the Moon's own view: it, the stars, and the Earth behind it, nothing else
  float rad[3];             // meteors: where they come from, and how many there are (an hour)
  int zhr;
  int norbit, lit;          // the station: its orbit now (Earth-fixed points), itself, and which way it flies
  const float (*orbit)[3];
  float iss[3], fwd[3];
  int npad, pad;            // launch sites, and the one picked
  const float (*pads)[3];
  float up;                 // the rocket's height over its pad; 0 = standing there
  int has_home;
  float home[3];
} sp_scene_t;
#define SP_MOON 1024        // Moon textures, see tools/space_moon.py
#define SP_MOON_R 0.2725f   // to scale with the Earth
#define SP_MOON_D 7.0f      // how far away it hangs in its own view (squeezed)
typedef struct sp_luna { float pos[3], axis[3][3], sun[3], shine; int quick; } sp_luna_t;  // world; shine: the Earth's light on its dark side, 0..1; quick: half the work, for while it moves
uint32_t *sp_moon_tex(const uint8_t *rgb, const uint8_t *relief);  // malloc'd: SP_MOON squared, octahedral, and half that size behind it
int sp_moon_spot(const sp_luna_t *l, float lat, float lon, float *sx, float *sy, float *lit);  // a place on it, on screen; 0 = around the edge
#define SP_MOON_X 3.0f      // where a solar eclipse's Moon hangs (squeezed; the shadow is to scale)
#define SP_LUNAR_X -7.0f    // and a lunar one's
#define SP_ISS_R 1.066f
double sp_ecl_half(const sp_ecl_t *e);            // hours from the middle to the end, all of it
void sp_ecl_path(const sp_ecl_t *e);              // the dark spot's track over the ground, for sp_render
void sp_dir(float lat, float lon, float out[3]);  // degrees -> Earth-fixed
void sp_e2w(const float e[3], float out[3]);      // Earth-fixed -> world, after sp_world() or sp_attitude()
void sp_attitude(double unix_time);               // just the Earth's turn and tilt

void sp_subsolar(double unix_time, double *lat, double *lon);  // degrees
void sp_world(double unix_time, const sp_wx_t *wx);            // Earth's attitude, field lines, magnetopause
double sp_standoff(void);                                      // magnetopause nose, Earth radii
void sp_render(uint32_t *buf, const sp_cam_t *cam, double t, const uint32_t *earth, const sp_sun_t *sun, const sp_ray_t *rays, int nrays, const sp_scene_t *scene);
int sp_project(float x, float y, float z, float *sx, float *sy);  // with the last camera; 0 = behind it or behind the Earth
float sp_yaw_of(float lon_deg);                                    // the camera yaw over a longitude, after sp_world()
void sp_leader(float x0, float y0, float x1, float y1, uint32_t color);  // a thin line to a small ring, on the last picture
float sp_nose(void);                                              // magnetopause nose in world units
