// The TRON skin: the look of the newer films (Legacy, Ares). Black glass, hairlines of light, the
// Grid behind everything, cyan for what is, orange for now. Picked on Settings > Display (FONTS in
// dashboard.mjs). The main pages have layouts of their own here, the rest are dashboard.mjs's in
// these colors. Everything that can be tapped stays where the standard skin has it. The mirror's
// side is client/skin.c. Drawn from scratch; the letters are Oxanium (OFL).
import { W, H, RAIL_W, PAGES, RADAR, SPACE, STRIP, LIST, NP, stripButtons, musicButtons, musicBox, launchTiles, LAUNCH,
  esc, navIcon, wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";

const K = { black: "#010306", glass: "#07141c", deep: "#0b2733", edge: "#1f5e75", line: "#1b5166", cyan: "#5fe4ff", ice: "#e4fbff", sub: "#8cc9db", faint: "#6aa3b6", halo: "#18b7ea", orange: "#ff9a3c", ember: "#ff5a1f" };
export const palette = {
  bg0: K.black, bg1: K.black, rail: K.black, card: K.glass, cardEdge: K.edge,
  ink: K.ice, sub: K.sub, faint: K.faint, accent: K.cyan, accentDim: "#0c3a4b", warm: K.orange, cool: K.cyan, rain: K.cyan,
  tile: (x, y, s) => panel(x + 2, y + 2, s - 4, s - 4, { c: 11 }), maxR: 5, em: 0.58, npSize: 22, npWidths: [0.6, 0.3], npBold: true,
};
export const note = "Legacy and Ares";  // on its card on the Settings page

// Oxanium's advances, thousandths of an em, from the space up: Bold (600), then Regular (340).
const ADV = [[240, 271, 433, 675, 578, 874, 670, 236, 335, 335, 509, 578, 271, 373, 271, 419, 578, 578, 578, 578, 578, 578, 578, 578, 578, 578, 271, 271, 578, 578, 578, 516, 805, 653, 649, 619, 685, 599, 579, 675, 705, 292, 609, 657, 543, 884, 731, 705, 635, 705, 645, 585, 605, 693, 643, 943, 633, 603, 605, 367, 419, 367, 556, 580, 500, 547, 587, 513, 587, 579, 401, 582, 591, 267, 267, 561, 292, 901, 591, 589, 587, 587, 393, 505, 413, 591, 543, 811, 543, 543, 515, 406, 298, 406, 578],
  [240, 257, 378, 668, 578, 856, 657, 208, 304, 304, 498, 578, 257, 357, 257, 382, 578, 578, 578, 578, 578, 578, 578, 578, 578, 578, 257, 257, 578, 578, 578, 496]];
const up = (s) => String(s ?? "").toUpperCase();
const width = (s, size, thin) => [...String(s)].reduce((n, c) => n + (c === "\u2026" ? 815 : c === "\u00b0" ? 411 : (ADV[thin ? 1 : 0][c.charCodeAt(0) - 32] ?? 620)), 0) * size / 1000;
const fit = (s, size, w) => {
  let t = String(s ?? "");
  if (width(t, size) <= w) return t;
  while (t && width(`${t}\u2026`, size) > w) t = t.slice(0, -1);
  return `${t.trimEnd()}\u2026`;
};
const num = (v) => Math.round(v * 10) / 10;
const text = (x, y, size, c, s, more = "") => `<text x="${num(x)}" y="${num(y)}" font-size="${size}" font-weight="700" fill="${c}" ${more}>${esc(s)}</text>`;
const label = (x, y, size, c, s, more = "") => text(x, y, size, c, up(s), `letter-spacing="1.5" ${more}`);
const end = 'text-anchor="end"', mid = 'text-anchor="middle"';
const rect = (x, y, w, h, c, more = "") => `<rect x="${num(x)}" y="${num(y)}" width="${num(w)}" height="${num(h)}" fill="${c}" ${more}/>`;

// ---- light
const stroke = (d, c, w, o = 1) => `<path d="${d}" fill="none" stroke="${c}" stroke-width="${num(w)}"${o < 1 ? ` stroke-opacity="${o}"` : ""} stroke-linejoin="round"/>`;
const glow = (d, c = K.cyan, w = 2, halo = c === K.cyan || c === K.ice ? K.halo : c) => stroke(d, halo, w * 7, 0.1) + stroke(d, halo, w * 3.2, 0.24) + stroke(d, c, w);
// Big thin digits, lit from inside.
const neon = (x, y, size, s, c = K.ice, halo = K.halo, more = "") => {
  const at = `x="${num(x)}" y="${num(y)}" font-size="${size}" ${more}`, t = esc(s);
  const halos = [[0.13, 0.055], [0.085, 0.08], [0.05, 0.13]].map(([w, o]) => `<text ${at} fill="none" stroke="${halo}" stroke-width="${num(size * w)}" stroke-opacity="${o}" stroke-linejoin="round">${t}</text>`).join("");
  return `${halos}<text ${at} fill="${c}" stroke="${halo}" stroke-width="${num(size * 0.018)}" stroke-opacity="0.4" stroke-linejoin="round">${t}</text>`;
};
const node = (x, y, c = K.ice, halo = K.halo) => `<circle cx="${num(x)}" cy="${num(y)}" r="9" fill="${halo}" fill-opacity="0.22"/><circle cx="${num(x)}" cy="${num(y)}" r="3.6" fill="${c}"/>`;
// A pane of glass, two corners cut, light on the first.
const pane = (x, y, w, h, c) => `M${num(x + c)} ${num(y)} H${num(x + w)} V${num(y + h - c)} L${num(x + w - c)} ${num(y + h)} H${num(x)} V${num(y + c)} Z`;
function panel(x, y, w, h, { c = 12, edge = K.edge, lit = K.cyan, fill = K.glass, o = 1 } = {}) {
  return `<path d="${pane(x, y, w, h, c)}" fill="${fill}"${o < 1 ? ` fill-opacity="${o}"` : ""} stroke="${edge}" stroke-width="1.5"/>` + (lit ? glow(`M${num(x)} ${num(y + c + 16)} V${num(y + c)} L${num(x + c)} ${num(y)} H${num(x + c + 34)}`, lit, 1.8) : "");
}
// A light cycle's trail through the values: up and along, never slanted, a wall of light below it.
function trail(id, xs, ys, base, c, halo) {
  const d = ys.map((y, i) => `${i ? `V${num(y)}` : `M${num(xs[0])} ${num(y)}`} H${num(xs[i + 1])}`).join(" "), n = ys.length;
  return `<linearGradient id="${id}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${halo}" stop-opacity="0.42"/><stop offset="1" stop-color="${halo}" stop-opacity="0.03"/></linearGradient>
    <path d="${d} V${base} H${num(xs[0])} Z" fill="url(#${id})"/>` + stroke(`M${num(xs[0])} ${base} H${num(xs[n])}`, K.line, 1) + glow(d, c, 2.4, halo) + node(xs[n], ys[n - 1], K.ice, halo);
}

// ---- weather icons, as lines (100 x 100 box)
function wx(key, x, y, s, halo) {
  const w = s > 90 ? 3.4 : 5, line = (d, c, fill = "none") => `<path d="${d}" fill="${fill}" stroke="${c}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round"/>`;
  const sun = (() => {
    const ray = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, c = Math.cos(a), q = Math.sin(a); return `M${num(50 + c * 29)} ${num(50 + q * 29)} L${num(50 + c * 40)} ${num(50 + q * 40)}`; }).join(" ");
    return line(`M69 50 A19 19 0 1 0 31 50 A19 19 0 1 0 69 50 Z ${ray}`, K.orange);
  })();
  const moon = line("M50.3 18 A32 32 0 1 0 78.9 63.7 A27 27 0 0 1 50.3 18 Z", K.ice, K.glass), puff = "M28 68 a18 18 0 0 1 2 -35 a24 24 0 0 1 45 -3 a16 16 0 0 1 1 38 Z", cloud = line(puff, K.ice, K.deep);
  const drops = (n) => line(Array.from({ length: n }, (_, i) => `M${34 + i * 16} 76 l-4 14`).join(" "), K.cyan), at = (dx, dy, k, g) => `<g transform="translate(${dx} ${dy}) scale(${k})">${g}</g>`;
  const g = { sun, moon, pcloud: at(-6, -10, 0.72, sun) + cloud, pcloudN: at(-4, -12, 0.72, moon) + cloud, cloud, fog: cloud + line("M20 79 H82 M28 90 H74", K.sub), drizzle: cloud + drops(2), rain: cloud + drops(3),
    snow: cloud + [34, 50, 66].map((cx, i) => `<circle cx="${cx}" cy="${i === 1 ? 88 : 80}" r="3.6" fill="${K.ice}"/>`).join(""), storm: cloud + line("M54 60 l-11 17 h12 l-6 15", K.orange) }[key] || cloud;
  return `<g transform="translate(${num(x)} ${num(y)}) scale(${s / 100})">${halo ? `<circle cx="50" cy="50" r="46" fill="url(#lamp)"/>` : ""}${g}</g>`;
}

