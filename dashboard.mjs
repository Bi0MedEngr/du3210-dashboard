export const W = 1600, H = 600;
export const RAIL_W = 200;
export const FONT = "'DejaVu Sans', Helvetica, Arial, sans-serif";
// Selectable fonts (Settings page); the first is the default. Files: fonts/<file>-{Regular,Bold}.ttf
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
];
export const fontById = (id) => FONTS.find((f) => f.id === id) || FONTS[0];
const fontStack = (id) => `'${fontById(id).family}', 'DejaVu Sans', sans-serif`;

const C = {
  bg0: "#0b1120", bg1: "#111c32", rail: "#0e1830", card: "#16233f", cardEdge: "#223150",
  ink: "#f2f6ff", sub: "#8aa0c6", faint: "#5a6f95",
  accent: "#4aa8ff", accentDim: "#1d3a63", warm: "#ffb24a", cool: "#6fe3c4",
};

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

const esc = (s) => String(s).replace(/[&<>]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" }[c]));
const rrect = (x, y, w, h, r, attrs) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ry="${r}" ${attrs}/>`;

function icon(key, x, y, s, warm = C.warm) {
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
    case "drizzle": return g(`${cloud()}${drops(C.accent, 2)}`);
    case "rain": return g(`${cloud()}${drops(C.accent, 3)}`);
    case "snow": return g(`${cloud()}${flakes("#dbe7ff")}`);
    case "storm": return g(`${cloud("#9fb0d0")}<path d="M52 70 l-12 18 h10 l-6 16 l20 -24 h-10 l8 -10 Z" fill="${C.warm}"/>`);
    default: return g(cloud());
  }
}

function navIcon(key, x, y, s, col) {
  const g = (inner) => `<g transform="translate(${x} ${y}) scale(${s / 100})" fill="none" stroke="${col}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round">${inner}</g>`;
  switch (key) {
    case "weather": return g(`<circle cx="38" cy="40" r="16"/><path d="M40 78 a16 16 0 0 1 2 -31 a21 21 0 0 1 40 -3 a14 14 0 0 1 1 34 Z"/>`);
    case "hourly": return g(`<line x1="20" y1="80" x2="20" y2="56"/><line x1="40" y1="80" x2="40" y2="40"/><line x1="60" y1="80" x2="60" y2="28"/><line x1="80" y1="80" x2="80" y2="50"/>`);
    case "clock": return g(`<circle cx="50" cy="50" r="34"/><path d="M50 30 v22 l14 10"/>`);
    case "claude": return g(`<path d="M16 70 A36 36 0 1 1 84 70"/><path d="M50 64 L68 38"/><circle cx="50" cy="64" r="4"/>`);
    case "music": return g(`<path d="M38 74 V26 L80 18 V66"/><circle cx="28" cy="74" r="11"/><circle cx="70" cy="66" r="11"/>`);
    case "radar": return g(`<circle cx="50" cy="50" r="12"/><path d="M50 50 L50 14 A36 36 0 0 1 82 68" /><circle cx="50" cy="50" r="30" stroke-opacity="0.5"/>`);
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
  const divX = a.x + 560;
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
    <text x="${x0}" y="${236}" font-size="168" font-weight="800" fill="${C.ink}" letter-spacing="-4">${esc(d.time.hhmm)}<tspan font-size="60" fill="${C.sub}" dx="12">${esc(d.time.ampm)}</tspan></text>
    <text x="${x0 + 6}" y="${292}" font-size="36" font-weight="600" fill="${C.sub}">${esc(d.time.dateLine)}</text>
    ${pstrip}
    <line x1="${divX}" y1="110" x2="${divX}" y2="392" stroke="${C.cardEdge}" stroke-width="2"/>
    ${icon(ic, divX + 36, 120, 140)}
    <text x="${divX + 200}" y="268" font-size="160" font-weight="800" fill="${C.ink}">${d.current.temp}<tspan font-size="74" dy="-66" fill="${C.sub}">°</tspan></text>
    <text x="${divX + 40}" y="322" font-size="38" font-weight="600" fill="${C.ink}">${esc(label)}</text>
    ${[["Feels", `${d.current.feels}°`], ["Humidity", `${d.current.hum}%`], ["Wind", `${d.current.wind} mph`], ["Hi / Lo", `${d.current.hi}° / ${d.current.lo}°`]]
      .map(([k, v], i) => { const x = divX + 40 + i * 190; return `<text x="${x}" y="372" font-size="21" fill="${C.faint}">${esc(k)}</text><text x="${x}" y="406" font-size="32" font-weight="700" fill="${C.ink}">${esc(v)}</text>`; }).join("")}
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
      ${h.pop > 5 ? `<text x="${cx}" y="${botBase + 32}" text-anchor="middle" font-size="22" fill="${C.cool}">${h.pop}%</text>` : ""}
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

// Frame-time labels for the device animation: one 200x40 row per label, newest last.
export const RADAR_LABEL = { w: 200, h: 40 };
export function radarLabelsSVG(labels, font) {
  const { w, h } = RADAR_LABEL;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h * labels.length}" font-family="${fontStack(font)}">
  ${labels.map((l, i) => `${rrect(2, i * h + 2, w - 4, h - 4, 10, `fill="${C.bg0}" fill-opacity="0.82"`)}
    <text x="${w / 2}" y="${i * h + 29}" text-anchor="middle" font-size="23" font-weight="700" fill="${i === labels.length - 1 ? C.accent : C.ink}">${esc(l)}</text>`).join("")}
</svg>`;
}

