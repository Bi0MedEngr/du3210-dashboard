import * as lcars from "./lcars.mjs";
import * as tron from "./tron.mjs";
import * as pipboy from "./pipboy.mjs";
import * as winamp from "./winamp.mjs";
import * as win31 from "./win31.mjs";
import * as cyber from "./cyber.mjs";

export const W = 1600, H = 600;
export const RAIL_W = 200;
export const FONT = "'DejaVu Sans', Helvetica, Arial, sans-serif";
// Selectable fonts and looks (Settings page); the first is the default. Files: fonts/<file>-{Regular,Bold}.ttf
// from tools/make_fonts.py, which also prints scale (font sizes x scale keeps text no wider
// than DejaVu Sans, which the layouts were drawn for).
export const FONTS = [
  { id: "inter", name: "Inter", family: "Inter", file: "Inter" },
  { id: "dejavu", name: "DejaVu Sans", family: "DejaVu Sans", file: "DejaVuSans" },
  { id: "nunito", name: "Nunito", family: "Nunito", file: "Nunito" },
  { id: "barlow", name: "Barlow", family: "Barlow", file: "Barlow" },
  { id: "rajdhani", name: "Rajdhani", family: "Rajdhani", file: "Rajdhani" },
  { id: "mono", name: "JetBrains Mono", family: "JetBrains Mono", file: "JetBrainsMono" },
  { id: "comic", name: "Comic Neue", family: "Comic Neue", file: "ComicNeue" },
  { id: "fancy", name: "Monsieur La Doulaise", family: "Monsieur La Doulaise", file: "MonsieurLaDoulaise" },
  { id: "blobs", name: "Flow Circular", family: "Flow Circular", file: "FlowCircular" },
  { id: "creepy", name: "Creepster", family: "Creepster", file: "Creepster" },
  { id: "arcade", name: "Press Start 2P", family: "Press Start 2P", file: "PressStart2P", scale: 0.6 },
  { id: "gothic", name: "UnifrakturMaguntia", family: "UnifrakturMaguntia", file: "UnifrakturMaguntia" },
  { id: "neon", name: "Monoton", family: "Monoton", file: "Monoton", scale: 0.98 },
  { id: "lcars", name: "LCARS", family: "Antonio", file: "Antonio", skin: lcars },  // a whole look, not just a font
  { id: "tron", name: "TRON", family: "Oxanium", file: "Oxanium", skin: tron },
  { id: "pipboy", name: "Pip-Boy", family: "Dash Terminal", file: "DashTerminal", skin: pipboy },
  { id: "winamp", name: "Winamp", family: "Jersey 10", file: "Jersey10", skin: winamp },
  { id: "win31", name: "Windows 3.1", family: "Dash93 R11", file: "Dash93", skin: win31 },
  { id: "cyber", name: "Cyberpunk", family: "Rajdhani", file: "Rajdhani", skin: cyber },
];
export const fontById = (id) => FONTS.find((f) => f.id === id) || FONTS[0];
const fontStack = (id) => `'${fontById(id).family}', 'DejaVu Sans', sans-serif`;

const BASE = {
  bg0: "#0b1120", bg1: "#111c32", rail: "#0e1830", card: "#16233f", cardEdge: "#223150",
  ink: "#f2f6ff", sub: "#8aa0c6", faint: "#5a6f95",
  accent: "#4aa8ff", accentDim: "#1d3a63", warm: "#ffb24a", cool: "#6fe3c4", rain: "#4aa8ff", em: 0.52,
};
// The colors in use: every exported drawing function starts by picking its font's.
let C = BASE;
const skinOf = (id) => fontById(id).skin;
const use = (font) => { C = skinOf(font)?.palette || BASE; };
// A choice button's look, on or off. The mirror recolors these itself (settings_sync in client/dash.c).
const choice = (on, off = C.sub) => (on
  ? { fill: C.btnOn || C.accentDim, edge: C.btnOnEdge || C.accent, ew: 3, text: C.btnOnText || C.accent }
  : { fill: C.btnOff || C.card, edge: C.btnOffEdge || C.cardEdge, ew: 1.5, text: C.btnOffText || off });
const choiceBox = (b, r, c) => rrect(b.x, b.y, b.w, b.h, Math.min(C.btnR || r, b.h / 2), `fill="${c.fill}" stroke="${c.edge}" stroke-width="${c.ew}"`);

export function wmo(code) {
  const m = {
    0: ["Clear", "sun"], 1: ["Mostly clear", "sun"], 2: ["Partly cloudy", "pcloud"],
    3: ["Overcast", "cloud"], 45: ["Fog", "fog"], 48: ["Rime fog", "fog"],
    51: ["Light drizzle", "drizzle"], 53: ["Drizzle", "drizzle"], 55: ["Heavy drizzle", "drizzle"],
    61: ["Light rain", "rain"], 63: ["Rain", "rain"], 65: ["Heavy rain", "rain"],
    66: ["Freezing rain", "rain"], 67: ["Freezing rain", "rain"],
    71: ["Light snow", "snow"], 73: ["Snow", "snow"], 75: ["Heavy snow", "snow"], 77: ["Snow grains", "snow"],
    80: ["Rain showers", "rain"], 81: ["Rain showers", "rain"], 82: ["Heavy showers", "rain"],
    85: ["Snow showers", "snow"], 86: ["Snow showers", "snow"],
    95: ["Thunderstorm", "storm"], 96: ["Thunderstorm", "storm"], 99: ["Thunderstorm", "storm"],
  };
  return m[code] || ["—", "cloud"];
}

// Night hours (Open-Meteo is_day = 0) swap the sun for a moon.
export function wxIcon(code, night) {
  const ic = wmo(code)[1];
  return night ? ({ sun: "moon", pcloud: "pcloudN" }[ic] || ic) : ic;
}