// ---- the frame
const RX = 190, TOP = 76, SLOT = 64;  // the light beside the rail; TOP and SLOT as railTop() and railSlotH()
const defs = `<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#06202c"/><stop offset="1" stop-color="${K.black}"/></linearGradient>
  <linearGradient id="here" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="${K.halo}" stop-opacity="0.34"/><stop offset="1" stop-color="${K.halo}" stop-opacity="0.03"/></linearGradient>
  <radialGradient id="lamp"><stop offset="0" stop-color="${K.halo}" stop-opacity="0.2"/><stop offset="1" stop-color="${K.halo}" stop-opacity="0"/></radialGradient>`;
const grid = () => {
  let d = "";
  for (let x = 240; x < W; x += 50) d += `M${x}.5 0 V${H} `;
  for (let y = 25; y < H; y += 50) d += `M${RAIL_W} ${y}.5 H${W} `;
  return `<path d="${d}" fill="none" stroke="#0a222d" stroke-width="1"/>`;
};
function rail(active) {  // one line of light down the page's edge; it opens around the page you're on
  const i = PAGES.findIndex((p) => p.id === active), y = TOP + i * SLOT;
  const open = `M${RX} ${y - 6} L${RX - 9} ${y + 3} H22 L10 ${y + 15} V${y + 47} L22 ${y + 59} H${RX - 9} L${RX} ${y + 68}`;
  const line = i < 0 ? stroke(`M${RX} 0 V${H}`, K.edge, 2) : `<path d="${open} Z" fill="url(#here)"/>` + stroke(`M${RX} 0 V${y - 6} M${RX} ${y + 68} V${H}`, K.edge, 2) + glow(open, K.cyan, 2);
  return rect(0, 0, RX, H, K.black) + line + PAGES.map((p, k) => {
    const on = k === i, cy = TOP + k * SLOT + 31;
    return `<g data-page="${p.id}" style="cursor:pointer">${navIcon(p.nav, 28, cy - 16, 32, on ? K.cyan : K.faint)}${text(72, cy + 8, 22, on ? K.ice : K.sub, p.label)}</g>`;
  }).join("");
}
function arc(cx, cy, r, p) {  // clockwise from the top
  const a = 2 * Math.PI * Math.min(0.9999, p), x = cx + r * Math.sin(a), y = cy - r * Math.cos(a);
  return `M${num(cx)} ${num(cy - r)} A${r} ${r} 0 ${p > 0.5 ? 1 : 0} 1 ${num(x)} ${num(y)}`;
}
function usage(c) {  // the two Claude gauges, small identity discs
  if (!c) return node(RX / 2, 38);
  const one = (cx, tag, w) => {
    if (!w) return "";
    const col = c.age > STALE_S ? K.faint : level(w.pct), p = Math.max(0, Math.min(100, Math.round(w.pct))) / 100, r = 25;
    return `<circle cx="${cx}" cy="38" r="${r}" fill="${K.glass}" stroke="${col}" stroke-opacity="0.3" stroke-width="4" stroke-dasharray="2.4 1.527"/>${p > 0 ? stroke(arc(cx, 38, r, p), col, 9, 0.2) + stroke(arc(cx, 38, r, p), col, 4) : ""}
      ${text(cx, 41, 20, K.ice, Math.round(w.pct), mid)}${text(cx, 53, 11, K.sub, tag, mid)}`;
  };
  return `<g data-page="claude" style="cursor:pointer">${one(56, "5H", c.five)}${one(130, "7D", c.week)}</g>`;
}
function gear(on) {  // Settings, top right
  const cx = 1560, cy = 46, c = on ? K.cyan : K.sub;
  const teeth = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, x = Math.cos(a), y = Math.sin(a); return `M${num(cx + x * 11)} ${num(cy + y * 11)} L${num(cx + x * 16)} ${num(cy + y * 16)}`; }).join(" ");
  const ring = `M${cx + 11} ${cy} A11 11 0 1 0 ${cx - 11} ${cy} A11 11 0 1 0 ${cx + 11} ${cy} Z`;
  return (on ? glow(ring, c, 2.6) : stroke(ring, c, 2.6)) + stroke(teeth, c, 5) + `<circle cx="${cx}" cy="${cy}" r="3.4" fill="${c}"/>`;
}
function header(np) {  // the line along the top; it dips to carry what's playing
  const S = STRIP, x0 = S.x - 8, x1 = S.x + S.w + 8, y = 12, b = 82, c = 14;
  if (!np) return glow(`M${RX + 14} ${y} H${W}`, K.cyan, 1.6) + node(RX + 14, y);
  const tab = `L${x0} ${y + c} V${b - c} L${x0 + c} ${b} H${x1 - c} L${x1} ${b - c} V${y + c} L${x1 + c} ${y}`;
  return `<path d="M${x0 - c} ${y} ${tab} Z" fill="${K.glass}"/>` + glow(`M${RX + 14} ${y} H${x0 - c} ${tab} H${W}`, K.cyan, 1.6) + node(RX + 14, y) + strip(np);
}
const PLAY = (cx, cy, k) => `M${num(cx - 5 * k)} ${num(cy - 10 * k)} L${num(cx + 10 * k)} ${cy} L${num(cx - 5 * k)} ${num(cy + 10 * k)} Z`, PAUSE = (cx, cy, k) => `M${num(cx - 7 * k)} ${num(cy - 9 * k)} h${5 * k} v${18 * k} h${-5 * k} Z M${num(cx + 2 * k)} ${num(cy - 9 * k)} h${5 * k} v${18 * k} h${-5 * k} Z`;
const SKIP = (cx, cy, k, s) => `M${num(cx - 9 * k * s)} ${num(cy - 9 * k)} L${num(cx + 3 * k * s)} ${cy} L${num(cx - 9 * k * s)} ${num(cy + 9 * k)} Z M${num(cx + 4 * k * s)} ${num(cy - 9 * k)} h${4 * k * s} v${18 * k} h${-4 * k * s} Z`;
const disc = (cx, cy, r) => `M${cx + r} ${cy} A${r} ${r} 0 1 0 ${cx - r} ${cy} A${r} ${r} 0 1 0 ${cx + r} ${cy} Z`;
function strip(np) {  // now playing
  const S = STRIP, cy = S.y + S.h / 2 - 1, x0 = S.x + 172, room = S.x + S.w - 10 - x0;
  const b = stripButtons().map(([act, cx]) => act === "toggle" ? glow(disc(cx, cy, 19), K.cyan, 2) + `<path d="${(np.playing ? PAUSE : PLAY)(cx, cy, 1)}" fill="${K.ice}"/>` : `<path d="${SKIP(cx, cy, 1, act === "next" ? 1 : -1)}" fill="${K.sub}"/>`).join("");
  const t = fit(np.track, 21, room), left = room - width(t, 21) - 14, a = np.artist && left > 70 ? fit(np.artist, 21, left) : "";
  return b + text(x0, cy + 7, 21, K.ice, t) + (a ? text(x0 + width(t, 21) + 14, cy + 7, 21, K.faint, a) : "");
}

