// The Winamp skin: the late-90s player. Beveled slate windows, green light in black wells, the
// equalizer as the Hourly page, the analyzer as the rain chance, and a visualizer the mirror draws
// where the album art would be (client/viz.c). It really whips the llama's ass.
// Picked on Settings > Display (FONTS in dashboard.mjs). Everything that can be tapped stays where
// the standard skin has it. The mirror's side is client/skin.c. Drawn from scratch, llama included;
// the letters are Jersey 10 (OFL).
import { W, H, RAIL_W, PAGES, RADAR, SPACE, STRIP, LIST, NP, stripButtons, musicButtons, musicBox, launchTiles, LAUNCH,
  esc, icon, navIcon, wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";
import { num, end, mid, deg, rect, line, clamp, lettering, bevel, seg7, seg7Width, pixels, LLAMA, PLAY, PAUSE, SKIP, SHUFFLE, REPEAT, daylight, listNote, musicTrouble, FULL, page as sheet } from "./lookkit.mjs";

const K = { desk: "#0c0d15", face: "#34364c", faceTop: "#43465f", faceLow: "#282a3c", hi: "#6f739a", lo: "#13141f", well: "#040705", led: "#2ff02f", dim: "#0c2a0f", gold: "#e8d27c", goldLow: "#8d7b3f",
  ink: "#eef0fa", sub: "#b9bed8", faint: "#9197b8", key: "#b4b8ca", keyHi: "#f2f4fb", keyLo: "#565a72", glyph: "#1c1e2e", blue: "#2338d8", amber: "#ffb52e", red: "#ff4a3a" };
export const palette = {
  bg0: K.desk, bg1: K.desk, rail: K.desk, card: "#060a07", cardEdge: "#5b5f82",
  ink: K.led, sub: K.sub, faint: K.faint, accent: K.led, accentDim: "#0d3d12", warm: K.amber, cool: K.led, rain: "#4aa8ff",
  listHl: "#4a5cff", maxR: 3, em: 0.42, grow: 1.25, npSize: 26,
  npDigit: (c, x, w, base) => seg7(x + (c === ":" ? 1 : 1.5), base - 21, 21, c, K.led, ""), npWidths: [0.56, 0.3],
  tile: (x, y, s) => bevel(x, y, s, s, K.face, K.hi, K.lo, 3),
  get viz() { const M = musicBox(); return { kind: 1, x: M.artX, y: M.artY + 6, w: M.art, h: M.art - 6 }; },
  knob: { w: 44, h: 26 },
};
export const note = "Whips the llama's ass";  // on its card on the Settings page
const WHIP = "It really whips the llama's ass!";

// Jersey 10's advances, from the space up; it is 14 pixels to 0.75 em, so 28 and 37 are the crisp sizes.
const ADV = [300, 225, 450, 900, 600, 900, 825, 225, 375, 375, 450, 525, 225, 525, 225, 450, 525, 300, 600, 600, 525, 525, 600, 525, 600, 600, 225, 225, 675, 525, 675, 525, 900, 600, 600, 600, 600, 525, 525, 600, 600, 225, 525, 525, 450, 750, 675, 600, 600, 600, 600, 600, 525, 600, 600, 825, 600, 675, 675, 375, 450, 375, 600, 600, 225, 600, 600, 600, 600, 600, 450, 600, 600, 225, 300, 525, 225, 825, 600, 600, 600, 600, 525, 525, 450, 600, 600, 825, 600, 525, 600, 375, 225, 375, 600].map((n) => n * 1000 / 1400);
const { width, fit, text } = lettering(ADV, [482, 375, 430]);
const lit = (c) => (c === LEVEL.ok ? K.led : c);  // the player's own green for "fine"
const up = (s) => String(s ?? "").toUpperCase();
const digits = (x, y, h, s, c = K.led) => seg7(x, y, h, s, c, c === K.led ? K.dim : "#2a1a08");

// ---- the pieces
const defs = `<linearGradient id="body" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${K.faceTop}"/><stop offset="1" stop-color="${K.faceLow}"/></linearGradient>`;
const well = (x, y, w, h) => bevel(x - 2, y - 2, w + 4, h + 4, K.well, K.lo, K.hi, 2);
const key = (x, y, w, h, down) => bevel(x, y, w, h, down ? "#9499b0" : K.key, down ? K.keyLo : K.keyHi, down ? K.keyHi : K.keyLo, 3);
const bars = (x0, x1, y) => x1 - x0 < 14 ? "" : [0, 7].map((o) => rect(x0, y + o, x1 - x0, 2, K.gold) + rect(x0, y + o + 2, x1 - x0, 2, K.goldLow)).join("");
// A window with its title between two pairs of gold lines.
function win(x, y, w, h, title, c = K.ink) {
  const t = up(title), tw = t ? width(t, 28) + 1.5 * t.length : 0, cx = x + w / 2;
  return bevel(x, y, w, h, "url(#body)", K.hi, K.lo, 2) + (t ? bars(x + 10, cx - tw / 2 - 12, y + 11) + bars(cx + tw / 2 + 12, x + w - 10, y + 11) + text(cx + 0.75, y + 25, 28, c, t, `${mid} letter-spacing="1.5"`) : "");
}
// The analyzer: a green to red ladder in every column, dark where it's off, with a peak on top.
let ladders = 0;
function analyzer(x, y, w, h, vals, { gap = 6, seg = 8, peaks = true, zones = false } = {}) {
  const id = `an${ladders++}`, n = vals.length, cw = (w + gap) / n - gap, at = (i) => x + i * (cw + gap);
  const stops = zones ? [[0, "#25c825"], [0.6, K.led], [0.6, LEVEL.warn], [0.85, LEVEL.warn], [0.85, LEVEL.bad], [1, LEVEL.bad]] : [[0, "#1fb81f"], [0.45, "#8fe02a"], [0.7, "#ffd23c"], [1, "#ff4a2a"]];
  const all = (f) => vals.map((v, i) => f(at(i), clamp(v, 0, 1))).join("");
  let cut = "";
  for (let q = y + h - seg; q > y; q -= seg) cut += `M${num(x)} ${num(q)} H${num(x + w)} `;
  return `<linearGradient id="${id}" gradientUnits="userSpaceOnUse" x1="0" y1="${y + h}" x2="0" y2="${y}">${stops.map(([o, c]) => `<stop offset="${o}" stop-color="${c}"/>`).join("")}</linearGradient>
    <path d="${all((q) => `M${num(q)} ${y} h${num(cw)} v${h} h${num(-cw)} Z `)}" fill="url(#${id})" fill-opacity="0.1"/>
    <path d="${all((q, v) => { const t = Math.round(v * h / seg) * seg; return t ? `M${num(q)} ${num(y + h - t)} h${num(cw)} v${num(t)} h${num(-cw)} Z ` : ""; })}" fill="url(#${id})"/>` + line(cut, K.well, 2) +
    (peaks ? all((q, v) => rect(q, y + h - Math.max(seg, Math.round(v * h / seg) * seg) - 5, cw, 3, "#c9cddd")) : "");
}
// A slider lying down: the groove filled to its handle.
function slider(x, y, w, p, c, h = 14) {
  return well(x, y, w, h) + (p > 0 ? rect(x + 2, y + 2, (w - 4) * p, h - 4, c) : "") + handle(x + 20 + (w - 40) * p, y + h / 2, 40, 26);
}
const handle = (cx, cy, w, h) => bevel(cx - w / 2, cy - h / 2, w, h, K.key, K.keyHi, K.keyLo, 3) + (w > h ? rect(cx - 5, cy - h / 2 + 6, 2, h - 12, K.keyLo) + rect(cx + 3, cy - h / 2 + 6, 2, h - 12, K.keyLo) : rect(cx - w / 2 + 6, cy - 1, w - 12, 2, K.keyLo));

// ---- the frame
const X0 = 204, X1 = 1592, TOP = 92, BOT = 592, SLOT = 64;
function rail(active) {  // the playlist: what you're on is picked in blue
  const list = PAGES.map((p, k) => {
    const on = p.id === active, y = 76 + k * SLOT;
    return `<g data-page="${p.id}" style="cursor:pointer">${on ? rect(8, y + 4, 180, 56, K.blue) : ""}${navIcon(p.nav, 18, y + 16, 32, on ? K.ink : K.led)}${text(62, y + 43, 32, on ? K.ink : K.led, p.label)}</g>`;
  }).join("");
  return bevel(0, 0, 196, H, "url(#body)", K.hi, K.lo, 2) + well(8, 76, 180, 514) + list;
}
function usage(c) {  // Claude's two gauges, where the player says kbps and kHz
  const one = (y, tag, w) => {
    if (!w) return "";
    const col = c.age > STALE_S ? K.faint : lit(level(w.pct)), v = Math.round(w.pct), on = Math.round(clamp(v, 0, 100) / 10);
    return text(16, y + 20, 28, K.sub, tag) + Array.from({ length: 10 }, (_, i) => rect(50 + i * 9, y + 3, 7, 17, i < on ? col : "#16221a")).join("") + text(182, y + 20, 28, col, v, end);
  };
  return well(8, 8, 180, 58) + (c ? `<g data-page="claude" style="cursor:pointer">${one(11, "5H", c.five)}${one(38, "7D", c.week)}</g>` : "");
}
function gear(on) {
  const cx = 1560, cy = 46, c = on ? K.led : K.ink;
  const teeth = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, x = Math.cos(a), y = Math.sin(a); return `M${num(cx + x * 10)} ${num(cy + y * 10)} L${num(cx + x * 15)} ${num(cy + y * 15)}`; }).join(" ");
  return bevel(cx - 24, cy - 24, 48, 48, on ? K.well : K.face, on ? K.lo : K.hi, on ? K.hi : K.lo, 3) + line(teeth, c, 5) + `<circle cx="${cx}" cy="${cy}" r="9" fill="none" stroke="${c}" stroke-width="3.4"/>`;
}
const llama = (x, y, k, c = K.led) => pixels(LLAMA, x, y, k, { x: c });
function header(d, id, hdr) {  // the player rolled up to its title bar
  const S = STRIP, left = hdr.mark === "elgringo" ? 236 + 170 : hdr.left ? 236 + width(up(hdr.left), 32) + 1.5 * hdr.left.length : 224, room = 1512 - (S.x + S.w + 30), right = hdr.right ? fit(hdr.right, 28, room) : "";
  return bevel(X0, 6, W - X0 - 6, 80, "url(#body)", K.hi, K.lo, 2) + (hdr.mark === "elgringo" ? elgringo(236, { ...palette, ink: K.ink }) : text(236, 57, 32, K.ink, up(hdr.left), 'letter-spacing="1.5"')) +
    bars(left + 14, S.x - 16, 41) + bars(S.x + S.w + 16, right ? 1512 - width(right, 28) - 14 : 1524, 41) + text(1512, 56, 28, K.sub, right, end) + well(S.x, S.y - 4, S.w, S.h + 8) + strip(id === "music" ? null : d.np);
}
function strip(np) {
  const S = STRIP, cy = S.y + S.h / 2, x0 = S.x + 172, room = S.x + S.w - 12 - x0;
  if (!np) return llama(S.x + 18, S.y - 1, 3) + text(S.x + S.w / 2 + 30, cy + 10, 37, K.led, WHIP, mid);
  const b = stripButtons().map(([act, cx]) => key(cx - 23, cy - 20, 46, 40) + `<path d="${act === "toggle" ? (np.playing ? PAUSE : PLAY)(cx, cy, 1) : SKIP(cx, cy, 0.9, act === "next" ? 1 : -1)}" fill="${K.glyph}"/>`).join("");
  const t = fit(np.track, 32, room), left = room - width(t, 32) - 14, a = np.artist && left > 60 ? fit(np.artist, 32, left) : "";
  return b + text(x0, cy + 9, 32, K.led, t) + (a ? text(x0 + width(t, 32) + 14, cy + 9, 32, K.sub, a) : "");
}