export const esc = (s) => String(s).replace(/[&<>]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" }[c]));
const rrect = (x, y, w, h, r, attrs) => {
  if (C.box) return C.box(x, y, w, h, attrs);
  if (C.maxR) r = Math.min(r, C.maxR);  // a look with hard corners
  return `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ry="${r}" ${attrs}/>`;
};

export function icon(key, x, y, s, warm = C.warm) {
  const g = (inner) => `<g transform="translate(${x} ${y}) scale(${s / 100})">${inner}</g>`;
  const sun = `<circle cx="50" cy="50" r="22" fill="${warm}"/>${
    Array.from({ length: 8 }, (_, i) => {
      const a = (i * Math.PI) / 4;
      const x1 = 50 + Math.cos(a) * 30, y1 = 50 + Math.sin(a) * 30, x2 = 50 + Math.cos(a) * 40, y2 = 50 + Math.sin(a) * 40;
      return `<line x1="${x1.toFixed(1)}" y1="${y1.toFixed(1)}" x2="${x2.toFixed(1)}" y2="${y2.toFixed(1)}" stroke="${warm}" stroke-width="6" stroke-linecap="round"/>`;
    }).join("")}`;
  const cloud = (col = "#cdd9ef") => `<path d="M28 68 a18 18 0 0 1 2 -35 a24 24 0 0 1 45 -3 a16 16 0 0 1 1 38 Z" fill="${col}"/>`;
  const drops = (col, n) => Array.from({ length: n }, (_, i) => `<line x1="${34 + i * 16}" y1="72" x2="${30 + i * 16}" y2="88" stroke="${col}" stroke-width="5" stroke-linecap="round"/>`).join("");
  const flakes = (col) => Array.from({ length: 3 }, (_, i) => `<circle cx="${34 + i * 16}" cy="80" r="4" fill="${col}"/>`).join("");
  const moon = `<path d="M50.3 18 A32 32 0 1 0 78.9 63.7 A27 27 0 0 1 50.3 18 Z" fill="#e3e9ff"/>`;
  switch (key) {
    case "sun": return g(sun);
    case "moon": return g(moon);
    case "pcloudN": return g(`<g transform="translate(-4 -12) scale(0.72)">${moon}</g>${cloud()}`);
    case "pcloud": return g(`<g transform="translate(-6 -10) scale(0.7)">${sun}</g>${cloud()}`);
    case "cloud": return g(cloud("#b9c6e0"));
    case "fog": return g(`${cloud("#b9c6e0")}${[78, 86].map((yy) => `<line x1="20" y1="${yy}" x2="82" y2="${yy}" stroke="${C.faint}" stroke-width="5" stroke-linecap="round"/>`).join("")}`);
    case "drizzle": return g(`${cloud()}${drops(C.rain, 2)}`);
    case "rain": return g(`${cloud()}${drops(C.rain, 3)}`);
    case "snow": return g(`${cloud()}${flakes("#dbe7ff")}`);
    case "storm": return g(`${cloud("#9fb0d0")}<path d="M52 70 l-12 18 h10 l-6 16 l20 -24 h-10 l8 -10 Z" fill="${C.warm}"/>`);
    default: return g(cloud());
  }
}

export function navIcon(key, x, y, s, col) {
  const g = (inner) => `<g transform="translate(${x} ${y}) scale(${s / 100})" fill="none" stroke="${col}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round">${inner}</g>`;
  switch (key) {
    case "weather": return g(`<circle cx="38" cy="40" r="16"/><path d="M40 78 a16 16 0 0 1 2 -31 a21 21 0 0 1 40 -3 a14 14 0 0 1 1 34 Z"/>`);
    case "hourly": return g(`<line x1="20" y1="80" x2="20" y2="56"/><line x1="40" y1="80" x2="40" y2="40"/><line x1="60" y1="80" x2="60" y2="28"/><line x1="80" y1="80" x2="80" y2="50"/>`);
    case "clock": return g(`<circle cx="50" cy="50" r="34"/><path d="M50 30 v22 l14 10"/>`);
    case "claude": return g(`<path d="M16 70 A36 36 0 1 1 84 70"/><path d="M50 64 L68 38"/><circle cx="50" cy="64" r="4"/>`);
    case "music": return g(`<path d="M38 74 V26 L80 18 V66"/><circle cx="28" cy="74" r="11"/><circle cx="70" cy="66" r="11"/>`);
    case "radar": return g(`<circle cx="50" cy="50" r="12"/><path d="M50 50 L50 14 A36 36 0 0 1 82 68" /><circle cx="50" cy="50" r="30" stroke-opacity="0.5"/>`);
    case "space": return g(`<circle cx="50" cy="50" r="19"/><path d="M34 62 C14 74 8 84 14 88 C24 94 60 72 78 50 C94 30 96 16 88 13 C82 11 72 18 64 26"/>`);
    case "launch": return g(`<rect x="18" y="18" width="26" height="26" rx="6"/><rect x="56" y="18" width="26" height="26" rx="6"/><rect x="18" y="56" width="26" height="26" rx="6"/><rect x="56" y="56" width="26" height="26" rx="6"/>`);
    default: return g(`<circle cx="50" cy="50" r="30"/>`);
  }
}

// Reusable "rain chance across the next N hours" bar strip, hourly-page style.
function precipStrip(hours, x, y, w, { title, maxH = 56, n = 12, labelEvery = 3 } = {}) {
  const hrs = hours.slice(0, n);
  const gap = 8, colW = (w - gap * (hrs.length - 1)) / hrs.length;
  const base = y + (title ? 24 : 0) + maxH + 20;
  const bars = hrs.map((h, i) => {
    const bx = x + i * (colW + gap), cx = bx + colW / 2;
    const bh = Math.max(3, (Math.max(0, h.pop) / 100) * maxH);
    const by = base - bh;
    const strong = h.pop >= 25;
    return `<g>
      ${rrect(cx - Math.min(13, colW / 2 - 2), by, Math.min(26, colW - 4), bh, 7, `fill="${strong ? C.cool : C.accentDim}"`)}
      ${h.pop >= 20 ? `<text x="${cx}" y="${by - 7}" text-anchor="middle" font-size="${colW < 40 ? 15 : 19}" font-weight="700" fill="${C.cool}">${h.pop}%</text>` : ""}
      ${i % labelEvery === 0 ? `<text x="${cx}" y="${base + 24}" text-anchor="middle" font-size="18" fill="${C.faint}">${esc(h.label)}</text>` : ""}
    </g>`;
  }).join("");
  return `${title ? `<text x="${x}" y="${y + 14}" font-size="20" font-weight="700" fill="${C.sub}" letter-spacing="1">${esc(title)}</text>` : ""}
    <line x1="${x}" y1="${base}" x2="${x + w}" y2="${base}" stroke="${C.cardEdge}" stroke-width="1.5"/>
    ${bars}`;
}

// ---- pages ----
function pageWeather(d, a) {
  const [label] = wmo(d.current.code);
  const ic = wxIcon(d.current.code, d.current.night);
  const x0 = a.x + 44;
  const divX = a.x + 590;
  // Four-digit times (10:00-12:59) get a smaller clock so "PM" clears the divider in every font.
  const clockFs = d.time.hhmm.length >= 5 ? 140 : 168;
  const n = d.days.length, gap = 16, pad = 44;
  const colW = (a.w - pad * 2 - gap * (n - 1)) / n;
  const stripY = 452, stripH = 116;
  const strip = d.days.map((day, i) => {
    const x = a.x + pad + i * (colW + gap);
    const [, dic] = wmo(day.code);
    return `<g>${rrect(x, stripY, colW, stripH, 18, `fill="${i === 0 ? C.bg1 : C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}
      <text x="${x + colW / 2}" y="${stripY + 30}" text-anchor="middle" font-size="23" font-weight="700" fill="${i === 0 ? C.accent : C.sub}">${esc(day.dow)}</text>
      ${icon(dic, x + colW / 2 - 26, stripY + 28, 52)}
      <text x="${x + colW / 2}" y="${stripY + stripH - 20}" text-anchor="middle" font-size="25"><tspan font-weight="700" fill="${C.ink}">${day.hi}°</tspan><tspan fill="${C.sub}">  ${day.lo}°</tspan></text></g>`;
  }).join("");
  const pstrip = precipStrip(d.hours, x0, 312, divX - 24 - x0, { title: "RAIN CHANCE · NEXT 12H", maxH: 50, n: 12, labelEvery: 3 });
  return `
    <text x="${x0}" y="${236}" font-size="${clockFs}" font-weight="800" fill="${C.ink}" letter-spacing="-4">${esc(d.time.hhmm)}<tspan font-size="${Math.round(clockFs * 0.36)}" fill="${C.sub}" dx="12">${esc(d.time.ampm)}</tspan></text>
    <text x="${x0 + 6}" y="${292}" font-size="36" font-weight="600" fill="${C.sub}">${esc(d.time.dateLine)}</text>
    ${pstrip}
    <line x1="${divX}" y1="110" x2="${divX}" y2="392" stroke="${C.cardEdge}" stroke-width="2"/>
    ${icon(ic, divX + 36, 120, 140)}
    <text x="${divX + 200}" y="268" font-size="160" font-weight="800" fill="${C.ink}">${d.current.temp}<tspan font-size="74" dy="-66" fill="${C.sub}">°</tspan></text>
    <text x="${divX + 40}" y="322" font-size="38" font-weight="600" fill="${C.ink}">${esc(label)}</text>
    ${[["Feels", `${d.current.feels}°`], ["Humidity", `${d.current.hum}%`], ["Wind", `${d.current.wind} mph`], ["Hi / Lo", `${d.current.hi}° / ${d.current.lo}°`]]
      .map(([k, v], i) => { const x = divX + 40 + i * 176; return `<text x="${x}" y="372" font-size="21" fill="${C.faint}">${esc(k)}</text><text x="${x}" y="406" font-size="32" font-weight="700" fill="${C.ink}">${esc(v)}</text>`; }).join("")}
    ${strip}`;
}

function pageHourly(d, a) {
  const pad = 44, gap = 14, n = Math.min(d.hours.length, 12);
  const colW = (a.w - pad * 2 - gap * (n - 1)) / n;
  const botBase = 470, barMax = 190;
  const temps = d.hours.slice(0, n).map((h) => h.temp);
  // Bars span the day's low..high (widened to cover every shown hour), at least 10°,
  // so a degree or two of drift reads as small.
  let tmin = Math.min(d.current.lo, ...temps), tmax = Math.max(d.current.hi, ...temps);
  const widen = Math.max(0, 10 - (tmax - tmin)) / 2;
  tmin -= widen; tmax += widen;
  const span = tmax - tmin;
  const cols = d.hours.slice(0, n).map((h, i) => {
    const x = a.x + pad + i * (colW + gap), cx = x + colW / 2;
    const ic = wxIcon(h.code, h.night);
    const barH = 30 + ((h.temp - tmin) / span) * barMax;
    const barY = botBase - barH;
    return `<g>
      <text x="${cx}" y="128" text-anchor="middle" font-size="22" font-weight="700" fill="${i === 0 ? C.accent : C.sub}">${esc(h.label)}</text>
      ${icon(ic, cx - 24, 146, 48)}
      <text x="${cx}" y="${barY - 14}" text-anchor="middle" font-size="30" font-weight="800" fill="${C.ink}">${h.temp}°</text>
      ${rrect(cx - 16, barY, 32, barH, 12, `fill="${i === 0 ? C.accent : C.accentDim}"`)}
      <text x="${cx}" y="${botBase + 32}" text-anchor="middle" font-size="22" fill="${h.pop > 5 ? C.cool : C.faint}">${h.pop || 0}%</text>
    </g>`;
  }).join("");
  return `
    <line x1="${a.x + pad}" y1="${botBase}" x2="${a.x + a.w - pad}" y2="${botBase}" stroke="${C.cardEdge}" stroke-width="2"/>
    <text x="${a.x + pad}" y="${botBase + 70}" font-size="18" font-weight="700" fill="${C.faint}" letter-spacing="1">RAIN CHANCE</text>
    ${cols}`;
}

function pageClock(d, a) {
  const cx = a.x + a.w / 2;
  const sun = d.sun || { rise: "—", set: "—", dayLen: "—" };
  return `
    <text x="${cx}" y="300" text-anchor="middle" font-size="280" font-weight="800" fill="${C.ink}" letter-spacing="-6">${esc(d.time.hhmm)}<tspan font-size="96" fill="${C.sub}" dx="10">${esc(d.time.ampm)}</tspan></text>
    <text x="${cx}" y="392" text-anchor="middle" font-size="48" font-weight="600" fill="${C.sub}">${esc(d.time.dateLine)}</text>
    ${[["Sunrise", sun.rise], ["Daylight", sun.dayLen], ["Sunset", sun.set]].map(([k, v], i) => {
      const x = cx + (i - 1) * 380;
      return `<text x="${x}" y="488" text-anchor="middle" font-size="24" fill="${C.faint}">${esc(k)}</text><text x="${x}" y="532" text-anchor="middle" font-size="40" font-weight="700" fill="${C.ink}">${esc(v)}</text>`;
    }).join("")}`;
}

// Radar: NOAA's reflectivity mosaic over our dark basemap, San Antonio to Beaumont
// (tools/radar_basemap.py), filling the height next to the rail. The device client
// animates the frames into the same box (/radar.txt); this PNG shows the newest one.
export const RADAR = { dx: RAIL_W + 18, dy: 18, dw: 1044, dh: H - 36, r: 16 };  // must match tools/radar_basemap.py

function pageRadar(d, a) {
  const R = RADAR;
  const [label] = wmo(d.current.code);
  const px = R.dx + R.dw + 30;
  const img = (href) => href ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${href}"/>` : "";
  return `
    <clipPath id="rclip">${rrect(R.dx, R.dy, R.dw, R.dh, R.r, "")}</clipPath>
    ${rrect(R.dx, R.dy, R.dw, R.dh, R.r, `fill="#18202f"`)}
    ${img(d.radarBaseHref)}${img(d.radarHref)}
    ${rrect(R.dx - 1, R.dy - 1, R.dw + 2, R.dh + 2, R.r + 1, `fill="none" stroke="${C.cardEdge}" stroke-width="2"`)}
    <text x="${px}" y="70" font-size="26" font-weight="700" fill="${C.sub}" letter-spacing="2">RADAR</text>
    <text x="${px}" y="104" font-size="20" fill="${C.faint}">${d.radarTime ? `as of ${esc(d.radarTime)}` : "NOAA reflectivity"}</text>
    <text x="${px - 4}" y="250" font-size="128" font-weight="800" fill="${C.ink}">${d.current.temp}<tspan font-size="60" dy="-54" fill="${C.sub}">°</tspan></text>
    <text x="${px}" y="300" font-size="30" font-weight="600" fill="${C.ink}">${esc(label)}</text>
    ${[["Feels", `${d.current.feels}°`], ["Humidity", `${d.current.hum}%`], ["Wind", `${d.current.wind} mph`]]
      .map(([k, v], i) => { const y = 372 + i * 72; return `<text x="${px}" y="${y}" font-size="20" fill="${C.faint}">${esc(k)}</text><text x="${px}" y="${y + 32}" font-size="30" font-weight="700" fill="${C.ink}">${esc(v)}</text>`; }).join("")}`;
}

// ---- space weather. The device draws the 3D scene in the box itself (client/space.c, space3d.c);
// this page is the numbers beside it.
export const SPACE = { dx: RAIL_W + 18, dy: 18, dw: 1044, dh: H - 36, r: 16 };  // must match SPX/SPY/SP_W/SP_H in the client
const kpWord = (k) => (k >= 5 ? `G${Math.min(5, Math.floor(k) - 4)} storm` : k >= 4 ? "Active" : k >= 3 ? "Unsettled" : "Quiet");
const kpColor = (k) => (k >= 5 ? LEVEL.bad : k >= 4 ? LEVEL.warn : LEVEL.ok);
const FLARE_WORD = { A: "very low", B: "low", C: "small", M: "strong", X: "extreme" };
const STORM = ["", "Minor", "Moderate", "Strong", "Severe", "Extreme"];
export function spaceFacts(d) {  // the page's words and numbers; "\u2014" for what is missing
  const s = d.space || {}, has = (v) => v !== null && v !== undefined;
  const day = (iso) => new Intl.DateTimeFormat("en-US", { timeZone: "UTC", weekday: "short" }).format(new Date(`${iso}T12:00:00Z`));  // short: a long one runs under the cog
  return {
    kp: has(s.kp) ? s.kp.toFixed(1) : "\u2014", kpWord: has(s.kp) ? kpWord(s.kp) : "", kpColor: has(s.kp) ? kpColor(s.kp) : null,
    watch: s.watch ? `${STORM[s.watch.g] || ""} storm due ${day(s.watch.date)}` : null,
    bars: (s.bars || []).map((b) => ({ ...b, color: kpColor(b.kp) })),
    rows: [
      ["Solar wind", has(s.speed) ? `${(Math.round(s.speed * 0.2236936) * 10000).toLocaleString("en-US")} mph` : "\u2014"],
      ["Its magnetic field", has(s.bz) ? (Math.round(s.bz) === 0 ? "Neutral" : `${Math.abs(Math.round(s.bz))} nT ${s.bz < 0 ? "south" : "north"}`) : "\u2014"],
      ["Solar flares", s.flare ? `${s.flare} \u00b7 ${FLARE_WORD[s.flare[0]]}` : "\u2014"],
    ],
  };
}
function pageSpace(d) {
  const S = SPACE, f = spaceFacts(d), px = S.dx + S.dw + 30, w = W - 44 - px;
  const bars = f.bars, base = 330, maxH = 104, step = w / Math.max(1, bars.length), nowI = bars.findIndex((b) => b.future);
  return `
    ${rrect(S.dx, S.dy, S.dw, S.dh, S.r, `fill="#060a18"`)}
    ${d.spaceDraws ? "" : `<text x="${S.dx + S.dw / 2}" y="${H / 2}" text-anchor="middle" font-size="24" fill="${C.faint}">The 3D view needs newer mirror firmware</text>`}
    ${rrect(S.dx - 1, S.dy - 1, S.dw + 2, S.dh + 2, S.r + 1, `fill="none" stroke="${C.cardEdge}" stroke-width="2"`)}
    <text x="${px}" y="54" font-size="22" font-weight="700" fill="${C.sub}" letter-spacing="1">SPACE WEATHER</text>
    <text x="${px}" y="88" font-size="19" fill="${f.watch ? LEVEL.warn : C.faint}">${f.watch || "No storms expected"}</text>
    <text x="${px - 3}" y="196" font-size="96" font-weight="800" fill="${C.ink}">${f.kp}</text>
    <text x="${W - 44}" y="164" text-anchor="end" font-size="19" fill="${C.faint}">Kp index</text>
    <text x="${W - 44}" y="194" text-anchor="end" font-size="24" font-weight="700" fill="${f.kpColor || C.faint}">${f.kpWord}</text>
    ${bars.map((b, i) => { const h = Math.max(4, (Math.min(9, b.kp) / 9) * maxH); return rrect((px + i * step).toFixed(1), (base - h).toFixed(1), (step - 3).toFixed(1), h.toFixed(1), 2.5, `fill="${b.color}" fill-opacity="${b.future ? 0.45 : 1}"`); }).join("")}
    <line x1="${px}" y1="${base + 3}" x2="${W - 44}" y2="${base + 3}" stroke="${C.cardEdge}" stroke-width="1.5"/>
    ${nowI > 0 ? `<text x="${px}" y="${base + 26}" font-size="17" fill="${C.faint}">Past day</text><text x="${W - 44}" y="${base + 26}" text-anchor="end" font-size="17" fill="${C.faint}">Next 2 days</text>` : ""}
    ${f.rows.map(([k, v], i) => { const y = 404 + i * 66; return `<text x="${px}" y="${y}" font-size="19" fill="${C.faint}">${esc(k)}</text><text x="${px}" y="${y + 31}" font-size="27" font-weight="700" fill="${C.ink}">${esc(v)}</text>`; }).join("")}`;
}

// Frame-time labels for the device animation: one 200x40 row per label, newest last.
export const RADAR_LABEL = { w: 200, h: 40 };
export function radarLabelsSVG(labels, font) {
  use(font);
  const { w, h } = RADAR_LABEL;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h * labels.length}" font-family="${fontStack(font)}">
  ${labels.map((l, i) => `${rrect(2, i * h + 2, w - 4, h - 4, 10, `fill="${C.bg0}" fill-opacity="0.82"`)}
    <text x="${w / 2}" y="${i * h + 29}" text-anchor="middle" font-size="23" font-weight="700" fill="${i === labels.length - 1 ? C.accent : C.ink}">${esc(l)}</text>`).join("")}
</svg>`;
}

// ---- music (Spotify, see worker/src/spotify.js)
// Player on the left, the playing playlist on the right. The device draws the list itself
// (it scrolls under a finger) from 16-row tiles, into LIST.view, over the empty card here.
const MUSIC = { artX: RAIL_W + 44, artY: 92, art: 330 };
MUSIC.colX = MUSIC.artX + MUSIC.art + 36;
export const LIST = { x: 1096, y: 92, w: 460, h: 464, rowH: 66, perTile: 16 };
LIST.view = { x: LIST.x + 8, y: LIST.y + 62, w: LIST.w - 16, h: LIST.h - 70 };
MUSIC.colW = LIST.x - 40 - MUSIC.colX;
MUSIC.barX = MUSIC.artX, MUSIC.barW = LIST.x - 40 - MUSIC.artX;
export const musicBox = () => MUSIC;
// Control buttons: [action, cx, cy, r]; tap rows in tapTargets(3).
export function musicButtons() {
  const cx = MUSIC.colX + MUSIC.colW / 2, cy = 352;
  return [["shuffle", cx - 218, cy, 30], ["prev", cx - 128, cy, 44], ["toggle", cx, cy, 60], ["next", cx + 128, cy, 44], ["repeat", cx + 218, cy, 30]];
}
const fit = (text, size, width) => {  // rough truncation; no text metrics in SVG
  const max = Math.max(4, Math.floor(width / (size * C.em)));
  return text.length > max ? text.slice(0, max - 1).trimEnd() + "\u2026" : text;
};
export const mmss = (ms) => `${Math.floor(ms / 60000)}:${String(Math.floor(ms / 1000) % 60).padStart(2, "0")}`;

// Shuffle and repeat: line glyphs, accent-colored when on (repeat "track" adds a 1).
function modeButton(act, cx, cy, r, m) {
  const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off", col = on ? C.accent : C.sub;
  const g = act === "shuffle"
    ? `<path d="M${cx - 15} ${cy - 9} h6 c8 0 12 18 20 18 h5"/><path d="M${cx - 15} ${cy + 9} h6 c8 0 12 -18 20 -18 h5"/>
       <path d="M${cx + 12} ${cy - 13} l5 4 l-5 4"/><path d="M${cx + 12} ${cy + 5} l5 4 l-5 4"/>`
    : `<path d="M${cx - 12} ${cy + 3} v-5 a6 6 0 0 1 6 -6 h18"/><path d="M${cx + 8} ${cy - 12} l4 4 l-4 4"/>
       <path d="M${cx + 12} ${cy - 3} v5 a6 6 0 0 1 -6 6 h-18"/><path d="M${cx - 8} ${cy + 12} l-4 -4 l4 -4"/>`;
  return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="${on ? C.accentDim : C.card}" stroke="${on ? C.accent : C.cardEdge}" stroke-width="2"/>
    <g fill="none" stroke="${col}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round">${g}</g>
    ${act === "repeat" && m.repeat === "track" ? `<circle cx="${cx + 13}" cy="${cy - 13}" r="8" fill="${C.accent}"/><text x="${cx + 13}" y="${cy - 8.5}" text-anchor="middle" font-size="12" font-weight="800" fill="${C.bg0}">1</text>` : ""}`;
}

function musicButton(act, cx, cy, r, m) {
  if (act === "shuffle" || act === "repeat") return modeButton(act, cx, cy, r, m);
  const playing = m.playing;
  const glyph = act === "toggle"
    ? (playing ? `<rect x="${cx - 18}" y="${cy - 24}" width="12" height="48" rx="3"/><rect x="${cx + 6}" y="${cy - 24}" width="12" height="48" rx="3"/>`
               : `<path d="M${cx - 14} ${cy - 26} L${cx + 26} ${cy} L${cx - 14} ${cy + 26} Z"/>`)
    : act === "next"
      ? `<path d="M${cx - 18} ${cy - 18} L${cx + 6} ${cy} L${cx - 18} ${cy + 18} Z"/><rect x="${cx + 8}" y="${cy - 18}" width="8" height="36" rx="2"/>`
      : `<path d="M${cx + 18} ${cy - 18} L${cx - 6} ${cy} L${cx + 18} ${cy + 18} Z"/><rect x="${cx - 16}" y="${cy - 18}" width="8" height="36" rx="2"/>`;
  const main = act === "toggle";
  return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="${main ? C.accent : C.card}" stroke="${main ? C.accent : C.cardEdge}" stroke-width="2"/>
    <g fill="${main ? C.bg0 : C.ink}">${glyph}</g>`;
}

// The list card: the playing playlist's tracks, or (d.listMode "playlists") the user's
// playlists. The header is one tap target (LIST.head) that switches between the two.
LIST.head = { x: LIST.x, y: LIST.y, w: LIST.w, h: 58 };
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists";
  const note = pls ? (plsOk ? "" : "Re-link Spotify to list playlists (/spotify/login with the key).")
    : pl && !pl.none ? ""
    : !m || !m.linked || m.idle || m.error ? "Play a playlist, or pick one above."
    : !pl ? "Not playing from a playlist."
    : pl.none ? "Spotify only lists tracks of your own playlists." : "";
  const title = pls ? "YOUR PLAYLISTS" : pl && !pl.none ? pl.name.toUpperCase() : "PLAYLIST";
  const pillW = pls ? 96 : 138, px = L.x + L.w - 14 - pillW, py = L.y + 13;
  const chev = pls
    ? `<path d="M${px + 24} ${py + 9} l-7 7 l7 7" fill="none" stroke="${C.accent}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>`
    : `<path d="M${px + pillW - 24} ${py + 9} l7 7 l-7 7" fill="none" stroke="${C.accent}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>`;
  return `${rrect(L.x, L.y, L.w, L.h, 20, `fill="${C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}
    <text x="${L.x + 22}" y="${L.y + 38}" font-size="20" font-weight="700" fill="${C.sub}" letter-spacing="1">${esc(fit(title, 20, (L.w - pillW - 50) * 0.72))}</text>
    ${rrect(px, py, pillW, 32, 16, `fill="${C.accentDim}"`)}${chev}
    <text x="${pls ? px + pillW / 2 + 9 : px + pillW / 2 - 8}" y="${py + 22}" text-anchor="middle" font-size="17" font-weight="700" fill="${C.accent}">${pls ? "Back" : "Playlists"}</text>
    <line x1="${L.x + 14}" y1="${L.y + 56}" x2="${L.x + L.w - 14}" y2="${L.y + 56}" stroke="${C.cardEdge}" stroke-width="1.5"/>
    ${note ? `<text x="${L.x + L.w / 2}" y="${L.y + L.h / 2 + 20}" text-anchor="middle" font-size="18" fill="${C.faint}">${esc(fit(note, 18, L.w - 36))}</text>` : ""}`;
}

// One tile of list rows (perTile rows from index `start`), the width of LIST.view.
// rows: [{title, sub, right, num}]; num shows the row number (tracks), else titles start left.
export function listTileSVG(rows, start, font) {
  use(font);
  const L = LIST, w = L.view.w, rh = L.rowH, h = rh * L.perTile, k = fontById(font).scale || 1;
  const fs = (n) => Math.round(n * k * (C.grow || 1) * 10) / 10, say = C.caps ? (t) => String(t).toUpperCase() : (t) => t;
  const body = rows.slice(start, start + L.perTile).map((t, j) => {
    const y = j * rh, i = start + j, tx = t.num ? 62 : 22, tw = w - tx - (t.right ? 74 : 20);
    return `${t.num ? `<text x="46" y="${y + 40}" text-anchor="end" font-size="${fs(15)}" fill="${C.faint}">${i + 1}</text>` : ""}
      <text x="${tx}" y="${y + 29}" font-size="${fs(21)}" font-weight="700" fill="${t.off ? C.faint : C.ink}">${esc(say(fit(t.title, 21, tw)))}</text>
      <text x="${tx}" y="${y + 53}" font-size="${fs(16)}" fill="${t.hot ? C.accent : t.off ? C.faint : C.sub}">${esc(say(fit(t.sub, 16, tw)))}</text>
      ${t.right ? `<text x="${w - 14}" y="${y + 29}" text-anchor="end" font-size="${fs(16)}" fill="${C.faint}">${esc(t.right)}</text>` : ""}
      <line x1="14" y1="${y + rh - 0.5}" x2="${w - 14}" y2="${y + rh - 0.5}" stroke="${C.cardEdge}" stroke-width="1"/>`;
  }).join("");
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}" font-family="${fontStack(font)}">
  <rect width="${w}" height="${h}" fill="${C.card}"/>${body}</svg>`;
}
export const trackRows = (tracks) => tracks.map((t) => ({ title: t.name, sub: t.ok === false ? `${t.artist} \u00b7 unavailable` : t.artist, right: t.dur ? mmss(t.dur) : "", num: true, off: t.ok === false }));
export const playlistTileRows = (rows) => rows.map((r) => ({ title: r.name, sub: r.sub, hot: r.recent }));
export const LIST_COLORS = (font) => (use(font), { card: C.card, hl: C.listHl || C.accent, bar: C.faint });

// Progress bar and elapsed time. With d.clientProgress (np=1) the page leaves out the bar's fill
// and the elapsed time, and the device draws them every second (digitsSVG gives it the digits).
export const NP = { bar: { x: MUSIC.barX, y: 480, w: MUSIC.barW, h: 10 }, clock: { x: MUSIC.barX, y: 480 + 42 }, size: 21 };
// A look can have the mirror draw to the music (client/viz.c): kind 1 a visualizer in place of the
// album art, 2 a wave above the progress bar. Clients say so with viz=1 (d.vizDraws).
export const VIZ = (font) => (use(font), C.viz || null);
export const KNOB = (font) => (use(font), C.knob || null);  // the progress bar as a slider with this handle
export const NP_COLORS = (font) => (use(font), { fill: C.accent, paused: C.sub });
const DIGITS = "0123456789:";
// The digits sprite: one row, cell widths from digitCells (a colon is narrower); baseline 22 of 28.
export function digitCells(font) {
  use(font);
  const k = fontById(font).scale || 1, fs = (C.npSize || NP.size) * k, [d, colon] = C.npWidths || [0.62, 0.34];
  return { h: 28, base: 22 + (C.npSize ? 2 : 0), w: [...DIGITS].map((c) => Math.ceil(fs * (c === ":" ? colon : d))), fs };
}
export function digitsSVG(font) {
  use(font);
  const { h, base, w, fs } = digitCells(font);
  let x = 0;
  const cells = [...DIGITS].map((c, i) => {
    const t = C.npDigit ? C.npDigit(c, x, w[i], base) : `<text x="${x + w[i] / 2}" y="${base}" text-anchor="middle" font-size="${fs}"${C.npBold ? ' font-weight="700"' : ""} fill="${C.npInk || C.faint}">${c}</text>`;
    x += w[i];
    return t;
  }).join("");
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${x}" height="${h}" font-family="${fontStack(font)}">${cells}</svg>`;
}

function pageMusic(d) {
  const m = d.music, M = MUSIC;
  const card = listCard(m, d.listMode, d.playlistsOk);
  const message = (title, sub) => `
    ${rrect(M.artX, M.artY, M.art, M.art, 24, `fill="${C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}
    ${navIcon("music", M.artX + M.art / 2 - 60, M.artY + M.art / 2 - 60, 120, C.faint)}
    <text x="${M.colX}" y="160" font-size="38" font-weight="800" fill="${C.ink}">${esc(fit(title, 38, M.colW))}</text>
    <text x="${M.colX}" y="204" font-size="22" fill="${C.sub}">${esc(fit(sub, 22, M.colW))}</text>
    ${card}`;
  if (!m || m.setup) return message("Spotify isn't set up", "Add the Spotify app secrets to the Worker.");
  if (!m.linked) return message("Spotify isn't linked", "Open /spotify/login on the dashboard's URL.");
  if (m.error) return message("Spotify didn't answer", `Error ${m.error}; trying again shortly.`);
  const buttons = musicButtons().map(([act, cx, cy, r]) => musicButton(act, cx, cy, r, m)).join("");
  if (m.idle) return message("Nothing playing", "Start something on any Spotify device.") + buttons;
  const p = m.duration ? Math.min(1, m.progress / m.duration) : 0, by = NP.bar.y, live = !d.clientProgress;
  return `
    <clipPath id="art">${rrect(M.artX, M.artY, M.art, M.art, 24, "")}</clipPath>
    ${rrect(M.artX, M.artY, M.art, M.art, 24, `fill="${C.card}"`)}
    ${m.artHref ? `<image x="${M.artX}" y="${M.artY}" width="${M.art}" height="${M.art}" preserveAspectRatio="xMidYMid slice" clip-path="url(#art)" href="${m.artHref}"/>` : navIcon("music", M.artX + M.art / 2 - 60, M.artY + M.art / 2 - 60, 120, C.faint)}
    <text x="${M.colX}" y="140" font-size="38" font-weight="800" fill="${C.ink}">${esc(fit(m.track, 38, M.colW))}</text>
    <text x="${M.colX}" y="184" font-size="27" font-weight="600" fill="${C.sub}">${esc(fit(m.artist, 27, M.colW))}</text>
    <text x="${M.colX}" y="220" font-size="21" fill="${C.faint}">${esc(fit(m.album, 21, M.colW))}</text>
    ${rrect(M.barX, by, M.barW, 10, 5, `fill="${C.accentDim}"`)}
    ${live && p > 0 ? rrect(M.barX, by, Math.max(10, M.barW * p), 10, 5, `fill="${m.playing ? C.accent : C.sub}"`) : ""}
    ${live ? `<text x="${M.barX}" y="${by + 42}" font-size="21" fill="${C.faint}">${mmss(m.progress)}</text>` : ""}
    <text x="${M.barX + M.barW}" y="${by + 42}" text-anchor="end" font-size="21" fill="${C.faint}">${mmss(m.duration)}</text>
    ${buttons}${card}`;
}

// ---- launch pad (buttons that run on a Mac; see launchpad/launchpad.py)
// The Launch pad's title: the Elgato emblem (Simple Icons path, 24 x 24) turned from play into
// next (a bar at the triangle's tip), with an "elgringo" wordmark.
const ELGRINGO_EMBLEM = "m13.8818 8.3964.0261.0196 9.9494 5.7172c-.4884 2.729-1.9196 5.2223-4.0384 7.0253A11.9262 11.9262 0 0 1 12.097 24c-3.1925 0-6.1939-1.2477-8.4527-3.5144C1.3868 18.2188.1427 15.2044.1427 12c0-3.2042 1.244-6.2187 3.5015-8.4854C5.9019 1.248 8.9032 0 12.097 0c2.4394 0 4.7847.7333 6.783 2.1187 1.9526 1.354 3.4466 3.2357 4.3227 5.4422.1112.2829.2149.5736.3051.8657l-2.1255 1.2359a9.4924 9.4924 0 0 0-.2619-.8694c-1.354-3.8303-4.9813-6.4048-9.0237-6.4048C6.8171 2.3883 2.522 6.7005 2.522 12c0 5.2995 4.295 9.6115 9.5748 9.6115 2.052 0 4.0084-.6442 5.6596-1.8647 1.6172-1.1955 2.8036-2.8337 3.4309-4.7364l.0065-.0419L9.5906 8.3048v7.2256l4.0004-2.3138 2.06 1.1811-5.9962 3.4688-2.12-1.2126V7.1943l2.1174-1.2245 4.2309 2.4279-.0013-.0013";
export const elgringo = (x, C) =>
  `<g transform="translate(${x} 30) scale(1.32)"><path d="${ELGRINGO_EMBLEM}" fill="${C.ink}"/><rect x="16.5" y="8" width="1.9" height="8" rx="0.3" fill="${C.ink}"/></g>` +
  `<text x="${x + 42}" y="58" font-size="33" font-weight="700" fill="${C.ink}" letter-spacing="-0.6">elgringo</text>`;
// The Mac's helper registers its buttons with the Worker; the device sends taps straight to it.
// A home-screen grid: 10 across, 4 down; each cell is one tap target (an icon with its label below).
export const LAUNCH = { x: RAIL_W + 44, y: 88, w: W - RAIL_W - 88, h: 476, cols: 10, rows: 4, icon: 74 };
export const LAUNCH_MAX = LAUNCH.cols * LAUNCH.rows;
export function launchTiles(n) {
  const L = LAUNCH, w = L.w / L.cols, h = L.h / L.rows;
  return Array.from({ length: Math.min(n, LAUNCH_MAX) }, (_, i) => ({
    x: Math.round(L.x + (i % L.cols) * w), y: Math.round(L.y + Math.floor(i / L.cols) * h), w: Math.round(w), h: Math.round(h),
  }));
}
// Line icons for launch tiles (100 x 100 box).
const LAUNCH_ICONS = {
  app: `<rect x="20" y="20" width="60" height="60" rx="14"/>`,
  folder: `<path d="M14 30 a6 6 0 0 1 6 -6 h20 l8 9 h32 a6 6 0 0 1 6 6 v35 a6 6 0 0 1 -6 6 h-60 a6 6 0 0 1 -6 -6 Z"/>`,
  link: `<path d="M44 56 a14 14 0 0 0 20 0 l12 -12 a14 14 0 0 0 -20 -20 l-6 6"/><path d="M56 44 a14 14 0 0 0 -20 0 l-12 12 a14 14 0 0 0 20 20 l6 -6"/>`,
  terminal: `<rect x="12" y="20" width="76" height="60" rx="8"/><path d="M28 40 l12 10 l-12 10"/><line x1="48" y1="62" x2="68" y2="62"/>`,
  moon: `<path d="M62 18 a32 32 0 1 0 20 50 a26 26 0 1 1 -20 -50 Z"/>`,
  mic: `<rect x="38" y="14" width="24" height="44" rx="12"/><path d="M26 48 a24 24 0 0 0 48 0"/><line x1="50" y1="72" x2="50" y2="86"/>`,
  lock: `<rect x="24" y="44" width="52" height="40" rx="8"/><path d="M34 44 v-10 a16 16 0 0 1 32 0 v10"/>`,
  power: `<path d="M34 28 a30 30 0 1 0 32 0"/><line x1="50" y1="14" x2="50" y2="48"/>`,
  bolt: `<path d="M56 12 L26 56 h22 l-6 32 l32 -46 h-22 Z"/>`,
  play: `<path d="M34 22 L78 50 L34 78 Z"/>`,
  home: `<path d="M16 48 L50 20 L84 48"/><path d="M26 42 v38 h48 v-38"/>`,
  star: `<path d="M50 14 l11 23 l25 3 l-18 17 l5 25 l-23 -12 l-23 12 l5 -25 l-18 -17 l25 -3 Z"/>`,
  mail: `<rect x="14" y="24" width="72" height="52" rx="8"/><path d="M16 28 l34 26 l34 -26"/>`,
  code: `<path d="M36 30 l-20 20 l20 20"/><path d="M64 30 l20 20 l-20 20"/>`,
  camera: `<rect x="12" y="30" width="76" height="50" rx="8"/><circle cx="50" cy="55" r="14"/><path d="M36 30 l6 -10 h16 l6 10"/>`,
  grid: `${[22, 50, 78].flatMap((y) => [22, 50, 78].map((x) => `<circle cx="${x}" cy="${y}" r="7" fill="#fff" stroke="none"/>`)).join("")}`,
  timer: `<circle cx="50" cy="56" r="30"/><path d="M50 56 V38"/><line x1="42" y1="14" x2="58" y2="14"/><line x1="50" y1="14" x2="50" y2="26"/><line x1="76" y1="28" x2="82" y2="22"/>`,
  sparkle: `<path d="M50 12 C53 38 62 47 88 50 C62 53 53 62 50 88 C47 62 38 53 12 50 C38 47 47 38 50 12 Z"/>`,
  minimize: `<rect x="16" y="12" width="68" height="44" rx="7"/><line x1="16" y1="24" x2="84" y2="24"/><path d="M50 62 V80"/><path d="M40 71 L50 81 L60 71"/><line x1="24" y1="89" x2="76" y2="89"/>`,
};
export const LAUNCH_ICON_IDS = Object.keys(LAUNCH_ICONS);
// iOS-style default colors per icon (a button's "color" overrides): [top, bottom] of the gradient.
const LAUNCH_COLORS = {
  app: ["#8e9bb3", "#5f6b82"], folder: ["#5ac8fa", "#1a8fe3"], link: ["#4cd9c0", "#11a58c"], terminal: ["#4a4f5c", "#22252d"],
  moon: ["#8f7cff", "#5a43e0"], mic: ["#ff6b6b", "#e0313d"], lock: ["#9aa3b5", "#646d80"], power: ["#ff7a59", "#e8452c"],
  bolt: ["#ffd35a", "#f5a300"], play: ["#5fe38a", "#20b455"], home: ["#ffb057", "#f2811d"], star: ["#ffd84d", "#f2b400"],
  mail: ["#5aa9ff", "#1f6fe8"], code: ["#c07bff", "#8a3ee8"], camera: ["#a2a9b8", "#6b7385"], sparkle: ["#ef9a78", "#cf6a45"], grid: ["#ff7eb3", "#7a5cff"], timer: ["#6ee0ff", "#2b7cff"],
  minimize: ["#7fe0d0", "#2a9d8f"],
};
const shade = (hex, f) => "#" + [1, 3, 5].map((i) => Math.round(Math.max(0, Math.min(255, parseInt(hex.slice(i, i + 2), 16) * f))).toString(16).padStart(2, "0")).join("");
export function launchIcon(b, x, y, s, dim) {
  if (b.logoHref) {  // a real logo: macOS icons carry their own shape and margin; web icons get one
    const fx = C.logoFx || "", id = `lc${b.id.replace(/[^a-z0-9]/gi, "")}`;
    if (b.logoKind === "pad") {  // a transparent logo, inset on a white rounded square
      const p = s * 0.16;
      return `<g opacity="${dim ? 0.4 : 1}">${rrect(x, y, s, s, s * 0.225, `fill="#ffffff"`)}
        <image x="${x + p}" y="${y + p}" width="${s - 2 * p}" height="${s - 2 * p}" preserveAspectRatio="xMidYMid meet" href="${b.logoHref}" ${fx}/></g>`;
    }
    if (b.logoKind !== "web") {  // a macOS app icon's shape fills ~80% of its canvas; folders and files more
      const k = s * (b.logoKind === "file" ? 1.1 : 1.24), o = (k - s) / 2;
      return `<image x="${x - o}" y="${y - o}" width="${k}" height="${k}" href="${b.logoHref}" opacity="${dim ? 0.4 : 1}" ${fx}/>`;
    }
    return `<clipPath id="${id}">${rrect(x, y, s, s, s * 0.225, "")}</clipPath>
      <g opacity="${dim ? 0.4 : 1}">${rrect(x, y, s, s, s * 0.225, `fill="#ffffff"`)}
      <image x="${x}" y="${y}" width="${s}" height="${s}" preserveAspectRatio="xMidYMid meet" clip-path="url(#${id})" href="${b.logoHref}" ${fx}/></g>`;
  }
  const [c1, c2] = /^#[0-9a-f]{6}$/i.test(b.color || "") ? [shade(b.color, 1.18), shade(b.color, 0.82)] : LAUNCH_COLORS[b.icon] || LAUNCH_COLORS.app;
  const id = `lg${b.id.replace(/[^a-z0-9]/gi, "")}`, g = s * 0.58, o = (s - g) / 2;
  const art = C.art?.(b.icon, x, y, s);
  if (art) return `<g opacity="${dim ? 0.4 : 1}">${art}</g>`;
  if (C.tile) return `<g opacity="${dim ? 0.4 : 1}">${C.tile(x, y, s)}<g transform="translate(${x + o} ${y + o}) scale(${g / 100})" fill="none" stroke="${C.accent}" stroke-width="6" stroke-linecap="round" stroke-linejoin="round">${(LAUNCH_ICONS[b.icon] || LAUNCH_ICONS.app).replace(/#fff\b/g, C.accent)}</g></g>`;  // a look's own tiles
  return `<defs><linearGradient id="${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${c1}"/><stop offset="1" stop-color="${c2}"/></linearGradient></defs>
    <g opacity="${dim ? 0.4 : 1}">${rrect(x, y, s, s, s * 0.225, `fill="url(#${id})"`)}
    <g transform="translate(${x + o} ${y + o}) scale(${g / 100})" fill="none" stroke="#ffffff" stroke-width="8" stroke-linecap="round" stroke-linejoin="round">${LAUNCH_ICONS[b.icon] || LAUNCH_ICONS.app}</g></g>`;
}
function pageLaunch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) {
    const cx = LAUNCH.x + LAUNCH.w / 2;
    return `<g>${navIcon("launch", cx - 60, 170, 120, C.faint)}
      <text x="${cx}" y="350" text-anchor="middle" font-size="34" font-weight="800" fill="${C.ink}">No launch pad yet</text>
      <text x="${cx}" y="395" text-anchor="middle" font-size="22" fill="${C.sub}">Install the helper on the Mac: launchpad/install.sh</text></g>`;
  }
  const L = LAUNCH, off = !lp.online;
  return launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - L.icon) / 2, iy = t.y + 6;
    return `${launchIcon(b, ix, iy, L.icon, off)}
      <text x="${t.x + t.w / 2}" y="${iy + L.icon + 24}" text-anchor="middle" font-size="16" font-weight="600" fill="${off ? C.faint : C.ink}">${esc(fit(b.label || b.id, 16, t.w + 6))}</text>`;
  }).join("");
}