// ---- pages
const X0 = 236, X1 = 1576;
const deg = (v) => `${v}\u00b0`;
function weather(d) {
  const c = d.current, n = d.days.length, gap = 12, cw = (X1 - X0 - gap * (n - 1)) / n, hrs = d.hours.slice(0, 12), bw = 46, px = 832;
  const tw = width(d.time.hhmm, 196, true), xs = Array.from({ length: hrs.length + 1 }, (_, i) => X0 + i * bw), ys = hrs.map((h) => 422 - Math.max(0, h.pop) * 0.58);
  const rain = label(X0, 340, 16, K.sub, "Rain chance") + (Math.max(...hrs.map((h) => h.pop)) < 5 ? label(X0 + bw * 12, 340, 16, K.faint, "None ahead", end) : "") + trail("rw", xs, ys, 422, K.cyan, K.halo) +
    hrs.map((h, i) => (i % 3 === 0 ? text(X0 + i * bw, 446, 17, K.faint, h.label) : "") + (h.pop >= 20 && h.pop >= (hrs[i - 1]?.pop ?? 0) && h.pop > (hrs[i + 1]?.pop ?? 0) ? text(X0 + (i + 0.5) * bw, ys[i] - 9, 17, K.ice, `${h.pop}%`, mid) : "")).join("");
  const stats = [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`]].map(([k, v], i) => label(px + 28 + i * 240, 372, 16, K.sub, k) + text(px + 27 + i * 240, 414, 38, K.ice, v) + (i ? stroke(`M${px + 8 + i * 240} 354 V416`, K.line, 1.5) : "")).join("");
  const days = d.days.map((day, i) => {
    const x = X0 + i * (cw + gap), now = i === 0;
    return panel(x, 462, cw, 122, now ? { edge: "#7a4a20", lit: K.orange } : {}) + label(x + 20, 492, 20, now ? K.orange : K.cyan, day.dow) + wx(wmo(day.code)[1], x + 14, 502, 68) +
      text(x + cw - 18, 530, 38, K.ice, deg(day.hi), end) + text(x + cw - 18, 566, 27, K.faint, deg(day.lo), end);
  }).join("");
  return neon(X0 - 6, 246, 196, d.time.hhmm) + text(X0 + tw + 6, 246, 46, K.cyan, d.time.ampm) + label(X0, 300, 30, K.cyan, d.time.dateLine) + rain +
    panel(px, 100, X1 - px, 340, { c: 18 }) + wx(wxIcon(c.code, c.night), px + 18, 116, 156, true) + neon(px + 190, 250, 176, deg(c.temp)) +
    label(X1 - 28, 158, 16, K.sub, "High", end) + text(X1 - 28, 202, 44, K.orange, deg(c.hi), end) + label(X1 - 28, 234, 16, K.sub, "Low", end) + text(X1 - 28, 278, 44, K.cyan, deg(c.lo), end) +
    label(px + 28, 316, 30, K.cyan, wmo(c.code)[0]) + stroke(`M${px + 28} 336 H${X1 - 28}`, K.line, 1.5) + stats + days;
}
function hourly(d) {
  const n = Math.min(d.hours.length, 12), cw = (X1 - X0) / n, hrs = d.hours.slice(0, n), temps = hrs.map((h) => h.temp), xs = Array.from({ length: n + 1 }, (_, i) => X0 + i * cw);
  let lo = Math.min(...temps), hi = Math.max(...temps);
  const widen = Math.max(0, 10 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  const ty = temps.map((t) => 404 - (t - lo) / (hi - lo) * 150), ry = hrs.map((h) => 580 - Math.max(0, h.pop) * 0.62);
  return trail("ht", xs, ty, 446, K.orange, K.ember) + trail("hr", xs, ry, 580, K.cyan, K.halo) + label(X0, 476, 16, K.sub, "Rain chance") + stroke(`M${X0 + 140} 470 H${X1}`, K.line, 1.5) +
    hrs.map((h, i) => {
      const m = X0 + (i + 0.5) * cw;
      return label(m, 116, 20, i ? K.cyan : K.orange, h.label, mid) + wx(wxIcon(h.code, h.night), m - 29, 124, 58) + text(m, ty[i] - 14, 34, K.ice, deg(h.temp), mid) + text(m, ry[i] - 10, 21, h.pop >= 20 ? K.ice : K.faint, `${h.pop || 0}%`, mid);
    }).join("");
}
function clock(d) {  // over the Grid, and in its black glass
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, tw = width(d.time.hhmm, 290, true), aw = width(d.time.ampm, 78), cx = 888, x = cx - (tw + aw + 22) / 2, hz = 388;
  let floor = "";  // big gradients and long slanted lines are what costs the Worker time: few of them, and small
  for (let i = -13; i <= 13; i++) floor += `M${cx + i * 52} ${hz} L${cx + i * 380} ${H} `;
  for (let y = 8; hz + y < H; y *= 1.5) floor += `M${RAIL_W} ${num(hz + y)} H${W} `;
  return `<radialGradient id="dawn" gradientUnits="userSpaceOnUse" cx="0" cy="0" r="1" gradientTransform="translate(${cx} ${hz}) scale(600 190)"><stop offset="0" stop-color="#0c4a60"/><stop offset="0.5" stop-color="#052029"/><stop offset="1" stop-color="${K.black}"/></radialGradient>` +
    rect(RAIL_W, hz, W - RAIL_W, H - hz, "#030d13") + rect(cx - 600, hz - 190, 1200, 190, "url(#dawn)") + stroke(floor, "#155a72", 1.4) +
    `<g transform="translate(0 ${2 * 372}) scale(1 -1)" fill-opacity="0.3"><text x="${num(x)}" y="356" font-size="290" fill="${K.cyan}">${esc(d.time.hhmm)}</text></g>` +
    glow(`M${RAIL_W} ${hz} H${W}`, K.ice, 2) + label(cx, 124, 34, K.cyan, d.time.dateLine, mid) + neon(x, 356, 290, d.time.hhmm) + text(x + tw + 22, 356, 78, K.cyan, d.time.ampm) +
    [["Sunrise", s.rise, K.orange], ["Daylight", s.dayLen, K.cyan], ["Sunset", s.set, K.orange]].map(([k, v, c], i) => { const w = 400, px = cx - 624 + i * 424; return panel(px, 508, w, 66, { o: 0.86, lit: c }) + label(px + 24, 548, 20, K.sub, k) + text(px + w - 24, 553, 36, K.ice, v, end); }).join("");
}
function claude(d) {
  const c = d.claude;
  if (!c) return label(906, 300, 42, K.cyan, "No usage data", mid) + text(906, 346, 24, K.sub, "The status line sends it every 30 seconds while Claude Code runs", mid);
  const stale = c.age > STALE_S, win = (w) => w && w.resetIn ? `Resets in ${w.resetIn}, ${w.resetAt}` : "";
  const one = (cx, name, pct, col, sub) => {  // an identity disc
    const cy = 254, r = 118, p = Math.max(0, Math.min(100, pct ?? 0)) / 100, a = 2 * Math.PI * p;
    return `<circle cx="${cx}" cy="${cy}" r="${r + 21}" fill="${K.black}" stroke="${K.edge}" stroke-width="1.5"/><circle cx="${cx}" cy="${cy}" r="${r}" fill="none" stroke="${K.deep}" stroke-width="20"/>
      <circle cx="${cx}" cy="${cy}" r="${r - 22}" fill="${K.glass}" stroke="${K.line}" stroke-width="5" stroke-dasharray="46.27 4"/>` +
      (p > 0 ? stroke(arc(cx, cy, r, p), col, 34, 0.16) + stroke(arc(cx, cy, r, p), col, 14) + `<circle cx="${num(cx + r * Math.sin(a))}" cy="${num(cy - r * Math.cos(a))}" r="4" fill="${K.black}"/>` : "") +
      (pct == null ? text(cx, cy + 24, 70, K.faint, "\u2014", mid) : `<text x="${cx}" y="${cy + 27}" text-anchor="middle" font-size="82" fill="${K.ice}">${Math.round(pct)}<tspan font-size="36" fill="${K.sub}">%</tspan></text>`) +
      label(cx, 432, 23, K.cyan, name, mid) + text(cx, 462, 20, K.sub, sub, mid);
  };
  return one(440, "5-hour session", c.five?.pct, level(c.five?.pct ?? 0), win(c.five)) + one(906, "7-day week", c.week?.pct, level(c.week?.pct ?? 0), win(c.week)) + one(1372, "Context", c.ctx?.pct, K.cyan, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    panel(X0, 502, X1 - X0, 74) + label(X0 + 28, 547, 20, K.sub, "Model") + text(X0 + 122, 551, 34, K.ice, c.model || "\u2014") + text(X1 - 28, 547, 21, stale ? LEVEL.warn : K.faint, c.sample ? "Sample data" : stale ? `Stale, last heard ${ago(c.age)}` : `Live, ${ago(c.age)}`, end);
}
function launch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) return label(906, 310, 42, K.cyan, "No launch pad yet", mid) + text(906, 356, 24, K.sub, "Install the helper on the Mac: launchpad/install.sh", mid);
  const off = !lp.online;
  return launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 6;
    return launchIcon(b, ix, iy, LAUNCH.icon, off) + text(t.x + t.w / 2, iy + LAUNCH.icon + 24, 17, off ? K.faint : K.ice, fit(b.label || b.id, 17, t.w - 6), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), card = listCard(m, d.listMode, d.playlistsOk), A = M.art, f = 7;
  const frame = glow(pane(M.artX - f, M.artY - f, A + 2 * f, A + 2 * f, 0), K.cyan, 1.6), art = rect(M.artX, M.artY, A, A, K.glass), empty = navIcon("music", M.artX + A / 2 - 60, M.artY + A / 2 - 60, 120, K.edge);
  const say = (a, b) => art + empty + frame + text(M.colX, 146, 36, K.ice, fit(a, 36, M.colW)) + text(M.colX, 184, 21, K.sub, fit(b, 21, M.colW)) + card;
  if (!m || m.setup) return say("Spotify isn't set up", "Add the Spotify app secrets to the Worker");
  if (!m.linked) return say("Spotify isn't linked", "Open /spotify/login on the dashboard's URL");
  if (m.error) return say("Spotify didn't answer", `Error ${m.error}, trying again shortly`);
  const buttons = musicButtons().map(([act, cx, cy]) => {
    if (act === "toggle") return `<path d="${disc(cx, cy, 54)}" fill="${K.glass}"/>` + glow(disc(cx, cy, 54), K.cyan, 3) + stroke(disc(cx, cy, 44), K.edge, 1.5) + `<path d="${(m.playing ? PAUSE : PLAY)(cx, cy, 2.1)}" fill="${K.ice}"/>`;
    if (act === "prev" || act === "next") return `<path d="${disc(cx, cy, 37)}" fill="${K.glass}" stroke="${K.edge}" stroke-width="2"/><path d="${SKIP(cx, cy, 1.5, act === "next" ? 1 : -1)}" fill="${K.ice}"/>`;
    const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off", c = on ? K.orange : K.faint;
    const g = act === "shuffle" ? `M${cx - 15} ${cy - 9} h6 c8 0 12 18 20 18 h5 M${cx - 15} ${cy + 9} h6 c8 0 12 -18 20 -18 h5 M${cx + 12} ${cy - 13} l5 4 l-5 4 M${cx + 12} ${cy + 5} l5 4 l-5 4`
      : `M${cx - 12} ${cy + 3} v-5 a6 6 0 0 1 6 -6 h18 M${cx + 8} ${cy - 12} l4 4 l-4 4 M${cx + 12} ${cy - 3} v5 a6 6 0 0 1 -6 6 h-18 M${cx - 8} ${cy + 12} l-4 -4 l4 -4`;
    return (on ? glow(g, c, 2.6) : stroke(g, c, 2.6)) + (act === "repeat" && m.repeat === "track" ? text(cx + 18, cy - 10, 16, c, "1") : "");
  }).join("");
  if (m.idle) return say("Nothing playing", "Start something on any Spotify device") + buttons;
  const p = m.duration ? Math.min(1, m.progress / m.duration) : 0, live = !d.clientProgress, B = NP.bar;
  return art + (m.artHref ? `<image x="${M.artX}" y="${M.artY}" width="${A}" height="${A}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}"/>` : empty) + frame +
    text(M.colX, 132, 36, K.ice, fit(m.track, 36, M.colW)) + text(M.colX, 174, 27, K.cyan, fit(m.artist, 27, M.colW)) + text(M.colX, 208, 21, K.faint, fit(m.album, 21, M.colW)) + buttons +
    `<rect x="${B.x}" y="${B.y}" width="${B.w}" height="${B.h}" rx="5" fill="${K.deep}"/>` + (live && p > 0 ? `<rect x="${B.x}" y="${B.y}" width="${num(Math.max(10, B.w * p))}" height="${B.h}" rx="5" fill="${m.playing ? K.cyan : K.sub}"/>` + text(B.x, NP.clock.y, 22, K.faint, mmss(m.progress)) : "") +
    text(B.x + B.w, NP.clock.y, 22, K.faint, mmss(m.duration), end) + card;
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", word = pls ? "Back" : "Playlists", ww = width(up(word), 18) + 1.5 * word.length + 30, x1 = L.x + L.w;
  const none = pls ? plsOk ? "" : "Link Spotify again to list playlists" : pl && !pl.none ? "" : !m || !m.linked || m.idle || m.error ? "Play a playlist, or pick one above" : !pl ? "Not playing from a playlist" : "Spotify only lists your own playlists";
  return panel(L.x, L.y, L.w, L.h, { c: 14 }) + text(L.x + 24, L.y + 38, 24, K.ice, fit(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist", 24, L.w - ww - 60)) +
    `<path d="${pane(x1 - ww - 14, L.y + 13, ww, 36, 9)}" fill="${palette.accentDim}" stroke="${K.cyan}" stroke-width="1.5"/>` + label(x1 - 14 - ww / 2, L.y + 37, 18, K.cyan, word, mid) + stroke(`M${L.x + 16} ${L.y + 60} H${x1 - 16}`, K.line, 1.5) + (none ? text(L.x + L.w / 2, L.y + L.h / 2 + 20, 20, K.faint, none, mid) : "");
}
// The box the mirror draws in, held by its corners.
function screen(R, fill) {
  const x0 = R.dx - 6, y0 = R.dy - 6, x1 = R.dx + R.dw + 6, y1 = R.dy + R.dh + 6, r = 20, l = 70;
  return `<rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}" fill="${fill}"/>` + glow(`M${x0} ${y0 + l} V${y0 + r} A${r} ${r} 0 0 1 ${x0 + r} ${y0} H${x0 + l} M${x1 - l} ${y0} H${x1 - r} A${r} ${r} 0 0 1 ${x1} ${y0 + r} V${y0 + l} M${x1} ${y1 - l} V${y1 - r} A${r} ${r} 0 0 1 ${x1 - r} ${y1} H${x1 - l} M${x0 + l} ${y1} H${x0 + r} A${r} ${r} 0 0 1 ${x0} ${y1 - r} V${y1 - l}`, K.cyan, 1.8);
}
const SX = 1290, SX1 = 1584;  // the column beside it
function radar(d) {
  const R = RADAR, c = d.current, img = (h) => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}"/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}"/></clipPath>` + screen(R, "#18202f") + img(d.radarBaseHref) + img(d.radarHref) +
    label(SX, 54, 28, K.cyan, "Radar") + text(SX, 84, 19, K.sub, d.radarTime ? `As of ${d.radarTime}` : "NOAA reflectivity") + neon(SX - 4, 216, 134, deg(c.temp)) + label(SX, 264, 25, K.cyan, fit(up(wmo(c.code)[0]), 25, 270)) +
    [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["High", deg(c.hi)], ["Low", deg(c.lo)]].map(([k, v], i) => { const y = 292 + i * 57; return stroke(`M${SX} ${y} H${SX1}`, K.line, 1.5) + label(SX, y + 37, 17, K.sub, k) + text(SX1, y + 40, 32, i === 3 ? K.orange : i === 4 ? K.cyan : K.ice, v, end); }).join("");
}
function space(d) {
  const f = spaceFacts(d), bw = (SX1 - SX) / Math.max(1, f.bars.length), base = 344, now = f.bars.findIndex((b) => b.future);
  return screen(SPACE, "#05060d") + (d.spaceDraws ? "" : text(SPACE.dx + SPACE.dw / 2, H / 2, 26, K.sub, "The 3D view needs newer mirror firmware", mid)) +
    label(SX, 54, 26, K.cyan, "Space weather") + text(SX, 84, 19, f.watch ? LEVEL.warn : K.sub, f.watch || "No storms expected") + neon(SX - 4, 204, 112, f.kp) + label(SX1, 166, 17, K.sub, "Kp index", end) + text(SX1, 202, 27, f.kpColor || K.sub, f.kpWord, end) +
    f.bars.map((b, i) => { const h = Math.max(4, b.kp / 9 * 112); return rect(SX + i * bw, base - h, bw - 3, h, b.color, b.future ? 'fill-opacity="0.45"' : ""); }).join("") + stroke(`M${SX} ${base + 3} H${SX1}`, K.edge, 1.5) +
    (now > 0 ? text(SX, base + 27, 17, K.faint, "Past day") + text(SX1, base + 27, 17, K.faint, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => { const y = 392 + i * 66; return stroke(`M${SX} ${y} H${SX1}`, K.line, 1.5) + label(SX, y + 24, 16, K.sub, k) + text(SX, y + 53, 26, K.ice, fit(v.replace(" nT ", " nanotesla "), 26, SX1 - SX)); }).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };
const FULL = ["radar", "space", "settings", "logs", "wifi", "games", "photos"];  // these fill the height: no line on top

// Settings' tabs, as panes of glass.
export function tabs(list, active) {
  return list.map((t) => {
    const on = t.id === active, d = pane(t.x, t.y, t.w, t.h, 11);
    return `<path d="${d}" fill="${on ? palette.accentDim : K.glass}"${on ? "" : ` stroke="${K.edge}" stroke-width="1.5"`}/>` + (on ? glow(d, K.cyan, 2) : "") + label(t.x + t.w / 2, t.y + 30, 19, on ? K.ice : K.sub, t.label, mid);
  }).join("");
}

// The whole page. body: dashboard.mjs's, for the pages that have none here.
export function render(d, page, hdr, body) {
  const id = page.id, full = FULL.includes(id), np = !full && id !== "music" ? d.np : null, rw = np ? 1512 - (STRIP.x + STRIP.w + 34) : 700;
  const left = hdr.mark === "elgringo" ? elgringo(X0, { ...palette }) : label(X0, 58, 24, K.cyan, hdr.left);
  return `<defs>${defs}</defs>${rect(0, 0, W, H, K.black)}` + (id === "clock" ? pages.clock(d) : rect(RAIL_W, 0, W - RAIL_W, 110, "url(#sky)") + grid()) + (full ? "" : left + text(1512, 57, 19, K.faint, fit(hdr.right || "", 19, rw), end) + header(np)) +
    gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) + (id === "clock" ? "" : pages[id] ? pages[id](d) : body()) + rail(id) + usage(d.claude);
}