// ---- music (Spotify, see worker/src/spotify.js)
const MUSIC = { artX: RAIL_W + 44, artY: 92, art: 448, colX: RAIL_W + 44 + 448 + 56 };
MUSIC.colW = W - 44 - MUSIC.colX;
// Control buttons: [action, cx, cy, r]; tap rows in tapTargets(3).
export function musicButtons() {
  const cx = MUSIC.colX + MUSIC.colW / 2, cy = 470;
  return [["prev", cx - 170, cy, 50], ["toggle", cx, cy, 66], ["next", cx + 170, cy, 50]];
}
const fit = (text, size, width) => {  // rough truncation; no text metrics in SVG
  const max = Math.max(4, Math.floor(width / (size * 0.52)));
  return text.length > max ? text.slice(0, max - 1).trimEnd() + "\u2026" : text;
};
const mmss = (ms) => `${Math.floor(ms / 60000)}:${String(Math.floor(ms / 1000) % 60).padStart(2, "0")}`;

function musicButton(act, cx, cy, r, playing) {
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

function pageMusic(d) {
  const m = d.music, M = MUSIC;
  const message = (title, sub) => `
    ${rrect(M.artX, M.artY, M.art, M.art, 24, `fill="${C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}
    ${navIcon("music", M.artX + M.art / 2 - 80, M.artY + M.art / 2 - 80, 160, C.faint)}
    <text x="${M.colX}" y="230" font-size="48" font-weight="800" fill="${C.ink}">${esc(title)}</text>
    <text x="${M.colX}" y="282" font-size="26" fill="${C.sub}">${esc(sub)}</text>`;
  if (!m || m.setup) return message("Spotify isn't set up", "Add the Spotify app secrets to the Worker.");
  if (!m.linked) return message("Spotify isn't linked", "Open /spotify/login on the dashboard's URL.");
  if (m.error) return message("Spotify didn't answer", `Error ${m.error}; trying again shortly.`);
  const buttons = musicButtons().map(([act, cx, cy, r]) => musicButton(act, cx, cy, r, m.playing)).join("");
  if (m.idle) return message("Nothing playing", "Start something on any Spotify device.") + buttons;
  const p = m.duration ? Math.min(1, m.progress / m.duration) : 0;
  return `
    <clipPath id="art">${rrect(M.artX, M.artY, M.art, M.art, 24, "")}</clipPath>
    ${rrect(M.artX, M.artY, M.art, M.art, 24, `fill="${C.card}"`)}
    ${m.artHref ? `<image x="${M.artX}" y="${M.artY}" width="${M.art}" height="${M.art}" preserveAspectRatio="xMidYMid slice" clip-path="url(#art)" href="${m.artHref}"/>` : navIcon("music", M.artX + M.art / 2 - 80, M.artY + M.art / 2 - 80, 160, C.faint)}
    <text x="${M.colX}" y="176" font-size="56" font-weight="800" fill="${C.ink}">${esc(fit(m.track, 56, M.colW))}</text>
    <text x="${M.colX}" y="230" font-size="34" font-weight="600" fill="${C.sub}">${esc(fit(m.artist, 34, M.colW))}</text>
    <text x="${M.colX}" y="272" font-size="24" fill="${C.faint}">${esc(fit(m.album, 24, M.colW))}</text>
    ${rrect(M.colX, 330, M.colW, 10, 5, `fill="${C.accentDim}"`)}
    ${p > 0 ? rrect(M.colX, 330, Math.max(10, M.colW * p), 10, 5, `fill="${m.playing ? C.accent : C.sub}"`) : ""}
    <text x="${M.colX}" y="374" font-size="21" fill="${C.faint}">${mmss(m.progress)}</text>
    <text x="${M.colX + M.colW}" y="374" text-anchor="end" font-size="21" fill="${C.faint}">${mmss(m.duration)}</text>
    ${buttons}`;
}

// ---- settings
// Font cards, 3 x 2. Tapping one sends "set:font=<id>" (client-side setting, see dash.c).
export function settingsCards() {
  const x0 = RAIL_W + 44, y0 = 92, gap = 16, cols = 5, w = (W - x0 - 44 - gap * (cols - 1)) / cols, h = 140;
  return FONTS.map((f, i) => ({ font: f, x: Math.round(x0 + (i % cols) * (w + gap)), y: y0 + Math.floor(i / cols) * (h + gap), w: Math.round(w), h }));
}

function pageSettings(d) {
  const cur = fontById(d.fontId).id;
  return settingsCards().map(({ font, x, y, w, h }) => {
    const on = font.id === cur, k = font.scale || 1, fs = (n) => Math.round(n * k);
    return `<g font-family="${fontStack(font.id)}">
      ${rrect(x, y, w, h, 18, `fill="${on ? C.accentDim : C.card}" stroke="${on ? C.accent : C.cardEdge}" stroke-width="${on ? 3 : 1.5}"`)}
      <clipPath id="sc${font.id}">${rrect(x, y, w, h, 18, "")}</clipPath>
      <g clip-path="url(#sc${font.id})">
        <text x="${x + 20}" y="${y + 70}" font-size="${fs(58)}" font-weight="800" fill="${C.ink}">${esc(d.time.hhmm)}<tspan font-size="${fs(24)}" fill="${C.sub}" dx="6">${esc(d.time.ampm)}</tspan></text>
        <text x="${x + 21}" y="${y + 104}" font-size="${fs(font.name.length > 14 ? 17 : 21)}" font-weight="700" fill="${on ? C.accent : C.sub}">${esc(font.name)}</text>
        <text x="${x + 21}" y="${y + 127}" font-size="${fs(16)}" fill="${C.faint}">${d.current.temp}° ${esc(wmo(d.current.code)[0])}</text>
      </g>
      ${on ? `<circle cx="${x + w - 24}" cy="${y + 24}" r="12" fill="${C.accent}"/><path d="M${x + w - 30} ${y + 24} l4 4 l8 -9" fill="none" stroke="${C.bg0}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>` : ""}
    </g>`;
  }).join("") + `<text x="${RAIL_W + 44}" y="${H - 22}" font-size="20" fill="${C.faint}" font-family="${fontStack("inter")}">Font for every page, saved on the mirror. Some are silly on purpose.</text>`;
}
export const SETTINGS = { id: "settings", label: "Settings", render: pageSettings, noScale: true, header: () => ({ left: "SETTINGS · FONT", right: "" }) };
export const ALL_PAGES = () => [...PAGES, SETTINGS];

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

const LEVEL = { ok: "#4cd97b", warn: "#ffc83d", bad: "#ff5a5a" };
const level = (pct) => (pct >= 85 ? LEVEL.bad : pct >= 60 ? LEVEL.warn : LEVEL.ok);
const ago = (s) => (s < 60 ? `${s}s ago` : s < 3600 ? `${Math.round(s / 60)}m ago` : `${Math.round(s / 3600)}h ago`);
const STALE_S = 15 * 60;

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
  { id: "clock", label: "Clock", nav: "clock", render: pageClock },
  { id: "music", label: "Music", nav: "music", render: pageMusic, header: (d) => ({ left: "NOW PLAYING", right: d.music && d.music.device ? `on ${d.music.device}` : "" }) },
  { id: "claude", label: "Claude", nav: "claude", render: pageClaude, header: (d) => ({ left: "CLAUDE CODE USAGE", right: d.claude && !d.claude.sample ? `updated ${ago(d.claude.age)}` : "" }) },
];

// Compact 5h/7d usage rings for the top of the rail, shown on every page.
function miniGauge(c, cy) {
  const one = (w, cx, tag) => {
    const r = 21, sw = 6, len = 2 * Math.PI * r;
    if (!w) return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${C.cardEdge}" stroke-width="${sw}"/>`;
    const col = c.age > STALE_S ? C.faint : level(w.pct), p = Math.max(0, Math.min(100, w.pct)) / 100;
    return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-opacity="0.22" stroke-width="${sw}"/>
      ${p > 0 ? `<circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${col}" stroke-width="${sw}" stroke-linecap="round" stroke-dasharray="${(len * p).toFixed(1)} ${len.toFixed(1)}" transform="rotate(-90 ${cx} ${cy})"/>` : ""}
      <text x="${cx}" y="${cy + 2}" text-anchor="middle" font-size="15" font-weight="700" fill="${C.ink}">${Math.round(w.pct)}</text>
      <text x="${cx}" y="${cy + 14}" text-anchor="middle" font-size="9" font-weight="700" fill="${C.faint}">${tag}</text>`;
  };
  return `<g data-page="claude" style="cursor:pointer">${one(c.five, RAIL_W / 2 - 32, "5H")}${one(c.week, RAIL_W / 2 + 32, "7D")}</g>`;
}

const railTop = () => (PAGES.length > 4 ? 76 : 96);
const railSlotH = () => Math.min(128, Math.floor((H - railTop() - 8) / PAGES.length));

// Touch regions for the device client, as text lines "x y w h pageId".
// The device reads this from the Worker (/layout.txt), so moving the rail never needs a reflash.
// "x y w h target [page]": target is a page id, or "set:key=value" (a client setting);
// rows with a page only count on that page. v2 adds the cog and the Settings page,
// which older clients (no per-page rows, no settings) don't get.
export function tapTargets(v = 1) {
  const top = railTop(), slotH = railSlotH();
  const rows = [[0, 0, RAIL_W, top, "claude"]];
  PAGES.forEach((p, i) => rows.push([0, top + i * slotH, RAIL_W, i === PAGES.length - 1 ? H - (top + i * slotH) : slotH, p.id]));
  if (v >= 3) {  // per-page refresh hints and Music controls ("act:" targets)
    rows.push(["!", "refresh", "music", 5]);
    musicButtons().forEach(([act, cx, cy, r]) => rows.push([cx - r - 14, cy - r - 14, 2 * r + 28, 2 * r + 28, `act:${act}`, "music"]));
  }
  if (v >= 2) {
    rows.push([W - 100, 0, 100, 100, "settings"]);
    settingsCards().forEach((c) => rows.push([c.x, c.y, c.w, c.h, `set:font=${c.font.id}`, "settings"]));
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
  const pages = ALL_PAGES();
  const active = pages.some((p) => p.id === opts.page) ? opts.page : PAGES[0].id;
  const page = pages.find((p) => p.id === active);
  const a = { x: RAIL_W, y: 0, w: W - RAIL_W, h: H };
  const hdr = page.header ? page.header(d) : { left: d.place.toUpperCase(), right: `updated ${d.updated}` };
  const k = fontById(opts.font).scale || 1;
  const sc = (svg) => (k === 1 ? svg : svg.replace(/font-size="([\d.]+)"/g, (_, n) => `font-size="${Math.round(n * k * 10) / 10}"`));
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}" font-family="${fontStack(opts.font)}">
  <defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${C.bg1}"/><stop offset="1" stop-color="${C.bg0}"/></linearGradient></defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>
  ${sc(`<text x="${a.x + 44}" y="58" font-size="25" font-weight="700" fill="${C.sub}" letter-spacing="2">${esc(hdr.left)}</text>
  <text x="${W - 84}" y="58" text-anchor="end" font-size="21" fill="${C.faint}">${esc(hdr.right)}</text>`)}
  ${opts.cog === false ? "" : cog(active === "settings")}
  ${page.noScale ? page.render(d, a) : sc(page.render(d, a))}
  ${sc(rail(active, d.claude))}
</svg>`;
}