// ---- settings
// Display: the looks on the left, each with a small picture of its Weather page, and on the right
// the fonts, for the standard look. Taps send "set:skin=<id>" and "font=<id>" (settings the mirror
// keeps, see dash.c); a skin counts unless a font was picked after it.
export const LOOKS = [{ id: "standard", name: "Standard", note: "Any font" }, ...FONTS.filter((f) => f.skin).map((f) => ({ id: f.id, name: f.name, note: f.skin.note }))];
const TEXT_FONTS = FONTS.filter((f) => !f.skin);
const COLS = { y: 116, h: 364, looksX: RAIL_W + 44, looksW: 868, fontsX: W - 44 - 424, fontsW: 424 };
export function lookCards() {
  const gap = 10, rows = Math.ceil(LOOKS.length / 2), w = Math.floor((COLS.looksW - gap) / 2), h = Math.floor((COLS.h - gap * (rows - 1)) / rows);  // whole pixels: the mirror reads no others
  return LOOKS.map((look, i) => ({ look, x: COLS.looksX + (i % 2) * (w + gap), y: COLS.y + Math.floor(i / 2) * (h + gap), w, h }));
}
export function lookPic() {  // the small picture on a card
  const h = Math.min(75, Math.floor(lookCards()[0].h - 16));
  return { w: Math.round(h * W / H), h };
}
// The font list, drawn and scrolled by the mirror (client fonts_*) from /fonts.png: a row for
// each font, plain in the left half and picked in the right half.
export const FONTLIST = { x: COLS.fontsX + 10, y: COLS.y + 10, w: COLS.fontsW - 20, h: COLS.h - 20, rowh: 76, ids: TEXT_FONTS.map((f) => f.id) };
export function fontListSVG(font) {
  use(font);
  const L = FONTLIST, h = L.rowh * TEXT_FONTS.length;
  const row = (f, i, x, on) => {
    const y = i * L.rowh, look = on ? { fill: C.btnOn || C.accentDim, text: C.btnOnText || C.accent } : null;
    return `${on ? rrect(x + 1.5, y + 3, L.w - 19, L.rowh - 6, 14, `fill="${look.fill}" stroke="${C.accent}" stroke-width="2.5"`) : i ? `<rect x="${x + 16}" y="${y}" width="${L.w - 48}" height="1" fill="${C.cardEdge}"/>` : ""}
      <text x="${x + 18}" y="${y + 26}" font-family="${uiFont()}" font-size="16" fill="${on ? look.text : C.sub}">${esc(C.caps ? f.name.toUpperCase() : f.name)}</text>
      <text x="${x + 18}" y="${y + 58}" font-family="${fontStack(f.id)}" font-size="${Math.round(29 * (f.scale || 1))}" font-weight="700" fill="${on ? look.text : C.ink}">Monday 72\u00b0</text>
      ${on ? tick(x + L.w - 46, y + L.rowh / 2, look.text, look.fill) : ""}`;
  };
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${2 * L.w}" height="${h}"><rect width="100%" height="100%" fill="${C.card}"/>${TEXT_FONTS.map((f, i) => row(f, i, 0, false) + row(f, i, L.w, true)).join("")}</svg>`;
}
const tick = (cx, cy, col, ink) => `<circle cx="${cx}" cy="${cy}" r="12" fill="${col}"/><path d="M${cx - 6} ${cy} l4 4 l8 -9" fill="none" stroke="${ink}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>`;

