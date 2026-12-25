// The Pip-Boy skin: a wrist computer after the war. One green phosphor on black, scan lines, a line
// that breaks around the open tab, rows that light up whole. The mirror turns its 3D scene, the map
// and what it draws itself to the same phosphor (client/skin.c, mono). Picked on Settings > Display
// (FONTS in dashboard.mjs). Everything that can be tapped stays where the standard skin has it.
// Drawn from scratch; the letters are Share Tech Mono (OFL), here under the name Dash Terminal.
import { W, H, RAIL_W, PAGES, RADAR, SPACE, STRIP, LIST, NP, stripButtons, musicButtons, musicBox, launchTiles, LAUNCH,
  esc, navIcon, wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";
import { num, end, mid, deg, rect, line, clamp, lettering, wxLines, PLAY, PAUSE, SKIP, SHUFFLE, REPEAT, daylight, listNote, musicTrouble, FULL, page as sheet } from "./lookkit.mjs";

const K = { bg: "#020b06", glass: "#05170d", seg: "#0c351e", edge: "#177a45", line: "#0f5530", ink: "#4dffa0", sub: "#23d873", faint: "#1cad5c", ghost: "#0a2b18", warn: "#ffc83d" };
export const palette = {
  bg0: K.bg, bg1: K.bg, rail: K.bg, card: K.glass, cardEdge: K.edge,
  ink: K.ink, sub: K.sub, faint: K.faint, accent: K.ink, accentDim: K.seg, warm: K.ink, cool: K.ink, rain: K.sub,
  btnOn: K.ink, btnOnEdge: K.ink, btnOnText: K.bg,
  maxR: 3, em: 0.55, npSize: 24, npWidths: [0.56, 0.56],
  tile: (x, y, s) => rect(x + 2, y + 2, s - 4, s - 4, K.glass, `stroke="${K.edge}" stroke-width="2"`) + corners(x, y, s, s, 14, K.ink),
  logoFx: 'filter="url(#phos)"', phosphor: true,
  get viz() { const M = musicBox(); return { kind: 2, x: M.barX, y: 430, w: M.barW, h: 40 }; },
};
export const note = "Fallout";  // on its card on the Settings page

const { width, fit, text } = lettering(540);
const up = (s) => String(s ?? "").toUpperCase();
const lit = (c) => (c === LEVEL.ok ? K.ink : c);
const label = (x, y, size, c, s, more = "") => text(x, y, size, c, up(s), more);
const corners = (x, y, w, h, l, c, sw = 2.5) => line(`M${num(x)} ${num(y + l)} V${num(y)} H${num(x + l)} M${num(x + w - l)} ${num(y)} H${num(x + w)} V${num(y + l)} M${num(x + w)} ${num(y + h - l)} V${num(y + h)} H${num(x + w - l)} M${num(x + l)} ${num(y + h)} H${num(x)} V${num(y + h - l)}`, c, sw);
// Big letters with the glow of a tube.
const tube = (x, y, size, s, more = "") => { const at = `x="${num(x)}" y="${num(y)}" font-size="${size}" ${more}`, t = esc(s); return `<text ${at} fill="none" stroke="#1aff80" stroke-width="${num(size * 0.1)}" stroke-opacity="0.07" stroke-linejoin="round">${t}</text><text ${at} fill="none" stroke="#1aff80" stroke-width="${num(size * 0.05)}" stroke-opacity="0.13" stroke-linejoin="round">${t}</text><text ${at} fill="${K.ink}">${t}</text>`; };
const wx = (key, x, y, s, c = K.ink, fill = K.bg) => wxLines(key, x, y, s, { sun: c, moon: c, cloud: c, fill, rain: c, snow: c, bolt: c, fog: c });
// A bar in steps.
function steps(x, y, w, h, p, c, n = Math.round(w / 9)) {
  const s = w / n, on = Math.round(clamp(p, 0, 1) * n), run = (a, b) => { let d = ""; for (let i = a; i < b; i++) d += `M${num(x + i * s)} ${y} h${num(s - 2.5)} v${h} h${num(2.5 - s)} Z `; return d; };
  return `<path d="${run(on, n)}" fill="${K.ghost}"/>` + (on ? `<path d="${run(0, on)}" fill="${c}"/>` : "");
}

// ---- the frame
const X0 = 236, X1 = 1576;
const defs = `<filter id="phos" x="0" y="0" width="1" height="1" color-interpolation-filters="sRGB"><feColorMatrix type="matrix" values=".07 .14 .03 0 0  .36 .7 .14 0 .02  .2 .4 .08 0 .01  0 0 0 1 0"/></filter>`;
const scan = () => { let d = ""; for (let y = 1; y < H; y += 3) d += `M0 ${y}.5 H${W} `; return line(d, "#000", 1, 'stroke-opacity="0.34"'); };
function rail(active) {
  return line(`M190 0 V${H}`, K.line, 2) + PAGES.map((p, k) => {
    const on = p.id === active, y = 76 + k * 64, c = on ? K.bg : K.sub;
    return `<g data-page="${p.id}" style="cursor:pointer">${on ? rect(10, y + 6, 170, 52, K.ink) : ""}${navIcon(p.nav, 20, y + 16, 32, c)}${text(64, y + 41, 25, c, up(p.label))}</g>`;
  }).join("");
}
function usage(c) {
  const one = (y, tag, w) => w ? text(12, y + 17, 20, K.sub, tag) + steps(40, y + 3, 90, 14, w.pct / 100, c.age > STALE_S ? K.faint : lit(level(w.pct)), 10) + text(180, y + 17, 20, c.age > STALE_S ? K.faint : lit(level(w.pct)), Math.round(w.pct), end) : "";
  return c ? `<g data-page="claude" style="cursor:pointer">${one(14, "5H", c.five)}${one(42, "7D", c.week)}</g>` : "";
}
function gear(on) {
  const cx = 1560, cy = 46, c = on ? K.ink : K.sub;
  const teeth = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, x = Math.cos(a), y = Math.sin(a); return `M${num(cx + x * 11)} ${num(cy + y * 11)} L${num(cx + x * 17)} ${num(cy + y * 17)}`; }).join(" ");
  return line(teeth, c, 6) + `<circle cx="${cx}" cy="${cy}" r="10" fill="none" stroke="${c}" stroke-width="4"/>`;
}
const TAB = { weather: "STAT", hourly: "DATA", clock: "DATA", launch: "ITEMS", music: "RADIO", claude: "PERKS" };
function header(d, id, hdr) {  // the line under the tabs, open around the one you're in
  const S = STRIP, y = 86, t = TAB[id] || "DATA", mark = hdr.mark === "elgringo", w = mark ? 182 : width(t, 34), x0 = X0 - 14, x1 = X0 + w + 14, np = id === "music" ? null : d.np;
  const room = 1512 - (S.x + S.w + 24), left = np ? S.x - 20 - x1 - 18 : 420;
  return line(`M204 ${y} H${x0} V54 h8 M${x1 - 8} 54 h8 V${y} H${W}`, K.edge, 2.5) + (mark ? elgringo(X0, { ...palette }) : text(X0, 62, 34, K.ink, t) + text(x1 + 18, 60, 22, K.sub, fit(id === "claude" ? "CLAUDE" : up(hdr.left), 22, left))) + text(1512, 60, 20, K.faint, fit(hdr.right || "", 20, np ? room : 420), end) + (np ? strip(np) : "");
}
function strip(np) {
  const S = STRIP, cy = S.y + S.h / 2 - 2, x0 = S.x + 172, room = S.x + S.w - 12 - x0;
  const b = stripButtons().map(([act, cx]) => act === "toggle" ? rect(cx - 21, cy - 20, 42, 40, K.ink) + `<path d="${(np.playing ? PAUSE : PLAY)(cx, cy, 1)}" fill="${K.bg}"/>` : `<path d="${SKIP(cx, cy, 1, act === "next" ? 1 : -1)}" fill="${K.sub}"/>`).join("");
  const t = fit(np.track, 21, room), left = room - width(t, 21) - 14, a = np.artist && left > 70 ? fit(np.artist, 21, left) : "";
  return corners(S.x, cy - 26, S.w, 52, 12, K.edge) + b + text(x0, cy + 7, 21, K.ink, t) + (a ? text(x0 + width(t, 21) + 14, cy + 7, 21, K.faint, a) : "");
}
// The row of boxes along the bottom: [label, value, share for a bar or null, weight]
function footer(cells, y = 536, h = 48) {
  const all = cells.reduce((n, c) => n + (c[3] || 1), 0), room = X1 - X0 + 20 - 6 * (cells.length - 1);
  let x = X0 - 10;
  return cells.map(([k, v, p, wt]) => {
    const w = room * (wt || 1) / all, g = rect(x, y, w, h, K.seg) + label(x + 14, y + 32, 22, K.sub, k) + (p == null ? text(x + w - 14, y + 34, 30, K.ink, v, end) : steps(x + 28 + width(k, 22), y + 14, w - 56 - width(k, 22) - width(v, 30), h - 28, p, K.ink) + text(x + w - 14, y + 34, 30, K.ink, v, end));
    x += w + 6;
    return g;
  }).join("");
}

