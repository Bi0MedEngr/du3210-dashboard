// The Space page's calendar of eclipses and meteor showers: writes space_sky.mjs (the Worker only
// reads it; working this out there would eat its CPU limit).
//
//   npm i --prefix /tmp/ae astronomy-engine && NODE_PATH=... node tools/space_sky.mjs AE_DIR [YEARS]
//
// Eclipses carry their shadow's track as Besselian-style polynomials, in Earth radii against hours
// from the middle: x to the east, y to the north, on the plane through the Earth's center square to
// the shadow's axis. client/space3d.c has the same axes, so it needs no ephemeris.
// Meteor showers: the International Meteor Organization's calendar (imo.net, 2027 edition, table 5).
import { createRequire } from "node:module";
import { writeFileSync } from "node:fs";
import { DEFAULTS } from "../data.mjs";
const A = createRequire(`${process.argv[2]}/`)("astronomy-engine");
const YEARS = Number(process.argv[3]) || 8, FROM = new Date(Date.UTC(2026, 11, 1)), TO = new Date(Date.UTC(2026 + YEARS, 11, 31));
const RE = 6378.137 / 149597870.7, RS = 695700 / 6378.137, RM = 0.2725076;
const home = new A.Observer(DEFAULTS.lat, DEFAULTS.lon, 40);
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const mul = (a, k) => a.map((v) => v * k), sub = (a, b) => a.map((v, i) => v - b[i]), len = (a) => Math.sqrt(dot(a, a)), unit = (a) => mul(a, 1 / len(a));
const at = (ms) => A.MakeTime(new Date(ms));
function vec(body, ms) {  // Earth radii, equator of date
  const t = at(ms), v = A.RotateVector(A.Rotation_EQJ_EQD(t), A.GeoVector(body, t, true));
  return [v.x / RE, v.y / RE, v.z / RE];
}
const local = (ms, o) => new Intl.DateTimeFormat("en-US", { timeZone: DEFAULTS.tz, ...o }).format(new Date(ms));
const time = (ms) => local(ms, { hour: "numeric", minute: "2-digit" }).replace(/\u202f/g, " "), sec = (ms) => Math.round(ms / 1000);

function fit(f, h, n = 3) {  // least squares, f(hours) over [-h, h]
  const N = n + 1, m = Array.from({ length: N }, () => Array(N + 1).fill(0));
  for (let t = -h; t <= h + 1e-9; t += h / 24) for (let i = 0; i < N; i++) { for (let j = 0; j < N; j++) m[i][j] += t ** (i + j); m[i][N] += f(t) * t ** i; }
  for (let i = 0; i < N; i++) for (let k = 0; k < N; k++) if (k !== i) { const q = m[k][i] / m[i][i]; for (let j = i; j <= N; j++) m[k][j] -= q * m[i][j]; }
  return m.map((r, i) => Number((r[N] / r[i]).toFixed(6)));
}
function geometry(ms, solar) {
  const S = vec("Sun", ms), M = vec("Moon", ms), k = unit(solar ? sub(S, M) : S), i = unit([-k[1], k[0], 0]), j = cross(k, i);
  const d = len(sub(S, M)), z = dot(M, k), f = (s) => { const q = (RS + s * RM) / d, c = Math.sqrt(1 - q * q); return (z * q + s * RM) / c; };
  const D = len(S), dm = len(M);
  return { x: dot(M, i), y: dot(M, j), pen: solar ? f(1) : 1.01 * (1 + dm / D) + dm * RS / D - 0.005, umb: solar ? f(-1) : 1.01 * (1 + dm / D) - dm * RS / D };
}
function poly(ms, solar, h) {
  const g = (t) => geometry(ms + t * 36e5, solar), c = g(0);
  return { t: sec(ms), x: fit((t) => g(t).x, h), y: fit((t) => g(t).y, h), pen: Number(c.pen.toFixed(5)), umb: Number(c.umb.toFixed(5)) };
}