function pageLooks(d) {
  const cur = skinOf(d.fontId) ? d.fontId : "standard", head = (x, t, more) => `<text x="${x}" y="102" font-size="21" font-weight="700" fill="${C.sub}" letter-spacing="1">${t}<tspan font-size="17" font-weight="400" fill="${C.faint}" letter-spacing="0" dx="12">${more}</tspan></text>`;
  const cards = lookCards().map(({ look, x, y, w, h }) => {
    const on = look.id === cur, { w: pw, h: ph } = lookPic(), tx = x + 12 + pw + 18, cy = y + h / 2;
    return `${rrect(x, y, w, h, 18, `fill="${on ? C.accentDim : C.card}" stroke="${on ? C.accent : C.cardEdge}" stroke-width="${on ? 3 : 1.5}"`)}
      <!--look ${look.id} ${x + 12} ${Math.round(cy - ph / 2)} ${pw} ${ph}-->
      <text x="${tx}" y="${cy + 2}" font-size="28" font-weight="700" fill="${on ? C.accent : C.ink}">${esc(look.name)}</text>
      <text x="${tx}" y="${cy + 27}" font-size="15" fill="${C.sub}">${esc(look.note)}</text>
      ${on ? tick(x + w - 19, y + 19, C.accent, C.bg0) : ""}`;
  }).join("");
  return `<g font-family="${uiFont()}">${head(COLS.looksX, "LOOK", "")}${head(COLS.fontsX, "FONT", cur === "standard" ? "" : "for the Standard look")}${cards}
    ${rrect(COLS.fontsX, COLS.y, COLS.fontsW, COLS.h, 18, `fill="${C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}${cur === "cyber" && LOOKS.length % 2 ? glitchRow(d) : ""}</g>` + brightnessRow(d.bright);
}
// How often the picture glitches, in the free place beside the last look: only in Cyberpunk, and drawn by
// the mirror (client glitch.c). "set:glitch=SEC", the average time between two.
export const GLITCH = [{ v: 0, name: "Off" }, { v: 300, name: "5 min" }, { v: 60, name: "1 min" }, { v: 15, name: "15 sec" }];
export function glitchButtons() {
  const last = lookCards().at(-1), x0 = COLS.looksX + Math.floor((COLS.looksW - 10) / 2) + 10 + 106, gap = 8, w = Math.floor((COLS.looksX + COLS.looksW - x0 - gap * (GLITCH.length - 1)) / GLITCH.length), h = 60;
  return GLITCH.map((b, i) => ({ ...b, x: x0 + i * (w + gap), y: Math.round(last.y + (last.h - h) / 2), w, h }));
}
function glitchRow(d) {
  const B = glitchButtons(), x = B[0].x - 100, cur = d.glitch ?? "60";
  return `<text x="${x}" y="${B[0].y + 27}" font-size="21" font-weight="700" fill="${C.sub}" letter-spacing="1">GLITCH</text><text x="${x}" y="${B[0].y + 48}" font-size="15" fill="${C.faint}">about every</text>` + B.map((b) => {
    const look = choice(String(b.v) === cur);
    return `${choiceBox(b, 16, look)}<text x="${b.x + b.w / 2}" y="${b.y + b.h / 2 + 7}" text-anchor="middle" font-size="20" font-weight="700" fill="${look.text}">${b.name}</text>`;
  }).join("");
}
// The small pictures: the Weather page in that look. The Worker has them ready made (d.lookPics,
// tools/look_pictures.mjs): seven more pages to draw is too much for one request. Without them the
// real page goes in, last, so that the page around it can't change it (capitals, font size).
function lookPictures(svg, d) {
  return svg.replace(/<!--look (\w+) (\d+) (\d+) (\d+) (\d+)-->/g, (_, id, x, y, w, h) => {
    const clip = `<clipPath id="look-${id}"><rect x="${x}" y="${y}" width="${w}" height="${h}" rx="10"/></clipPath>`;
    if (d.lookPics?.[id]) return `<!--art ${x} ${y} ${w} ${h}-->${clip}<image x="${x}" y="${y}" width="${w}" height="${h}" clip-path="url(#look-${id})" href="${d.lookPics[id]}"/>`;
    const pic = renderSVG({ ...d, np: null }, { page: "weather", font: id === "standard" ? d.baseFont : id });
    return `${clip}<g clip-path="url(#look-${id})">${pic
      .replace(/ id="/g, ` id="${id}-`).replace(/url\(#/g, `url(#${id}-`).replace(/href="#/g, `href="#${id}-`)
      .replace(/^<svg ([^>]*?)width="\d+" height="\d+"/, `<svg $1x="${x}" y="${y}" width="${w}" height="${h}"`)}</g>`;
  });
}

// Before v10 the page was a grid of font cards ("set:font=<id>").
export function settingsCards() {
  const x0 = RAIL_W + 44, y0 = 92, gap = 16, cols = 5, w = (W - x0 - 44 - gap * (cols - 1)) / cols, h = 118;
  return TEXT_FONTS.map((f, i) => ({ font: f, x: Math.round(x0 + (i % cols) * (w + gap)), y: y0 + Math.floor(i / cols) * (h + gap), w: Math.round(w), h }));
}
function pageSettings(d) {
  if (d.looksTab) return pageLooks(d);
  const cur = fontById(d.fontId).id;
  return settingsCards().map(({ font, x, y, w, h }) => {
    const on = font.id === cur, k = font.scale || 1, fs = (n) => Math.round(n * k);
    return `<g font-family="${fontStack(font.id)}">
      ${rrect(x, y, w, h, 18, `fill="${on ? C.accentDim : C.card}" stroke="${on ? C.accent : C.cardEdge}" stroke-width="${on ? 3 : 1.5}"`)}
      <clipPath id="sc${font.id}">${rrect(x, y, w, h, 18, "")}</clipPath>
      <g clip-path="url(#sc${font.id})">
        <text x="${x + 20}" y="${y + 58}" font-size="${fs(50)}" font-weight="800" fill="${C.ink}">${esc(d.time.hhmm)}<tspan font-size="${fs(22)}" fill="${C.sub}" dx="6">${esc(d.time.ampm)}</tspan></text>
        <text x="${x + 21}" y="${y + 88}" font-size="${fs(font.name.length > 14 ? 17 : 20)}" font-weight="700" fill="${on ? C.accent : C.sub}">${esc(font.name)}</text>
        <text x="${x + 21}" y="${y + 108}" font-size="${fs(15)}" fill="${C.faint}">${d.current.temp}° ${esc(wmo(d.current.code)[0])}</text>
      </g>
      ${on ? `<circle cx="${x + w - 24}" cy="${y + 24}" r="12" fill="${C.accent}"/><path d="M${x + w - 30} ${y + 24} l4 4 l8 -9" fill="none" stroke="${C.bg0}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>` : ""}
    </g>`;
  }).join("") + brightnessRow(d.bright);
}

// Screen brightness, set on the mirror (backlight; "Night" also darkens the picture).
// Tapping one sends "set:bright=<pct>"; the device maps pct to the panel (see dash.c backlight()).
export const BRIGHT = [{ pct: 0, name: "Night" }, { pct: 20, name: "Dim" }, { pct: 45, name: "Medium" }, { pct: 70, name: "Bright" }, { pct: 100, name: "Full" }];
export function brightButtons() {
  const x0 = RAIL_W + 44 + 150, y = 496, gap = 12, w = (W - 44 - x0 - gap * (BRIGHT.length - 1)) / BRIGHT.length, h = 60;
  return BRIGHT.map((b, i) => ({ ...b, x: Math.round(x0 + i * (w + gap)), y, w: Math.round(w), h }));
}
const uiFont = () => fontStack(C === BASE ? "inter" : FONTS.find((f) => f.skin?.palette === C).id);
function brightnessRow(cur) {
  const sun = (cx, cy, r, col) => `<circle cx="${cx}" cy="${cy}" r="${r}" fill="${col}"/>` + Array.from({ length: 8 }, (_, i) => {
    const a = (i * Math.PI) / 4, c = Math.cos(a), s = Math.sin(a);
    return `<line x1="${(cx + c * (r + 3)).toFixed(1)}" y1="${(cy + s * (r + 3)).toFixed(1)}" x2="${(cx + c * (r + 3 + r * 0.7)).toFixed(1)}" y2="${(cy + s * (r + 3 + r * 0.7)).toFixed(1)}" stroke="${col}" stroke-width="2" stroke-linecap="round"/>`;
  }).join("");
  const moon = (cx, cy, col) => `<path d="M${cx + 5} ${cy - 10} a10 10 0 1 0 6 16 a8 8 0 1 1 -6 -16 Z" fill="${col}"/>`;
  return `<g font-family="${uiFont()}">
    <text x="${RAIL_W + 44}" y="533" font-size="21" font-weight="700" fill="${C.sub}" letter-spacing="1">SCREEN</text>
    ${brightButtons().map((b, i) => {
      const on = String(b.pct) === String(cur), look = choice(on), col = look.text, cy = b.y + b.h / 2;
      return `${choiceBox(b, 16, look)}
        ${b.pct === 0 ? moon(b.x + 34, cy, col) : sun(b.x + 34, cy, 3 + i * 1.4, col)}
        <text x="${b.x + 62}" y="${cy + 7}" font-size="20" font-weight="700" fill="${col}">${b.name}</text>`;
    }).join("")}</g>`;
}
// Settings tabs, drawn in the header row: Display (fonts, screen), Logs, and Wi-Fi (drawn by
// the device itself; only clients that send wifi=1 have it).
const TABS = [{ id: "settings", label: "Display" }, { id: "logs", label: "Logs" }, { id: "wifi", label: "Wi-Fi" }, { id: "games", label: "Games" }, { id: "photos", label: "Photos" }];
export function settingsTabs() {
  return TABS.map((t, i) => ({ ...t, x: RAIL_W + 44 + i * 146, y: 22, w: 134, h: 46 }));
}
function tabsSVG(active, d) {
  const tabs = settingsTabs().filter((t) => (t.id !== "wifi" || d.wifiTab || active === "wifi") && (t.id !== "games" || d.gamesTab || active === "games") && (t.id !== "photos" || d.photosTab || active === "photos"));
  const own = Object.values(FONTS).find((f) => f.skin?.palette === C);
  if (own) return own.skin.tabs(tabs, active);
  return `<g font-family="${uiFont()}">${tabs.map((t) => {
    const on = t.id === active;
    return `${rrect(t.x, t.y, t.w, t.h, 23, `fill="${on ? C.accentDim : "none"}" stroke="${on ? C.accent : C.cardEdge}" stroke-width="${on ? 2.5 : 1.5}"`)}
      <text x="${t.x + t.w / 2}" y="${t.y + 30}" text-anchor="middle" font-size="19" font-weight="700" fill="${on ? C.accent : C.sub}" letter-spacing="1">${t.label.toUpperCase()}</text>`;
  }).join("")}</g>`;
}

// The log box. Clients that scroll (v11+, "&lines=1") draw the lines themselves from a
// glyph sheet of JetBrains Mono (one cell per character: 15 px text is exactly 9 px wide)
// and /logs.txt; older ones get the lines drawn into the page.
export const LOGBOX = { x: RAIL_W + 44, y: 246, w: W - 44 - (RAIL_W + 44), h: H - 8 - 246, rowh: 19, cw: 9, ch: 19, base: 14, timeCols: 13 };
export const GLYPHS = Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)).join("") + "\u2026";  // index 95: ellipsis (sent as 0x7f)
export const logBox = (font) => (use(font), { ...LOGBOX, ...C.log });  // a look can have its own letters for the log
export function glyphSheetSVG(font) {
  const L = logBox(font);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${GLYPHS.length * L.cw}" height="${L.ch}"><rect width="100%" height="100%" fill="#000"/>
    <g font-family="${L.face ? `'${L.face}'` : fontStack("mono")}" font-size="${L.size || 15}" fill="#fff">${[...GLYPHS].map((c, i) => (c === " " ? "" : `<text x="${i * L.cw}" y="${L.base}">${esc(c)}</text>`)).join("")}</g></svg>`;
}
export const LOG_COLORS = (font) => (use(font), [C.ink, C.logBad || LOG_DOT.bad, C.accent, C.faint, C.cardEdge]);  // ink, bad, info, time, scrollbar
// /logs.txt lines: "K TEXT", TEXT = time (timeCols wide) + message, printable ASCII, cut to fit.
export function logLinesTxt(logs, font) {
  const L = logBox(font), cols = Math.floor((L.w - 14) / L.cw);
  const kinds = { "": 0, bad: 1, info: 2 };
  return logs.lines.map((l) => {
    let t = (l.time.padStart(11) + "  " + l.text).replace(/[^\x20-\x7e]/g, "?");
    if (t.length > cols) t = t.slice(0, cols - 1) + "\x7f";
    return `${kinds[l.kind] ?? 0} ${t}`;
  }).join("\n");
}

// Logs: connection lights, then the mirror's log, newest first (see buildLogs in data.mjs).
const clip = (t, max) => (t.length > max ? t.slice(0, max - 1) + "\u2026" : t);  // monospace: 0.6 em a character
const LOG_DOT = { ok: "#4cd97b", warn: "#ffc83d", bad: "#ff5a5a", off: "#5d6a80" };
function pageLogs(d) {
  const g = d.logs || { status: [], lines: [], device: "No log data." };
  const x0 = RAIL_W + 44, wAll = W - 44 - x0, gap = 12, per = 4, cw = (wAll - gap * (per - 1)) / per, ch = 56;
  const chips = g.status.map((c, i) => {
    const x = x0 + (i % per) * (cw + gap), y = 84 + Math.floor(i / per) * (ch + 10);
    return `${rrect(x, y, cw, ch, 14, `fill="${C.card}" stroke="${c.state === "bad" ? LOG_DOT.bad : C.cardEdge}" stroke-width="${c.state === "bad" ? 2 : 1.5}"`)}
      <circle cx="${x + 24}" cy="${y + ch / 2}" r="8" fill="${LOG_DOT[c.state] || LOG_DOT.off}"/>
      <text x="${x + 44}" y="${y + 24}" font-size="18" font-weight="700" fill="${C.ink}">${esc(fit(c.name, 18, cw - 60))}</text>
      <text x="${x + 44}" y="${y + 45}" font-size="15" fill="${C.sub}">${esc(fit(c.detail, 15, cw - 56))}</text>`;
  }).join("");
  const rowsY = 84 + 2 * (ch + 10);  // two rows of lights, always: LOGBOX starts below
  const L = { ...LOGBOX, ...C.log }, face = L.face ? ` font-family="'${L.face}'"` : "", fs = L.size || 15, lh = L.rowh, top = L.y + L.base, n = g.clientDraws ? 0 : Math.max(0, Math.floor((L.y + L.h - top) / lh) + 1);
  const col = { bad: C.logBad || LOG_DOT.bad, info: C.accent, "": C.ink };
  const lines = g.lines.slice(0, n).map((l, i) => {
    const y = top + i * lh;
    return `<text x="${x0}" y="${y}" font-size="${fs}"${face} fill="${C.faint}" xml:space="preserve">${esc(l.time.padStart(11))}</text>
      <text x="${x0 + L.cw * L.timeCols}" y="${y}" font-size="${fs}"${face} fill="${col[l.kind] || C.ink}">${esc(clip(l.text, Math.floor((wAll - 14 - L.cw * L.timeCols) / L.cw)))}</text>`;
  }).join("");
  return `<g font-family="${uiFont()}">${chips}
    <text x="${x0}" y="${rowsY + 18}" font-size="16" fill="${C.faint}">${esc([g.device, g.touches ? `${g.touches} touches hidden` : "", "newest first"].filter(Boolean).join("  ·  "))}</text></g>
    <g font-family="${fontStack("mono")}">${g.clientDraws ? "" : lines || `<text x="${x0}" y="${top}" font-size="16" fill="${C.faint}">Nothing logged yet.</text>`}</g>`;
}

export const SETTINGS = { id: "settings", label: "Settings", render: (d) => tabsSVG("settings", d) + pageSettings(d), noScale: true, header: () => ({ left: "", right: "" }) };
export const LOGS = { id: "logs", label: "Logs", render: (d) => tabsSVG("logs", d) + pageLogs(d), noScale: true, header: () => ({ left: "", right: "" }) };
// Wi-Fi: only the rail and tabs; the device draws the networks and keyboard over it.
const pageWifi = (d) => (d.wifiTab ? "" : `<text x="${RAIL_W + 44}" y="140" font-family="${uiFont()}" font-size="22" fill="${C.sub}">Wi-Fi setup needs newer mirror firmware.</text>`);
export const WIFI = { id: "wifi", label: "Wi-Fi", render: (d) => tabsSVG("wifi", d) + pageWifi(d), noScale: true, header: () => ({ left: "", right: "" }) };
// Games: each card starts SD dash/games/ID.sh on the mirror (client run_game, v8 layout).
export const GAMES = [
  { id: "doom", title: "DOOM", sub: "Knee-Deep in the Dead", note: "Shareware episode 1, 9 levels", color: "#e2452c" },
  { id: "wolf", title: "WOLF 3D", sub: "Escape from Wolfenstein", note: "Shareware episode 1, 10 levels", color: "#c9a227" },
  { id: "duke", title: "DUKE", sub: "Duke Nukem: Shrapnel City", note: "1991 shareware episode, in DOSBox", color: "#3fb6e8" },
  { id: "quake2", title: "QUAKE II", sub: "Unit 1: Outer Base", note: "Demo, 3 levels, software renderer", color: "#9fbf3b" },
  { id: "solitaire", title: "SOLITAIRE", sub: "Klondike", note: "Draw 1 or 3, drag or tap", color: "#35c28b" },
  { id: "skifree", title: "SKIFREE", sub: "Chris Pirih, 1991", note: "Stick steers, up brakes. Mind the yeti", color: "#e9eef7" },
  { id: "ti84", title: "TI-84 PLUS", sub: "Graphing calculator", note: "Turn the mirror clockwise, cable down", color: "#70bef5" },
  { id: "lightsout", title: "LIGHTS OUT", sub: "50 levels and random", note: "Turn every light off", color: "#ff7a4d" },
  { id: "hexa", title: "HEXA STACK", sub: "Sort the colors", note: "Ten of a color leave the board", color: "#b98cff" },
  { id: "wordsearch", title: "WORD SEARCH", sub: "30 puzzles", note: "Drag across a word", color: "#ffd166" },
  { id: "scorch", title: "SCORCHED", sub: "Scorched Earth 1.5", note: "The Mother of All Games, 1995", color: "#ff9a3c" },
  { id: "descent2", title: "DESCENT II", sub: "Interactive Demo", note: "Stick turns, THRUST flies, 1995", color: "#e8503a" },
];
export function gameCards() {
  const w = Math.floor((W - RAIL_W - 88 - 48) / 3);  // three columns, four rows (12 games); whole pixels, the client reads %d
  return GAMES.map((g, i) => ({ ...g, x: RAIL_W + 44 + (i % 3) * (w + 24), y: 88 + Math.floor(i / 3) * 112, w, h: 102 }));
}
function pageGames(d) {
  if (!d.gamesTab) return `<text x="${RAIL_W + 44}" y="140" font-family="${uiFont()}" font-size="22" fill="${C.sub}">Games need newer mirror firmware.</text>`;
  const cards = gameCards().map((g) => {
    const px = g.x + g.w - 46, py = g.y + 40;  // the play button, top right
    return `${rrect(g.x, g.y, g.w, g.h, 22, `fill="${C.card}" stroke="${C.cardEdge}" stroke-width="2"`)}
    <text x="${g.x + 26}" y="${g.y + 42}" font-size="34" font-weight="800" fill="${g.color}" letter-spacing="1">${esc(g.title)}</text>
    <text x="${g.x + 28}" y="${g.y + 68}" font-size="19" font-weight="700" fill="${C.ink}">${esc(g.sub)}</text>
    <text x="${g.x + 28}" y="${g.y + 90}" font-size="16" fill="${C.sub}">${esc(g.note)}</text>
    <circle cx="${px}" cy="${py}" r="24" fill="${C.accentDim}" stroke="${C.accent}" stroke-width="2"/>
    <path d="M${px - 6} ${py - 11} l18 11 l-18 11 z" fill="${C.accent}"/>`;
  }).join("");
  return `<g font-family="${uiFont()}">${cards}
    <text x="${RAIL_W + 44}" y="${H - 40}" font-size="18" fill="${C.sub}">Action games: left side moves and turns (TURN \u2212 / + sets the speed), right side fires, uses, jumps. EXIT returns here. No sound.</text>
    <text x="${RAIL_W + 44}" y="${H - 16}" font-size="16" fill="${C.faint}">Game files live on the SD card in dash/games.</text></g>`;
}
export const GAMES_PAGE = { id: "games", label: "Games", render: (d) => tabsSVG("games", d) + pageGames(d), noScale: true, header: () => ({ left: "", right: "" }) };

// Photos: the screensaver (client saver.c), a slideshow of the pictures in SD dash/photos.
// "set:saver=MIN" and "set:slide=SEC" are client settings; "saver:start" runs it at once.
export const SAVER = [{ v: 0, name: "Off" }, { v: 2, name: "2 min" }, { v: 5, name: "5 min" }, { v: 15, name: "15 min" }];
export const SLIDE = [{ v: 5, name: "5 sec" }, { v: 10, name: "10 sec" }, { v: 15, name: "15 sec" }, { v: 30, name: "30 sec" }, { v: 60, name: "1 min" }, { v: 300, name: "5 min" }];
function buttonRow(list, y) {
  const x0 = RAIL_W + 44, gap = 16, w = Math.floor((W - 44 - x0 - gap * (list.length - 1)) / list.length);
  return list.map((b, i) => ({ ...b, x: x0 + i * (w + gap), y, w, h: 84 }));
}
export const saverButtons = () => buttonRow(SAVER, 138);
export const slideButtons = () => buttonRow(SLIDE, 296);
export const SAVER_START = { x: RAIL_W + 44, y: 418, w: 280, h: 76 };
function pagePhotos(d) {
  const x0 = RAIL_W + 44;
  if (!d.photosTab) return `<text x="${x0}" y="140" font-family="${uiFont()}" font-size="22" fill="${C.sub}">The photo screensaver needs newer mirror firmware.</text>`;
  const S = SAVER_START, cy = S.y + S.h / 2;
  const row = (title, buttons, cur, dflt) => {
    const sel = buttons.some((b) => String(b.v) === cur) ? cur : dflt;
    return `<text x="${x0}" y="${buttons[0].y - 18}" font-size="23" font-weight="700" fill="${C.ink}">${title}</text>` + buttons.map((b) => {
      const on = String(b.v) === sel;
      const look = choice(on, C.ink);
      return `${choiceBox(b, 20, look)}
      <text x="${b.x + b.w / 2}" y="${b.y + b.h / 2 + 11}" text-anchor="middle" font-size="30" font-weight="700" fill="${look.text}">${b.name}</text>`;
    }).join("");
  };
  return `<g font-family="${uiFont()}">
    ${row("Start the photo slideshow after this long without a touch", saverButtons(), d.saver, "5")}
    ${row("Show each set of photos for", slideButtons(), d.slide, "15")}
    ${rrect(S.x, S.y, S.w, S.h, S.h / 2, `fill="${C.accentDim}" stroke="${C.accent}" stroke-width="2"`)}
    <path d="M${S.x + 46} ${cy - 14} l24 14 l-24 14 z" fill="${C.accent}"/>
    <text x="${S.x + 92}" y="${cy + 10}" font-size="28" font-weight="700" fill="${C.ink}">Start now</text>
    <text x="${x0}" y="540" font-size="20" fill="${C.sub}">Touch the screen to come back; that touch does nothing else.</text>
    <text x="${x0}" y="570" font-size="18" fill="${C.faint}">The Mac copies the album to the SD card (dash/photos) and checks it for changes once a day.</text></g>`;
}
export const PHOTOS_PAGE = { id: "photos", label: "Photos", render: (d) => tabsSVG("photos", d) + pagePhotos(d), noScale: true, header: () => ({ left: "", right: "" }) };
export const ALL_PAGES = () => [...PAGES, SETTINGS, LOGS, WIFI, GAMES_PAGE, PHOTOS_PAGE];

// Top-right cog that opens Settings (tap target in tapTargets).
const COG = { cx: W - 40, cy: 42, r: 17 };
function cog(on) {
  const { cx, cy, r } = COG, col = on ? C.accent : C.faint;
  const teeth = Array.from({ length: 8 }, (_, i) => {
    const a = (i * Math.PI) / 4, c = Math.cos(a), s = Math.sin(a);
    return `<line x1="${(cx + c * r * 0.62).toFixed(1)}" y1="${(cy + s * r * 0.62).toFixed(1)}" x2="${(cx + c * r).toFixed(1)}" y2="${(cy + s * r).toFixed(1)}" stroke="${col}" stroke-width="${(r * 0.34).toFixed(1)}"/>`;
  }).join("");
  return `<g>${teeth}<circle cx="${cx}" cy="${cy}" r="${(r * 0.62).toFixed(1)}" fill="none" stroke="${col}" stroke-width="${(r * 0.3).toFixed(1)}"/></g>`;
}

export const LEVEL = { ok: "#4cd97b", warn: "#ffc83d", bad: "#ff5a5a" };
export const level = (pct) => (pct >= 85 ? LEVEL.bad : pct >= 60 ? LEVEL.warn : LEVEL.ok);
export const ago = (s) => (s < 60 ? `${s}s ago` : s < 3600 ? `${Math.round(s / 60)}m ago` : `${Math.round(s / 3600)}h ago`);
export const STALE_S = 15 * 60;

function ring(cx, cy, r, sw, w, label, resetSize = 22) {
  if (!w) {
    return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${C.cardEdge}" stroke-width="${sw}"/>
      <text x="${cx}" y="${cy + 18}" text-anchor="middle" font-size="56" font-weight="800" fill="${C.faint}">\u2014</text>
      <text x="${cx}" y="${cy + r + sw + 44}" text-anchor="middle" font-size="22" font-weight="700" fill="${C.sub}" letter-spacing="1">${esc(label)}</text>`;
  }
  const col = level(w.pct), len = 2 * Math.PI * r, p = Math.max(0, Math.min(100, w.pct)) / 100;
  return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-opacity="0.2" stroke-width="${sw}"/>
    ${p > 0 ? `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-width="${sw}" stroke-linecap="round" stroke-dasharray="${(len * p).toFixed(1)} ${len.toFixed(1)}" transform="rotate(-90 ${cx} ${cy})"/>` : ""}
    <text x="${cx}" y="${cy + 30}" text-anchor="middle" font-size="96" font-weight="800" fill="${C.ink}">${Math.round(w.pct)}<tspan font-size="44" fill="${C.sub}">%</tspan></text>
    <text x="${cx}" y="${cy + r + sw + 44}" text-anchor="middle" font-size="22" font-weight="700" fill="${C.sub}" letter-spacing="1">${esc(label)}</text>
    ${w.resetIn ? `<text x="${cx}" y="${cy + r + sw + 78}" text-anchor="middle" font-size="${resetSize}" fill="${C.faint}">resets in ${esc(w.resetIn)} \u00b7 ${esc(w.resetAt)}</text>` : ""}`;
}

function pageClaude(d, a) {
  const c = d.claude;
  if (!c) {
    const cx = a.x + a.w / 2;
    return `<text x="${cx}" y="290" text-anchor="middle" font-size="44" font-weight="700" fill="${C.sub}">No Claude usage data yet</text>
      <text x="${cx}" y="340" text-anchor="middle" font-size="24" fill="${C.faint}">The status line pushes to the relay every 30 s while Claude Code runs.</text>`;
  }
  const cy = 290, r = 140, sw = 28;
  const px = a.x + 930;
  const stale = c.age > STALE_S;
  return `
    ${ring(a.x + 250, cy, r, sw, c.five, "5-HOUR SESSION", d.fontId === "mono" ? 17 : 22)}
    ${ring(a.x + 640, cy, r, sw, c.week, "7-DAY WEEK", d.fontId === "mono" ? 17 : 22)}
    <text x="${px}" y="170" font-size="22" font-weight="700" fill="${C.sub}" letter-spacing="1">CONTEXT</text>
    <text x="${px}" y="262" font-size="96" font-weight="800" fill="${C.ink}">${c.ctx ? Math.round(c.ctx.pct) : "\u2014"}<tspan font-size="44" fill="${C.sub}">${c.ctx ? "%" : ""}</tspan></text>
    <text x="${px}" y="304" font-size="26" fill="${C.faint}">${c.ctx ? `${esc(c.ctx.used)} / ${esc(c.ctx.size)} tokens` : ""}</text>
    <text x="${px}" y="392" font-size="22" font-weight="700" fill="${C.sub}" letter-spacing="1">MODEL</text>
    <text x="${px}" y="438" font-size="40" font-weight="700" fill="${C.ink}">${esc(c.model || "\u2014")}</text>
    <text x="${px}" y="520" font-size="22" fill="${stale ? C.warm : C.faint}">${c.sample ? "sample data" : stale ? `stale \u00b7 last push ${ago(c.age)}` : `live \u00b7 ${ago(c.age)}`}</text>`;
}

export const PAGES = [
  { id: "weather", label: "Weather", nav: "weather", render: pageWeather },
  { id: "hourly", label: "Hourly", nav: "hourly", render: pageHourly },
  { id: "radar", label: "Radar", nav: "radar", render: pageRadar, header: () => ({ left: "", right: "" }) },
  { id: "space", label: "Space", nav: "space", render: pageSpace, header: () => ({ left: "", right: "" }) },
  { id: "clock", label: "Clock", nav: "clock", render: pageClock },
  { id: "launch", label: "Launch", nav: "launch", render: pageLaunch, header: (d) => ({ left: "", mark: "elgringo", right: !d.launch ? "" : d.launch.online ? `${d.launch.name} \u00b7 online` : `${d.np ? "" : `${d.launch.name} \u00b7 `}offline, seen ${ago(d.launch.age)}` }) },
  { id: "music", label: "Music", nav: "music", render: pageMusic, header: (d) => ({ left: "NOW PLAYING", right: d.music && d.music.device ? `on ${d.music.device}` : "" }) },
  { id: "claude", label: "Claude", nav: "claude", render: pageClaude, header: (d) => ({ left: "CLAUDE USAGE", right: d.claude && !d.claude.sample ? `updated ${ago(d.claude.age)}` : "" }) },
];

// ---- now-playing strip: a small Spotify player in the header gap of the everyday pages.
// Fixed boxes (the tap rows can't follow the font), sized for the widest header fonts;
// the text is clipped to the pill. Tapping the text opens the Music page.
export const STRIP_PAGES = ["weather", "hourly", "clock", "launch", "claude"];
export const STRIP = { x: (W - 570) / 2, y: 22, w: 570, h: 54 };  // centered on the whole screen, rail included
const STRIP_TX = STRIP.x + 168;
export function stripButtons() {
  const cy = STRIP.y + STRIP.h / 2;
  return [["prev", STRIP.x + 34, cy], ["toggle", STRIP.x + 84, cy], ["next", STRIP.x + 134, cy]];
}
// Tap rows: one per button and the text, on each strip page (rows "x y w h target page").
export function stripTargets() {
  const S = STRIP, y = S.y - 12, h = S.h + 24;
  return STRIP_PAGES.flatMap((pg) => [
    ...stripButtons().map(([act, cx]) => [cx - 25, y, 50, h, `act:${act}`, pg]),
    [STRIP_TX - 8, y, S.x + S.w - STRIP_TX + 8, h, "music", pg],
  ]);
}
function nowStrip(np) {
  const S = STRIP, cy = S.y + S.h / 2, tw = S.x + S.w - 18 - STRIP_TX;
  const glyph = (act, cx) => act === "toggle"
    ? `<circle cx="${cx}" cy="${cy}" r="19" fill="${C.accent}"/><g fill="${C.bg0}">${np.playing
        ? `<rect x="${cx - 7}" y="${cy - 9}" width="5" height="18" rx="1.5"/><rect x="${cx + 2}" y="${cy - 9}" width="5" height="18" rx="1.5"/>`
        : `<path d="M${cx - 5} ${cy - 10} L${cx + 10} ${cy} L${cx - 5} ${cy + 10} Z"/>`}</g>`
    : act === "next"
      ? `<g fill="${C.sub}"><path d="M${cx - 9} ${cy - 9} L${cx + 3} ${cy} L${cx - 9} ${cy + 9} Z"/><rect x="${cx + 4}" y="${cy - 9}" width="4" height="18" rx="1"/></g>`
      : `<g fill="${C.sub}"><path d="M${cx + 9} ${cy - 9} L${cx - 3} ${cy} L${cx + 9} ${cy + 9} Z"/><rect x="${cx - 8}" y="${cy - 9}" width="4" height="18" rx="1"/></g>`;
  const max = Math.floor(tw / (20 * 0.52)), track = fit(np.track, 20, tw);
  const room = max - track.length - 3, artist = np.artist && room >= 6 ? fit(np.artist, 20, room * 20 * 0.52) : "";
  return `<g>
    ${rrect(S.x, S.y, S.w, S.h, S.h / 2, `fill="${C.card}" fill-opacity="0.7" stroke="${C.cardEdge}" stroke-width="1.5"`)}
    ${stripButtons().map(([act, cx]) => glyph(act, cx)).join("")}
    <clipPath id="npclip"><rect x="${STRIP_TX}" y="${S.y}" width="${tw}" height="${S.h}"/></clipPath>
    <text x="${STRIP_TX}" y="${cy + 7}" font-size="20" clip-path="url(#npclip)"><tspan font-weight="600" fill="${C.ink}">${esc(track)}</tspan>${artist ? `<tspan fill="${C.sub}">  \u00b7  ${esc(artist)}</tspan>` : ""}</text>
  </g>`;
}

// Compact 5h/7d usage rings for the top of the rail, shown on every page.
function miniGauge(c, cy) {
  const one = (w, cx, tag) => {
    const r = 21, sw = 6, len = 2 * Math.PI * r;
    if (!w) return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${C.cardEdge}" stroke-width="${sw}"/>`;
    // Whole percents, like the label: a fraction-of-a-percent change shouldn't re-render every page.
    const col = c.age > STALE_S ? C.faint : level(w.pct), p = Math.max(0, Math.min(100, Math.round(w.pct))) / 100;
    return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-opacity="0.22" stroke-width="${sw}"/>
      ${p > 0 ? `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-width="${sw}" stroke-linecap="round" stroke-dasharray="${(len * p).toFixed(1)} ${len.toFixed(1)}" transform="rotate(-90 ${cx} ${cy})"/>` : ""}
      <text x="${cx}" y="${cy + 2}" text-anchor="middle" font-size="15" font-weight="700" fill="${C.ink}">${Math.round(w.pct)}</text>
      <text x="${cx}" y="${cy + 14}" text-anchor="middle" font-size="9" font-weight="700" fill="${C.faint}">${tag}</text>`;
  };
  return `<g data-page="claude" style="cursor:pointer">${one(c.five, RAIL_W / 2 - 32, "5H")}${one(c.week, RAIL_W / 2 + 32, "7D")}</g>`;
}

// The same two gauges as text, for the device's screensaver bars: "five PCT RRGGBB" / "week ...".
export function usageText(c) {
  use();
  const row = (id, w) => (w ? `${id} ${Math.max(0, Math.min(100, Math.round(w.pct)))} ${(c.age > STALE_S ? C.faint : level(w.pct)).slice(1)}\n` : "");
  return c ? row("five", c.five) + row("week", c.week) : "";
}

const railTop = () => (PAGES.length > 4 ? 76 : 96);
const railSlotH = () => Math.min(128, Math.floor((H - railTop() - 8) / PAGES.length));

// Touch regions for the device client, as text lines "x y w h pageId".
// The device reads this from the Worker (/layout.txt), so moving the rail never needs a reflash.
// "x y w h target [page]": target is a page id, or "set:key=value" (a client setting);
// rows with a page only count on that page. "list:toggle" flips the Music list (v4 clients).
// v2 adds the cog and the Settings page,
// which older clients (no per-page rows, no settings) don't get.
export function tapTargets(v = 1) {
  const top = railTop(), slotH = railSlotH();
  const rows = [[0, 0, RAIL_W, top, "claude"]];
  PAGES.forEach((p, i) => rows.push([0, top + i * slotH, RAIL_W, i === PAGES.length - 1 ? H - (top + i * slotH) : slotH, p.id]));
  if (v >= 3) {  // per-page refresh hints and Music controls ("act:" targets)
    rows.push(["!", "refresh", "music", v >= 4 ? 30 : 5]);  // v4 polls /music/list.txt instead
    musicButtons().forEach(([act, cx, cy, r]) => rows.push([cx - r - 8, cy - r - 8, 2 * r + 16, 2 * r + 16, `act:${act}`, "music"]));
  }
  if (v >= 2) {
    // v6: on Settings and Logs the cog closes them ("back": the page Settings was opened from).
    // v7: the Wi-Fi tab (the device draws that page).
    // v8: the Games tab and its cards ("game:ID", the device runs the game).
    // v9: the Photos tab (the screensaver) and "saver:start".
    // v10: Display has looks and a font list. v11: the glitch buttons.
    const sp = v >= 9 ? ["settings", "logs", "wifi", "games", "photos"] : v >= 8 ? ["settings", "logs", "wifi", "games"] : v >= 7 ? ["settings", "logs", "wifi"] : ["settings", "logs"];
    if (v >= 6) sp.forEach((on) => rows.push([W - 100, 0, 100, 100, "back", on]));
    rows.push([W - 100, 0, 100, 100, "settings"]);
    settingsTabs().filter((t) => sp.includes(t.id)).forEach((t) => sp.forEach((on) => rows.push([t.x, t.y, t.w, t.h, t.id, on])));
    if (v >= 3) rows.push(["!", "refresh", "logs", 10]);
    if (v >= 8) gameCards().forEach((g) => rows.push([g.x, g.y, g.w, g.h, `game:${g.id}`, "games"]));
    if (v >= 9) {
      saverButtons().forEach((b) => rows.push([b.x, b.y, b.w, b.h, `set:saver=${b.v}`, "photos"]));
      slideButtons().forEach((b) => rows.push([b.x, b.y, b.w, b.h, `set:slide=${b.v}`, "photos"]));
      rows.push([SAVER_START.x, SAVER_START.y, SAVER_START.w, SAVER_START.h, "saver:start", "photos"]);
    }
    if (v >= 10) {  // the looks, and the font list the client scrolls
      const L = FONTLIST;
      lookCards().forEach((c) => rows.push([c.x, c.y, c.w, c.h, `set:skin=${c.look.id}`, "settings"]));
      rows.push(["!", "fonts", L.x, L.y, L.w, L.h, L.rowh, ...L.ids]);
      if (v >= 11 && LOOKS.length % 2) glitchButtons().forEach((b) => rows.push([b.x, b.y, b.w, b.h, `set:glitch=${b.v}`, "settings"]));  // counts in Cyberpunk only
    } else settingsCards().forEach((c) => rows.push([c.x, c.y, c.w, c.h, `set:font=${c.font.id}`, "settings"]));
    if (v >= 4) {  // v4: brightness and the list header (older clients would take them for pages)
      brightButtons().forEach((b) => rows.push([b.x, b.y, b.w, b.h, `set:bright=${b.pct}`, "settings"]));
      const h = LIST.head;  // Music: the list header switches tracks <-> playlists
      rows.push([h.x, h.y, h.w, h.h, "list:toggle", "music"]);
    }
  }
  return rows.map((r) => r.join(" ")).join("\n") + "\n";
}

function rail(active, claude) {
  const top = railTop();
  const slotH = railSlotH();
  const iconS = Math.min(60, slotH - 52);
  const items = PAGES.map((p, i) => {
    const on = p.id === active;
    const y = top + i * slotH;
    const col = on ? C.accent : C.sub;
    if (slotH < 96) {  // many pages: icon and label side by side
      const cy = y + (slotH - 8) / 2;
      return `<g data-page="${p.id}" style="cursor:pointer">
        ${on ? rrect(14, y, RAIL_W - 28, slotH - 8, 18, `fill="${C.accentDim}"`) : ""}
        ${navIcon(p.nav, 28, cy - 17, 34, col)}
        <text x="74" y="${cy + 8}" font-size="22" font-weight="${on ? 700 : 600}" fill="${col}">${esc(p.label)}</text>
      </g>`;
    }
    return `<g data-page="${p.id}" style="cursor:pointer">
      ${on ? rrect(16, y, RAIL_W - 32, slotH - 12, 20, `fill="${C.accentDim}"`) : ""}
      ${navIcon(p.nav, RAIL_W / 2 - iconS / 2, y + 10, iconS, col)}
      <text x="${RAIL_W / 2}" y="${y + slotH - 22}" text-anchor="middle" font-size="${slotH < 120 ? 22 : 24}" font-weight="${on ? 700 : 600}" fill="${col}">${esc(p.label)}</text>
    </g>`;
  }).join("");
  return `<g>
    ${rrect(0, 0, RAIL_W, H, 0, `fill="${C.rail}"`)}
    <line x1="${RAIL_W}" y1="0" x2="${RAIL_W}" y2="${H}" stroke="${C.cardEdge}" stroke-width="2"/>
    ${claude ? miniGauge(claude, top / 2) : `<circle cx="${RAIL_W / 2}" cy="${top / 2}" r="7" fill="${C.accent}"/>`}
    ${items}</g>`;
}

export function renderSVG(d, opts = {}) {
  const svg = drawPage(d, opts);
  return opts.page === "settings" && d.looksTab ? lookPictures(svg, d) : svg;
}
function drawPage(d, opts) {
  use(opts.font);
  const pages = ALL_PAGES();
  const active = pages.some((p) => p.id === opts.page) ? opts.page : PAGES[0].id;
  const page = pages.find((p) => p.id === active);
  const a = { x: RAIL_W, y: 0, w: W - RAIL_W, h: H };
  const hdr = page.header ? page.header(d) : { left: d.place.toUpperCase(), right: `updated ${d.updated}` };
  const skin = skinOf(opts.font);
  if (skin) return `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}" font-family="${fontStack(opts.font)}">${skin.render(d, page, hdr, () => page.render(d, a))}</svg>`;
  const strip = !!d.np && STRIP_PAGES.includes(active);  // the right header text then stays right of the strip
  const k = fontById(opts.font).scale || 1;
  const sc = (svg) => (k === 1 ? svg : svg.replace(/font-size="([\d.]+)"/g, (_, n) => `font-size="${Math.round(n * k * 10) / 10}"`));
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}" font-family="${fontStack(opts.font)}">
  <defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${C.bg1}"/><stop offset="1" stop-color="${C.bg0}"/></linearGradient></defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>
  ${sc(`${hdr.mark === "elgringo" ? elgringo(a.x + 44, C) : `<text x="${a.x + 44}" y="58" font-size="25" font-weight="700" fill="${C.sub}" letter-spacing="2">${esc(hdr.left)}</text>`}
  ${strip ? `<clipPath id="hdrR"><rect x="${STRIP.x + STRIP.w + 12}" y="0" width="${W - 84 - STRIP.x - STRIP.w - 12}" height="90"/></clipPath>` : ""}
  <text x="${W - 84}" y="58" text-anchor="end" font-size="21" fill="${C.faint}"${strip ? ' clip-path="url(#hdrR)"' : ""}>${esc(hdr.right)}</text>`)}
  ${strip ? sc(nowStrip(d.np)) : ""}
  ${opts.cog === false ? "" : cog(active === "settings" || active === "logs")}
  ${page.noScale ? page.render(d, a) : sc(page.render(d, a))}
  ${sc(rail(active, d.claude))}
</svg>`;
}