// ---- pages
function weather(d) {
  const c = d.current, t = d.time.hhmm, hrs = d.hours.slice(0, 12), bw = 45, none = Math.max(...hrs.map((h) => h.pop)) < 5, lo = Math.min(...d.days.map((q) => q.lo)), hi = Math.max(...d.days.map((q) => q.hi)), span = Math.max(1, hi - lo);
  const rain = label(X0, 358, 20, K.sub, "Rain chance") + (none ? label(X0 + 12 * bw, 358, 20, K.faint, "None ahead", end) : "") + line(`M${X0} 480 H${X0 + 12 * bw}`, K.edge, 2) +
    hrs.map((h, i) => { const n = Math.round(Math.max(0, h.pop) / 10), x = X0 + i * bw; let s = ""; for (let q = 0; q < n; q++) s += `M${x + 2} ${476 - q * 9} h${bw - 8} v-6 h${8 - bw} Z `; return (s ? `<path d="${s}" fill="${K.ink}"/>` : "") + (i % 3 === 0 ? text(x, 508, 20, K.faint, up(h.label)) : ""); }).join("");
  const rows = d.days.slice(0, 6).map((q, i) => {
    const y = 104 + i * 69, on = i === 0, k = on ? K.bg : K.ink, x = 1180, a = x + 186 + (q.lo - lo) / span * 90, b = x + 186 + (q.hi - lo) / span * 90;
    return (on ? rect(x - 14, y, X1 - x + 14 + 10, 60, K.ink) : line(`M${x - 14} ${y + 64.5} H${X1 + 10}`, K.line, 1.5)) + label(x, y + 39, 26, k, q.dow) + wx(wmo(q.code)[1], x + 82, y + 4, 54, k, on ? K.ink : K.bg) + text(x + 182, y + 39, 24, on ? K.bg : K.sub, deg(q.lo), end) + rect(a + 6, y + 24, Math.max(8, b - a), 12, on ? K.bg : K.sub) + text(X1, y + 41, 32, k, deg(q.hi), end);
  }).join("");
  const mx = 826;
  return tube(X0 - 6, 254, 190, t) + text(X0 + width(t, 190) + 8, 254, 46, K.sub, d.time.ampm) + label(X0, 308, 30, K.ink, d.time.dateLine) + rain +
    corners(mx, 106, 312, 402, 26, K.edge) + wx(wxIcon(c.code, c.night), mx + 88, 112, 136) + tube(mx + 156, 372, 140, deg(c.temp), mid) + text(mx + 156, 416, 26, K.ink, fit(up(wmo(c.code)[0]), 26, 296), mid) + text(mx + 156, 474, 30, K.sub, `H ${deg(c.hi)}  L ${deg(c.lo)}`, mid) + rows +
    footer([["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`, c.hum / 100, 2.2], ["Wind", `${c.wind} mph`]]);
}
function hourly(d) {
  const hrs = d.hours.slice(0, 12), n = hrs.length, cw = (X1 - X0) / n, temps = hrs.map((h) => h.temp), at = (i) => X0 + (i + 0.5) * cw, y0 = 246, y1 = 416;
  let lo = Math.min(...temps), hi = Math.max(...temps);
  const widen = Math.max(0, 10 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  const ty = temps.map((t) => y1 - 14 - (t - lo) / (hi - lo) * (y1 - y0 - 40)), d0 = ty.map((y, i) => `${i ? "L" : "M"}${num(at(i))} ${num(y)}`).join(" ");
  let tick = "";
  for (let i = 0; i <= 48; i++) tick += `M${num(X0 + i * (X1 - X0) / 48)} ${y1 + 10} v${i % 4 ? 7 : 14} `;
  return hrs.map((h, i) => { const on = i === 0, m = at(i); return (on ? rect(m - 46, 102, 92, 32, K.ink) : "") + text(m, 127, 25, on ? K.bg : K.sub, up(h.label), mid) + wx(wxIcon(h.code, h.night), m - 30, 140, 60); }).join("") +
    line(hrs.map((_, i) => `M${num(at(i))} ${num(ty[i] + 12)} V${y1 + 8}`).join(" "), K.line, 1.5, 'stroke-dasharray="4 6"') + line(tick, K.edge, 2) + line(`M${X0} ${y1 + 9} H${X1}`, K.edge, 2.5) + line(d0, "#1aff80", 14, 'stroke-opacity="0.12" stroke-linejoin="round"') + line(d0, K.ink, 3.5, 'stroke-linejoin="round"') +
    hrs.map((h, i) => rect(at(i) - 6, ty[i] - 6, 12, 12, K.ink) + text(at(i) + 6, ty[i] - 18, 34, K.ink, deg(h.temp), mid)).join("") + label(X0, 470, 20, K.sub, "Rain chance") +
    hrs.map((h, i) => steps(at(i) - 44, 484, 88, 22, Math.max(0, h.pop) / 100, K.ink, 10) + text(at(i), 536, 24, h.pop >= 20 ? K.ink : K.faint, `${h.pop || 0}%`, mid)).join("") + line(`M${X0 - 10} 560 H${X1 + 10}`, K.edge, 2.5);
}
// What is left of the city, x from 200, y up from the ground.
const RUINS = "M200 0 V-46 H236 V-80 H262 V-64 L276 -72 V-30 H300 V-118 L312 -110 L322 -126 L338 -120 V-40 H366 V-22 H410 V-92 H424 V-104 H436 V-92 H452 L460 -80 L470 -86 V-34 H506 V-14 H560 V-58 L578 -66 L590 -52 L604 -60 V-20 H650 V-8 H1130 V-26 H1168 V-74 L1180 -84 L1196 -70 V-96 H1222 V-36 H1250 V-142 L1262 -134 L1274 -150 L1290 -140 V-60 H1318 V-30 H1352 V-88 H1366 V-120 H1372 V-88 H1396 L1408 -72 V-28 H1446 V-52 H1476 V-110 L1492 -118 L1508 -100 V-44 H1540 V-66 H1572 V-24 H1600 V0 Z";
const pylon = (x, y, h) => `M${x - h * 0.16} ${y} L${x} ${y - h} L${x + h * 0.16} ${y} M${x - h * 0.24} ${y - h * 0.78} H${x + h * 0.24} M${x - h * 0.18} ${y - h * 0.6} H${x + h * 0.18} M${x - h * 0.1} ${y - h * 0.38} L${x + h * 0.13} ${y - h * 0.16} M${x + h * 0.1} ${y - h * 0.38} L${x - h * 0.13} ${y - h * 0.16}`;
function clock(d) {
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, t = d.time.hhmm, size = 300, tw = width(t, size), aw = width(d.time.ampm, 78), cx = 896, x = cx - (tw + aw + 18) / 2, g = 520, p = daylight(d);
  const wires = `M690 ${g - 70} Q770 ${g - 48} 850 ${g - 70} Q930 ${g - 48} 1010 ${g - 70} M722 ${g - 70} Q802 ${g - 46} 882 ${g - 70} Q962 ${g - 46} 1042 ${g - 70}`;
  return `<path d="${RUINS}" transform="translate(0 ${g}) scale(1 0.7)" fill="#0a2b18" stroke="${K.line}" stroke-width="2"/>` + line([706, 866, 1026].map((q) => pylon(q, g, 92)).join(" ") + wires, K.edge, 2) + rect(200, g, W - 200, 2.5, K.edge) + label(cx, 142, 34, K.ink, d.time.dateLine, mid) + tube(x, 390, size, t) + text(x + tw + 18, 390, 78, K.sub, d.time.ampm) +
    footer([["Sunrise", up(s.rise)], ["Daylight", s.dayLen, p, 1.9], ["Sunset", up(s.set)]]);
}
function claude(d) {
  const c = d.claude;
  if (!c) return corners(566, 200, 660, 220, 30, K.edge) + text(896, 300, 50, K.ink, "PLEASE STAND BY", mid) + text(896, 350, 22, K.sub, "No usage data yet. The status line sends it", mid) + text(896, 380, 22, K.sub, "every 30 seconds while Claude Code runs.", mid);
  const stale = c.age > STALE_S, win = (w) => w && w.resetIn ? `Resets in ${w.resetIn}, ${w.resetAt}` : "";
  const one = (i, name, pct, col, sub) => {
    const y = 110 + i * 138;
    return label(X0, y + 34, 32, K.ink, name) + text(X0 + width(name, 32) + 34, y + 33, 22, K.sub, sub) + steps(X0, y + 54, 1110, 46, (pct ?? 0) / 100, col, 74) + tube(X1 + 4, y + 101, 100, pct == null ? "\u2014" : `${Math.round(pct)}%`, end).replace(new RegExp(`fill="${K.ink}"`), `fill="${col}"`) + (i < 2 ? line(`M${X0 - 10} ${y + 122} H${X1 + 10}`, K.line, 1.5) : "");
  };
  return one(0, "5-hour session", c.five?.pct, lit(level(c.five?.pct ?? 0)), win(c.five)) + one(1, "7-day week", c.week?.pct, lit(level(c.week?.pct ?? 0)), win(c.week)) + one(2, "Context", c.ctx?.pct, K.ink, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    footer([["Model", c.model || "\u2014"], [c.sample ? "Sample data" : stale ? "Stale" : "Live", c.sample ? "" : ago(c.age)]]);
}
function launch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) return corners(566, 200, 660, 220, 30, K.edge) + text(896, 300, 50, K.ink, "PLEASE STAND BY", mid) + text(896, 350, 22, K.sub, "No launch pad yet. Install the helper", mid) + text(896, 380, 22, K.sub, "on the Mac: launchpad/install.sh", mid);
  const off = !lp.online;
  return launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 8;
    return launchIcon(b, ix, iy, LAUNCH.icon, off) + text(t.x + t.w / 2, iy + LAUNCH.icon + 22, 18, off ? K.faint : K.ink, fit(b.label || b.id, 18, t.w - 4), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), A = M.art, B = NP.bar, card = listCard(m, d.listMode, d.playlistsOk), trouble = musicTrouble(m), y0 = 100, h = A - 14, V = palette.viz;
  const empty = rect(M.artX, y0, A, h, K.glass) + navIcon("music", M.artX + A / 2 - 60, y0 + h / 2 - 60, 120, K.edge), frame = corners(M.artX - 6, y0 - 6, A + 12, h + 12, 28, K.ink, 3);
  const say = (a, b) => empty + frame + text(M.colX, 146, 32, K.ink, fit(up(a), 32, M.colW)) + text(M.colX, 184, 20, K.sub, fit(b, 20, M.colW)) + card;
  if (trouble) return say(...trouble);
  const buttons = musicButtons().map(([act, cx, cy]) => {
    if (act === "toggle") return rect(cx - 54, cy - 44, 108, 88, K.ink) + `<path d="${(m.playing ? PAUSE : PLAY)(cx, cy, 2.2)}" fill="${K.bg}"/>`;
    if (act === "prev" || act === "next") return rect(cx - 42, cy - 36, 84, 72, K.glass) + corners(cx - 42, cy - 36, 84, 72, 14, K.sub) + `<path d="${SKIP(cx, cy, 1.6, act === "next" ? 1 : -1)}" fill="${K.ink}"/>`;
    const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off", c = on ? K.bg : K.sub;
    return (on ? rect(cx - 27, cy - 24, 54, 48, K.sub) : "") + line((act === "shuffle" ? SHUFFLE : REPEAT)(cx, cy), c, 3) + (act === "repeat" && m.repeat === "track" ? text(cx + 17, cy - 9, 16, c, "1") : "");
  }).join("");
  if (m.idle) return say("Please stand by", "Nothing playing on any Spotify device") + buttons;
  const p = m.duration ? clamp(m.progress / m.duration, 0, 1) : 0, live = !d.clientProgress;
  return (m.artHref ? `<image x="${M.artX}" y="${y0}" width="${A}" height="${h}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}" filter="url(#phos)"/>` : empty) + frame +
    text(M.colX, 134, 36, K.ink, fit(m.track, 36, M.colW)) + text(M.colX, 176, 27, K.sub, fit(m.artist, 27, M.colW)) + text(M.colX, 212, 21, K.faint, fit(m.album, 21, M.colW)) + buttons +
    (d.vizDraws ? "" : line(`M${V.x} ${V.y + V.h / 2} H${V.x + V.w}`, K.line, 2)) + rect(B.x, B.y, B.w, B.h, K.seg) + (live && p > 0 ? rect(B.x, B.y, Math.max(10, B.w * p), B.h, m.playing ? K.ink : K.sub) + text(B.x, NP.clock.y, 24, K.faint, mmss(m.progress)) : "") + text(B.x + B.w, NP.clock.y, 24, K.faint, mmss(m.duration), end) + card;
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", word = pls ? "BACK" : "PLAYLISTS", ww = width(word, 19) + 26, x1 = L.x + L.w, none = listNote(m, mode, plsOk);
  return rect(L.x, L.y, L.w, L.h, K.glass) + corners(L.x, L.y, L.w, L.h, 22, K.edge) + text(L.x + 22, L.y + 38, 23, K.ink, fit(up(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist"), 23, L.w - ww - 58)) + rect(x1 - ww - 14, L.y + 13, ww, 34, K.sub) + text(x1 - 14 - ww / 2, L.y + 37, 19, K.bg, word, mid) + line(`M${L.x + 14} ${L.y + 59} H${x1 - 14}`, K.edge, 2) + (none ? text(L.x + L.w / 2, L.y + L.h / 2 + 20, 19, K.faint, none, mid) : "");
}
const SX = 1290, SX1 = 1584;
const box = (R, fill) => `<rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}" fill="${fill}"/>` + corners(R.dx - 7, R.dy - 7, R.dw + 14, R.dh + 14, 60, K.sub, 3);
const rows = (list, y, step) => list.map(([k, v], i) => line(`M${SX} ${y + i * step} H${SX1}`, K.line, 1.5) + label(SX, y + 38 + i * step, 21, K.sub, k) + text(SX1, y + 40 + i * step, 31, K.ink, v, end)).join("");
function radar(d) {
  const R = RADAR, c = d.current, img = (h, fx = "") => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}" ${fx}/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}"/></clipPath>` + box(R, K.glass) + (d.radarBaseHref ? img(d.radarBaseHref, 'filter="url(#phos)"') : "") + img(d.radarHref) +
    text(SX, 56, 32, K.ink, "LOCAL MAP") + text(SX, 86, 20, K.sub, d.radarTime ? `Radar as of ${d.radarTime}` : "NOAA radar") + tube(SX - 4, 214, 130, deg(c.temp)) + text(SX, 262, 26, K.ink, fit(up(wmo(c.code)[0]), 26, SX1 - SX)) +
    rows([["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["High", deg(c.hi)], ["Low", deg(c.lo)]], 290, 58);
}
function space(d) {  // the Kp index on a geiger counter's dial
  const f = spaceFacts(d), kp = parseFloat(f.kp), cx = 1437, cy = 224, r = 104, ang = (k) => Math.PI * (1 - clamp(k, 0, 9) / 9), pt = (k, q) => `${num(cx + q * Math.cos(ang(k)))} ${num(cy - q * Math.sin(ang(k)))}`, arc = (a, b, q) => `M${pt(a, q)} A${q} ${q} 0 0 1 ${pt(b, q)}`;
  const bw = (SX1 - SX) / Math.max(1, f.bars.length), base = 376, now = f.bars.findIndex((b) => b.future);
  return box(SPACE, "#020604") + (d.spaceDraws ? "" : text(SPACE.dx + SPACE.dw / 2, H / 2, 26, K.sub, "The 3D view needs newer mirror firmware", mid)) + text(SX, 50, 27, K.ink, "SPACE WEATHER") + text(SX, 80, 18, f.watch ? K.warn : K.sub, fit(f.watch || "No storms expected", 18, 250)) +
    line(arc(0, 4, r), K.ink, 9) + line(arc(4.05, 5, r), LEVEL.warn, 9) + line(arc(5.05, 9, r), LEVEL.bad, 9) + line(Array.from({ length: 10 }, (_, k) => `M${pt(k, r - 9)} L${pt(k, r - 20)}`).join(" "), K.sub, 2.5) +
    (isNaN(kp) ? "" : line(`M${cx} ${cy} L${pt(kp, r - 14)}`, K.ink, 4, 'stroke-linecap="round"')) + `<circle cx="${cx}" cy="${cy}" r="8" fill="${K.ink}"/>` + text(SX, cy + 32, 34, lit(f.kpColor) || K.sub, `KP ${f.kp}`) + text(SX1, cy + 32, 24, lit(f.kpColor) || K.sub, up(f.kpWord), end) +
    f.bars.map((b, i) => { const h = Math.max(4, clamp(b.kp / 9, 0, 1) * 96); return rect(SX + i * bw, base - h, bw - 3, h, lit(b.color), b.future ? 'fill-opacity="0.5"' : ""); }).join("") + rect(SX, base + 2, SX1 - SX, 2, K.edge) + (now > 0 ? text(SX, base + 25, 17, K.faint, "Past day") + text(SX1, base + 25, 17, K.faint, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => { const y = 408 + i * 58; return line(`M${SX} ${y} H${SX1}`, K.line, 1.5) + label(SX, y + 22, 18, K.sub, k) + text(SX, y + 49, 25, K.ink, fit(v.replace(" nT ", " nanotesla "), 25, SX1 - SX)); }).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };

// Settings' tabs: the open one lit whole.
export function tabs(list, active) {
  return list.map((t) => { const on = t.id === active; return (on ? rect(t.x, t.y, t.w, t.h, K.ink) : rect(t.x + 1, t.y + 1, t.w - 2, t.h - 2, K.glass, `stroke="${K.edge}" stroke-width="2"`)) + text(t.x + t.w / 2, t.y + 31, 22, on ? K.bg : K.ink, up(t.label), mid); }).join("");
}

// The whole page. body: dashboard.mjs's, for the pages that have none here. No scan lines there: the
// mirror recolors its buttons and draws its lists over it.
export function render(d, page, hdr, body) {
  const id = page.id, full = FULL.includes(id);
  return `<defs>${defs}</defs>${sheet(K.bg)}` + (full ? "" : header(d, id, hdr)) + (pages[id] ? pages[id](d) : body()) + gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) + rail(id) + usage(d.claude) + (pages[id] ? scan() : "");
}