const NAME = (sun, k) => k === "annular" ? "Ring of fire eclipse" : `${{ total: "Total", partial: "Partial", penumbral: "Faint" }[k]} ${sun ? "solar" : "lunar"} eclipse`, out = [];
for (let e = A.SearchGlobalSolarEclipse(at(+FROM)); e.peak.date < TO; e = A.NextGlobalSolarEclipse(e.peak)) {
  const ms = +e.peak.date, p = poly(ms, true, 3.2), l = A.SearchLocalSolarEclipse(at(ms - 864e5), home);
  const here = Math.abs(l.peak.time.date - ms) < 6 * 36e5 && l.obscuration > 0.005 ? l : null;
  let see = "Not visible from here";
  if (here) {
    const up = [here.partial_begin, here.peak, here.partial_end].filter((x) => x.altitude > 0);
    if (up.length) see = here.peak.altitude > 0 ? `${Math.round(here.obscuration * 100)}% of the Sun covered here at ${time(+here.peak.time.date)}` : `Partly visible here near sun${here.partial_begin.altitude > 0 ? "set" : "rise"}`;
  }
  out.push({ sun: true, kind: e.kind, name: NAME(true, e.kind), ...p, lat: e.latitude === undefined ? null : Number(e.latitude.toFixed(2)), lon: e.longitude === undefined ? null : Number(e.longitude.toFixed(2)), see, seen: see[0] !== "N" });
}
for (let e = A.SearchLunarEclipse(at(+FROM)); e.peak.date < TO; e = A.NextLunarEclipse(e.peak)) {
  const ms = +e.peak.date, p = poly(ms, false, 3.2);
  if ((p.pen + RM - Math.hypot(p.x[0], p.y[0])) / (2 * RM) < 0.7) continue;  // nobody would notice it
  const alt = (m) => { const t = at(ms + m * 6e4), q = A.Equator("Moon", t, home, true, true); return A.Horizon(t, home, q.ra, q.dec, "normal").altitude; };
  const half = e.sd_partial || e.sd_penum, a = [-half, 0, half].map(alt), span = e.sd_partial ? "" : ", but hard to notice";
  const see = a[1] > 0 ? `Visible here, best at ${time(ms)}${span}` : a[0] > 0 || a[2] > 0 ? `Partly visible here near moon${a[0] > 0 ? "set" : "rise"}${span}` : "Not visible from here";
  out.push({ sun: false, kind: e.kind, name: NAME(false, e.kind), ...p, lat: null, lon: null, see, seen: see[0] !== "N" });
}
out.sort((a, b) => a.t - b.t);
for (const e of out) e.day = local(e.t * 1000, { month: "short", day: "numeric", year: "numeric" });

// name, solar longitude at the peak, first and last day, radiant RA and Dec, km/s, meteors an hour, where they come from
const SHOWERS = [
  ["Quadrantids", 283.15, [12, 28], [1, 12], 230, 49, 41, 80, "Bootes"], ["Lyrids", 32.32, [4, 14], [4, 30], 271, 34, 49, 18, "Lyra"],
  ["Eta Aquariids", 45.5, [4, 19], [5, 28], 338, -1, 66, 50, "Aquarius"], ["Delta Aquariids", 128, [7, 12], [8, 23], 340, -16, 41, 25, "Aquarius"],
  ["Perseids", 140.0, [7, 17], [8, 24], 48, 58, 59, 110, "Perseus"], ["Draconids", 195.4, [10, 6], [10, 10], 263, 56, 20, 5, "Draco"],
  ["Orionids", 208, [10, 2], [11, 7], 95, 16, 66, 20, "Orion"], ["Southern Taurids", 223, [9, 20], [11, 20], 52, 15, 27, 7, "Taurus"],
  ["Northern Taurids", 230, [10, 20], [12, 10], 58, 22, 29, 5, "Taurus"], ["Leonids", 235.27, [11, 6], [11, 30], 152, 22, 71, 15, "Leo"],
  ["Geminids", 262.2, [12, 4], [12, 20], 112, 33, 35, 150, "Gemini"], ["Ursids", 270.7, [12, 17], [12, 26], 217, 76, 33, 10, "the Little Dipper"],
];
// IMO gives solar longitudes for J2000; the search below is for the equinox of date.
const showers = [];
for (let y = 2026; y <= 2026 + YEARS; y++)
  for (const [name, sl, a, b, ra, dec, v, zhr, from] of SHOWERS) {
    const want = sl + (y + 0.5 - 2000) * 0.013969, t = A.SearchSunLongitude(want % 360, new Date(Date.UTC(y, a[0] > 11 && b[0] < 2 ? 0 : a[0] - 1, 1)), 200);
    const ms = +t.date;
    if (ms < +FROM || t.date.getUTCFullYear() !== y) continue;
    const Y0 = a[0] > b[0] && t.date.getUTCMonth() < 6 ? y - 1 : y;
    showers.push({ name, t: sec(ms), from: sec(Date.UTC(Y0, a[0] - 1, a[1], 12)), to: sec(Date.UTC(a[0] > b[0] ? Y0 + 1 : y, b[0] - 1, b[1], 12)), ra, dec, v, zhr, moon: Math.round(A.Illumination("Moon", t).phase_fraction * 100), sky: from });
  }
showers.sort((a, b) => a.t - b.t);
const rows = (l) => l.map((r) => `  ${JSON.stringify(r)},`).join("\n");
writeFileSync(new URL("../space_sky.mjs", import.meta.url), `// Made by tools/space_sky.mjs; run it again to extend it. Times are Unix seconds; "see" is from ${DEFAULTS.place}.\nexport const ECLIPSES = [\n${rows(out)}\n];\nexport const SHOWERS = [\n${rows(showers)}\n];\n`);
console.log(out.length, "eclipses,", showers.length, "showers, to", TO.toISOString().slice(0, 10));