// ---- pages
function weather(d) {
  const c = d.current, hrs = d.hours.slice(0, 12), pops = hrs.map((h) => Math.max(0, h.pop) / 100), none = Math.max(...pops) < 0.05, step = 562 / 12, n = d.days.length, cw = (X1 - X0 - 24 + 8) / n - 8;
  const rain = well(216, 326, 576, 112) + text(224, 348, 28, K.sub, "Rain chance") + (none ? text(784, 348, 28, K.led, "None ahead", end) : "") + analyzer(224, 354, 560, 56, pops, { gap: 8, seg: 7 }) +
    hrs.map((h, i) => (i % 3 === 0 ? text(224 + i * step, 433, 24, K.sub, h.label) : "")).join("");
  const range = [Math.min(...d.days.map((q) => q.lo), c.temp), Math.max(...d.days.map((q) => q.hi), c.temp)], part = (v) => clamp((v - range[0]) / Math.max(1, range[1] - range[0]), 0, 1);
  const side = [["High", c.hi, K.red], ["Low", c.lo, "#3f9bff"]].map(([k, v, col], i) => { const y = 128 + i * 76; return text(1290, y + 25, 32, K.sub, k) + text(1580, y + 26, 46, K.led, deg(v), end) + slider(1292, y + 42, 286, part(v), col); }).join("");
  const stats = [[deg(c.feels), "Feels"], [`${c.hum}%`, "Humidity"], [`${c.wind}`, "mph wind"]].map(([v, k], i) => { const x = 826 + i * 256; return well(x, 384, 112, 54) + text(x + 56, 425, 46, K.led, v, mid) + text(x + 126, 422, 32, K.sub, k); }).join("");
  const days = d.days.map((q, i) => { const x = X0 + 12 + i * (cw + 8), now = i === 0; return well(x, 494, cw, 88) + (now ? rect(x, 494, cw, 88, "#111c70") : "") + text(x + 10, 521, 32, now ? K.ink : K.led, q.dow) + icon(wmo(q.code)[1], x + 6, 524, 56) + text(x + cw - 12, 532, 56, now ? K.ink : K.led, deg(q.hi), end) + text(x + cw - 12, 570, 37, K.sub, deg(q.lo), end); }).join("");
  const t = d.time.hhmm, tw = seg7Width(t, 104), tx = 268;
  return win(X0, TOP, 600, 358, "Time") + well(216, 126, 576, 140) + `<path d="${PLAY(236, 160, 1.1)}" fill="${K.led}"/>` + digits(tx, 144, 104, t) + text(tx + tw + 18, 248, 56, K.led, d.time.ampm) + well(216, 276, 576, 40) + text(226, 307, 37, K.led, up(d.time.dateLine)) + rain +
    win(812, TOP, X1 - 812, 358, "Now") + well(824, 126, 444, 192) + icon(wxIcon(c.code, c.night), 834, 152, 140) + digits(1000, 150, 144, deg(c.temp)) + well(824, 328, X1 - 836, 42) + text(836, 360, 37, K.led, up(wmo(c.code)[0])) + side + stats +
    win(X0, 458, X1 - X0, 134, `Next ${n} days`) + days;
}
function hourly(d) {  // the equalizer: now on the preamp, the hours on the bands
  const hrs = d.hours.slice(0, 12), temps = hrs.map((h) => h.temp), at = (i) => i ? 456 + (i - 1) * 107 : 272, y0 = 322, y1 = 538, mids = (y0 + y1) / 2;
  let lo = Math.min(...temps), hi = Math.max(...temps);
  const widen = Math.max(0, 12 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  const part = (v) => (v - lo) / (hi - lo), ry = hrs.map((h) => 212 - Math.max(0, h.pop) * 0.54);
  const curve = ry.map((y, i) => { if (!i) return `M${at(0)} ${num(y)}`; const a = at(i - 1), b = at(i), m = (a + b) / 2; return `C${num(m)} ${num(ry[i - 1])} ${num(m)} ${num(y)} ${b} ${num(y)}`; }).join(" ");
  const seg = 8, all = (f) => hrs.map((h, i) => f(at(i), part(h.temp))).join("");
  let cut = "", cut0 = "";
  for (let q = y1 - seg; q > y0; q -= seg) cut0 += `M${at(0) - 14} ${q} h28 `, cut += `M${at(1) - 14} ${q} H${at(hrs.length - 1) + 14} `;
  return win(X0, TOP, X1 - X0, BOT - TOP, "Hourly equalizer") + well(216, 126, X1 - 228, 96) + text(228, 150, 28, K.sub, "Rain chance") + line(`M216 212.5 H${X1 - 12}`, "#17401c", 1) +
    `<linearGradient id="eq" gradientUnits="userSpaceOnUse" x1="0" y1="212" x2="0" y2="170"><stop offset="0" stop-color="#2ff02f"/><stop offset="0.5" stop-color="#ffd23c"/><stop offset="1" stop-color="#ff4a2a"/></linearGradient>` + line(curve, "url(#eq)", 3) +
    hrs.map((h, i) => text(at(i), num(ry[i] - 8), 28, h.pop >= 20 ? K.ink : K.faint, `${h.pop || 0}%`, mid)).join("") +
    `<linearGradient id="band" gradientUnits="userSpaceOnUse" x1="0" y1="${y1}" x2="0" y2="${y0}"><stop offset="0" stop-color="#1fb81f"/><stop offset="0.45" stop-color="#9be02a"/><stop offset="0.7" stop-color="#ffd23c"/><stop offset="1" stop-color="#ff4a2a"/></linearGradient>` +
    [y0 + 1, mids, y1 - 1].map((y, i) => line(`M${at(0) + 34} ${y} H${at(0) + 46} M${at(1) - 44} ${y} H${at(hrs.length - 1) + 44}`, "#6f739a", 1.5) + text(364, y + 9, 28, K.sub, deg(Math.round([hi, (hi + lo) / 2, lo][i])), mid)).join("") +
    all((x) => well(x - 14, y0, 28, y1 - y0)) + `<path d="${all((x) => `M${x - 14} ${y0} h28 V${y1} h-28 Z `)}" fill="url(#band)" fill-opacity="0.13"/><path d="${all((x, p) => `M${x - 14} ${num(y1 - p * (y1 - y0))} h28 V${y1} h-28 Z `)}" fill="url(#band)"/>` + line(cut0, K.well, 2) + line(cut, K.well, 2, 'stroke-dasharray="28 79"') +
    hrs.map((h, i) => icon(wxIcon(h.code, h.night), at(i) - 47, 240, 46) + text(at(i) + 2, 278, 37, i ? K.ink : K.led, deg(h.temp)) + handle(at(i), clamp(y1 - part(h.temp) * (y1 - y0), y0 + 10, y1 - 10), 58, 22) + text(at(i), 576, 32, i ? K.led : K.ink, i ? h.label : "NOW", mid)).join("");
}
function clock(d) {
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, t = d.time.hhmm, h = 208, tw = seg7Width(t, h), aw = width(d.time.ampm, 93), x = 220 + (1356 - tw - aw - 30 - 190) / 2, p = daylight(d), cx = 898;
  return win(X0, TOP, X1 - X0, BOT - TOP, "Clock") + well(216, 126, 1364, 256) + digits(x, 150, h, t) + text(x + tw + 30, 358, 93, K.led, d.time.ampm) + llama(x + tw + aw + 74, 214, 8) +
    well(216, 394, 1364, 50) + text(cx, 431, 46, K.led, up(`${d.time.dateLine}  ***  ${WHIP}`), mid) + (p === null ? "" : slider(236, 474, 1324, p, K.amber, 18)) +
    [["Sunrise", s.rise, 236, ""], ["Daylight", s.dayLen, cx, mid], ["Sunset", s.set, 1560, end]].map(([k, v, tx, a]) => text(tx, 536, 28, K.sub, k, a) + text(tx, 576, 46, K.ink, v, a)).join("");
}
function claude(d) {
  const c = d.claude;
  if (!c) return win(X0, TOP, X1 - X0, BOT - TOP, "Claude") + well(216, 126, 1364, 454) + llama(834, 180, 8) + text(898, 420, 56, K.led, "NO USAGE DATA", mid) + text(898, 466, 32, K.sub, "The status line sends it every 30 seconds while Claude Code runs", mid);
  const stale = c.age > STALE_S, gap = 8, w = (X1 - X0 - 2 * gap) / 3, win2 = (q) => q && q.resetIn ? `Resets in ${q.resetIn}, ${q.resetAt}` : "";
  const one = (i, name, pct, zones, sub) => {  // a stereo meter and its number
    const x = X0 + i * (w + gap), v = clamp(pct ?? 0, 0, 100) / 100, s = pct == null ? "\u2014" : String(Math.round(pct)), col = zones && pct != null ? lit(level(pct)) : K.led, dw = seg7Width(s, 136);
    return win(x, TOP, w, 406, name) + well(x + 12, 126, w - 24, 306) + analyzer(x + 28, 142, 98, 274, [v, v], { gap: 8, seg: 10, zones, peaks: false }) +
      seg7(x + w - 82 - dw, 202, 136, s, col, "#141d15") + text(x + w - 28, 338, 56, col, pct == null ? "" : "%", end) + well(x + 12, 444, w - 24, 42) + text(x + w / 2, 474, 32, K.led, fit(sub, 32, w - 40), mid);
  };
  return one(0, "5-hour session", c.five?.pct, true, win2(c.five)) + one(1, "7-day week", c.week?.pct, true, win2(c.week)) + one(2, "Context", c.ctx?.pct, false, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    bevel(X0, 506, X1 - X0, 86, "url(#body)", K.hi, K.lo, 2) + well(216, 520, 1364, 58) + text(232, 562, 37, K.sub, "Model") + text(320, 564, 46, K.led, c.model || "\u2014") + text(1564, 561, 32, stale ? LEVEL.warn : K.sub, c.sample ? "Sample data" : stale ? `Stale, last heard ${ago(c.age)}` : `Live, ${ago(c.age)}`, end);
}
function launch(d) {
  const lp = d.launch, back = win(X0, TOP - 2, X1 - X0, BOT - TOP + 2, "");
  if (!lp || !lp.buttons || !lp.buttons.length) return back + well(216, 104, 1364, 476) + llama(834, 170, 8) + text(898, 400, 56, K.led, "NO LAUNCH PAD YET", mid) + text(898, 446, 32, K.sub, "Install the helper on the Mac: launchpad/install.sh", mid);
  const off = !lp.online;
  return back + launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 6;
    return launchIcon(b, ix, iy, LAUNCH.icon, off) + text(t.x + t.w / 2, iy + LAUNCH.icon + 26, 26, off ? K.faint : K.ink, fit(b.label || b.id, 26, t.w - 4), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), A = M.art, B = NP.bar, trouble = musicTrouble(m);
  const frame = bevel(X0, 90, 1084 - X0, 502, "url(#body)", K.hi, K.lo, 2) + well(M.artX, M.artY + 6, A, A - 6) + bevel(1088, 90, X1 - 1088, 502, "url(#body)", K.hi, K.lo, 2) + listCard(m, d.listMode, d.playlistsOk), lx = M.colX - 14, lw = M.colW + 22;
  const say = (a, b) => frame + llama(M.artX + 85, M.artY + 86, 10) + well(lx, 98, lw, 140) + text(lx + 14, 150, 46, K.led, fit(up(a), 46, lw - 28)) + text(lx + 14, 190, 32, K.led, fit(b, 32, lw - 28)) + text(lx + 14, 224, 28, K.sub, WHIP);
  if (trouble) return say(...trouble);
  const buttons = musicButtons().map(([act, cx, cy]) => {
    if (act === "toggle") return key(cx - 60, cy - 42, 120, 84) + `<path d="${(m.playing ? PAUSE : PLAY)(cx, cy, 2.2)}" fill="${K.glyph}"/>`;
    if (act === "prev" || act === "next") return key(cx - 48, cy - 36, 92, 72) + `<path d="${SKIP(cx - 2, cy, 1.7, act === "next" ? 1 : -1)}" fill="${K.glyph}"/>`;
    const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off";
    return key(cx - 29, cy - 36, 58, 72, on) + line((act === "shuffle" ? SHUFFLE : REPEAT)(cx, cy + 9), K.glyph, 3.2) + rect(cx - 9, cy - 24, 18, 8, on ? K.led : "#3c4a3e") + (act === "repeat" && m.repeat === "track" ? text(cx + 19, cy - 13, 28, K.glyph, "1", mid) : "");
  }).join("");
  if (m.idle) return say("Nothing playing", "Start something on any Spotify device") + buttons;
  const p = m.duration ? clamp(m.progress / m.duration, 0, 1) : 0, live = !d.clientProgress;
  return frame + (d.vizDraws || !m.artHref ? "" : `<image x="${M.artX}" y="${M.artY + 6}" width="${A}" height="${A - 6}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}"/>`) +
    well(lx, 98, lw, 140) + text(lx + 14, 143, 46, K.led, fit(m.track, 46, lw - 28)) + text(lx + 14, 185, 37, K.led, fit(m.artist, 37, lw - 28)) + text(lx + 14, 223, 32, K.sub, fit(m.album, 32, lw - 28)) +
    text(lx, 278, 28, K.sub, m.playing ? "Playing" : "Paused") + text(lx + lw, 278, 28, K.sub, fit(m.device ? `on ${m.device}` : "", 28, 240), end) + buttons +
    well(B.x, B.y, B.w, B.h) + (live ? handle(B.x + 22 + (B.w - 44) * p, B.y + B.h / 2, 44, 26) + seg7(B.x + 2, NP.clock.y - 21, 21, mmss(m.progress), K.led, "") : "") + seg7(B.x + B.w - seg7Width(mmss(m.duration), 21), NP.clock.y - 21, 21, mmss(m.duration), K.sub, "");
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", word = pls ? "Back" : "Playlists", ww = width(word, 32) + 30, x1 = L.x + L.w, none = listNote(m, mode, plsOk);
  return well(L.x, L.y + 58, L.w, L.h - 58) + text(L.x + 12, L.y + 40, 37, K.ink, fit(up(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist"), 37, L.w - ww - 34)) + key(x1 - ww - 4, L.y + 8, ww, 42) + text(x1 - 4 - ww / 2, L.y + 39, 32, K.glyph, word, mid) + (none ? text(L.x + L.w / 2, L.y + L.h / 2 + 20, 28, K.led, none, mid) : "");
}
const SX = 1296, SX1 = 1580;
const side = (R, title, sub, c = K.sub) => bevel(X0, 4, R.dx + R.dw + 14 - X0, 592, "url(#body)", K.hi, K.lo, 2) + bevel(1280, 4, 316, 592, "url(#body)", K.hi, K.lo, 2) + text(SX, 48, 37, K.ink, up(title), 'letter-spacing="1"') + text(SX, 82, 26, c, fit(sub, 26, 250));
function radar(d) {
  const R = RADAR, c = d.current, img = (h) => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}"/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}"/></clipPath>` + side(R, "Radar", d.radarTime ? `As of ${d.radarTime}` : "NOAA reflectivity") + `<rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}" fill="#18202f"/>` + img(d.radarBaseHref) + img(d.radarHref) +
    well(SX, 98, SX1 - SX, 116) + digits(SX + 16, 114, 84, deg(c.temp)) + well(SX, 226, SX1 - SX, 42) + text(SX + 10, 258, 37, K.led, fit(up(wmo(c.code)[0]), 37, SX1 - SX - 20)) +
    [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind mph", c.wind], ["High", deg(c.hi)], ["Low", deg(c.lo)]].map(([k, v], i) => { const y = 284 + i * 61; return text(SX, y + 36, 32, K.sub, k) + well(SX1 - 112, y, 112, 48) + text(SX1 - 56, y + 40, 46, K.led, v, mid); }).join("");
}
function space(d) {
  const f = spaceFacts(d), n = Math.max(1, f.bars.length), bw = (SX1 - SX - 12) / n, y0 = 210, bh = 118, now = f.bars.findIndex((b) => b.future);
  let cut = "";
  for (let q = y0 + bh - 7; q > y0; q -= 7) cut += `M${SX} ${q} H${SX1} `;
  return side(SPACE, "Space weather", f.watch || "No storms expected", f.watch ? LEVEL.warn : K.sub) + `<rect x="${SPACE.dx}" y="${SPACE.dy}" width="${SPACE.dw}" height="${SPACE.dh}" rx="${SPACE.r}" fill="#05060d"/>` + (d.spaceDraws ? "" : text(SPACE.dx + SPACE.dw / 2, H / 2, 37, K.led, "The 3D view needs newer mirror firmware", mid)) +
    well(SX, 98, SX1 - SX, 90) + digits(SX + 14, 110, 66, f.kp) + text(SX1 - 12, 134, 28, K.sub, "Kp index", end) + text(SX1 - 12, 170, 37, lit(f.kpColor) || K.sub, f.kpWord, end) + well(SX, 202, SX1 - SX, 134) +
    f.bars.map((b, i) => { const h = Math.max(7, Math.round(clamp(b.kp / 9, 0, 1) * bh / 7) * 7); return rect(SX + 6 + i * bw, y0 + bh - h, bw - 3, h, lit(b.color), b.future ? 'fill-opacity="0.5"' : ""); }).join("") + line(cut, K.well, 2) + (now > 0 ? text(SX, 362, 28, K.sub, "Past day") + text(SX1, 362, 28, K.sub, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => { const y = 374 + i * 71; return text(SX, y + 20, 28, K.sub, k) + well(SX, y + 28, SX1 - SX, 36) + text(SX + 10, y + 56, 32, K.led, fit(v.replace(" nT ", " nanotesla "), 32, SX1 - SX - 20)); }).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };

// Settings' tabs: buttons, the open one pushed in and lit.
export function tabs(list, active) {
  return list.map((t) => { const on = t.id === active; return bevel(t.x, t.y, t.w, t.h, on ? K.well : K.face, on ? K.lo : K.hi, on ? K.hi : K.lo, 3) + text(t.x + t.w / 2, t.y + 34, 32, on ? K.led : K.ink, t.label, mid); }).join("");
}

// The pages all looks share have their sizes made for wider letters.
function grown(svg) {  // not the log's fixed columns
  const at = svg.indexOf("JetBrains"), z = at < 0 ? svg.length : at;
  return svg.slice(0, z).replace(/font-size="([\d.]+)"/g, (_, n) => `font-size="${num(n * 1.36)}"`) + svg.slice(z);
}
// The whole page. body: dashboard.mjs's, for the pages that have none here.
export function render(d, page, hdr, body) {
  const id = page.id, full = FULL.includes(id);
  ladders = 0;
  return `<defs>${defs}</defs>${sheet(K.desk)}` + (full ? "" : header(d, id, hdr)) + (pages[id] ? pages[id](d) : bevel(X0, 4, W - X0 - 4, 592, "url(#body)", K.hi, K.lo, 2) + grown(body())) + gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) + rail(id) + usage(d.claude);
}
