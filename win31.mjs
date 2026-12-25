// The Windows for Workgroups skin: 1993, sixteen colors. Program Manager, a spreadsheet for the
// hours, a clock with hands, Setup's progress bars, and a blue screen when something is missing.
// Picked on Settings > Display (FONTS in dashboard.mjs). Everything that can be tapped stays where
// the standard skin has it. The mirror's side is client/skin.c. raster.mjs draws it at half size, with
// no smoothing and the sixteen colors, and doubles it: even coordinates and pure colors stay crisp.
// Drawn from scratch (icons93.mjs); the letters are Liberation Sans as pixels (OFL, tools/make_win93.py).
import { W, H, RAIL_W, PAGES, RADAR, SPACE, STRIP, LIST, NP, stripButtons, musicButtons, musicBox, launchTiles, LAUNCH,
  wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";
import { num, end, mid, deg, rect, line, clamp, lettering, PLAY, PAUSE, SKIP, SHUFFLE, REPEAT, daylight, minutes, listNote, musicTrouble, FULL, page as sheet } from "./lookkit.mjs";
import { width93 } from "./raster.mjs";
import { icon93, big93 } from "./icons93.mjs";

const K = { gray: "#c0c0c0", shade: "#808080", white: "#ffffff", black: "#000000", navy: "#000080", blue: "#0000ff", teal: "#008080", green: "#008000", red: "#ff0000", maroon: "#800000", yellow: "#ffff00", text: "#000000", soft: "#808080" };
export const palette = {
  bg0: K.gray, bg1: K.gray, rail: K.gray, card: K.white, cardEdge: K.shade,
  ink: K.black, sub: K.text, faint: K.black, accent: K.navy, accentDim: "#ffffc0", warm: K.maroon, cool: K.navy, rain: K.blue,
  btnOff: K.gray, btnOffEdge: K.black, btnOffText: K.black, btnOn: K.navy, btnOnEdge: K.black, btnOnText: K.white,
  logBad: K.red, maxR: 3, em: 0.6, npSize: 22, npWidths: [0.545, 0.3], npBold: false, listHl: K.blue,
  tile: (x, y, s) => key(x, y, s, s), box, art: (name, x, y, s) => big93(name, ev(x + s / 2) - 32, ev(y + s / 2) - 32),
  log: { cw: 14, ch: 24, rowh: 24, base: 19, face: "Dash93 M11", size: 22 },
  get viz() { const M = musicBox(); return { kind: 2, x: M.barX, y: 430, w: M.barW, h: 38 }; },
};
export const note = "For Workgroups, 1993";  // on its card on the Settings page

const letters = (bold) => { const k = lettering(500, [500, 500, 500], bold ? 'font-weight="700"' : ""), width = (t, size) => width93(t, size, bold); return { width, text: k.text, fit: (v, size, w) => { let t = String(v ?? ""); if (width(t, size) <= w) return t; while (t && width(`${t}\u2026`, size) > w) t = t.slice(0, -1); return `${t.trimEnd()}\u2026`; } }; };
const { width, fit, text } = letters(true), { text: plain, width: thin, fit: fitThin } = letters(false);
const dark = (c) => (c === LEVEL.ok ? K.green : c === LEVEL.warn ? K.maroon : c === LEVEL.bad ? K.red : c), bright = (c) => (c === LEVEL.ok ? "#00c000" : c === LEVEL.warn ? K.yellow : c === LEVEL.bad ? "#ff0000" : c);

// ---- the pieces. Everything on even coordinates: two units are one of its pixels.
const ev = (v) => 2 * Math.round(v / 2);
const ring = (x, y, w, h, c, t = 2) => `<path d="M${x} ${y} h${w} v${h} h${-w} Z M${x + t} ${y + t} v${h - 2 * t} h${w - 2 * t} v${2 * t - h} Z" fill="${c}"/>`;
const outline = (x, y, w, h, fill = "none", c = K.black) => { x = ev(x), y = ev(y), w = ev(w), h = ev(h); return (fill === "none" ? "" : rect(x, y, w, h, fill)) + (h >= 4 ? ring(x, y, w, h, c) : rect(x, y, w, h, c)); };
const relief = (x, y, w, h, hi, lo, t = 2) => rect(x, y, w, 2, hi) + rect(x, y, 2, h, hi) + rect(x, y + h - 2, w, 2, lo) + rect(x + w - 2, y, 2, h, lo) + (t > 2 ? rect(x + 2, y + h - 4, w - 2, 2, lo) + rect(x + w - 4, y + 2, 2, h - 2, lo) : "");
const key = (x, y, w, h, down) => { x = ev(x), y = ev(y), w = ev(w), h = ev(h); return `<path d="M${x + 2} ${y} H${x + w - 2} V${y + 2} H${x + w} V${y + h - 2} H${x + w - 2} V${y + h} H${x + 2} V${y + h - 2} H${x} V${y + 2} H${x + 2} Z" fill="${K.black}"/>` + rect(x + 2, y + 2, w - 4, h - 4, K.gray) + (down ? rect(x + 2, y + 2, w - 4, 2, K.shade) + rect(x + 2, y + 2, 2, h - 4, K.shade) : relief(x + 2, y + 2, w - 4, h - 4, K.white, K.shade, 4)); };
const field = (x, y, w, h, fill = K.white) => { x = ev(x), y = ev(y), w = ev(w), h = ev(h); return rect(x, y, w, h, fill) + relief(x, y, w, h, K.shade, K.white) + ring(x + 2, y + 2, w - 4, h - 4, K.black); };
// A window: the frame you could drag by, with its corner marks, and the title.
function win(x, y, w, h, title, { fill = K.white, active = true } = {}) {
  const t = 6, c = 34, bar = 28, tx = x + t, ty = y + t, tw = w - 2 * t, my = ty + bar / 2;
  const marks = [[x, y + c, t, 2], [x, y + h - c, t, 2], [x + w - t, y + c, t, 2], [x + w - t, y + h - c, t, 2], [x + c, y, 2, t], [x + w - c, y, 2, t], [x + c, y + h - t, 2, t], [x + w - c, y + h - t, 2, t]].map((q) => rect(...q, K.black)).join("");
  const arrow = (bx, up) => outline(bx, ty, bar, bar, K.gray) + relief(bx + 2, ty + 2, bar - 4, bar - 4, K.white, K.shade) + [0, 1, 2, 3].map((k) => rect(bx + 6 + 2 * k, my + (up ? 2 - 2 * k : 2 * k - 4), 16 - 4 * k - 2, 2, K.black)).join("");
  return outline(x, y, w, h, K.gray) + marks + outline(tx, ty, tw, h - 2 * t, fill) + rect(tx, ty, tw, bar, active ? K.navy : K.white) + ring(tx, ty, tw, bar, K.black) + outline(tx, ty, bar, bar, K.gray) + rect(tx + 8, my, 16, 4, K.shade) + outline(tx + 6, my - 2, 16, 4, K.white) + rect(tx + 8, my - 2, 12, 2, K.white) +
    arrow(tx + tw - 2 * bar + 2, false) + arrow(tx + tw - bar, true) + text(x + w / 2, ty + 21, 20, active ? K.white : K.black, title, mid);
}
// The shared pages' boxes (rrect in dashboard.mjs): buttons if they are gray, or picked; else framed.
function box(x, y, w, h, attrs) {
  const of = (k) => new RegExp(`\\b${k}="([^"]*)"`).exec(attrs)?.[1], fill = of("fill"), edge = of("stroke");
  if (!fill || !edge && fill !== K.gray) return `<rect x="${x}" y="${y}" width="${w}" height="${h}" ${attrs}/>`;
  return fill === K.gray ? key(x, y, w, h) : fill === K.navy ? key(x, y, w, h, true) + rect(ev(x) + 6, ev(y) + 6, ev(w) - 12, ev(h) - 12, K.navy) : outline(x, y, w, h, fill, edge === K.navy ? K.navy : K.black);
}
// Setup's bar: filled from the left, its number turning white where the bar has passed.
let bars = 0;
function progress(x, y, w, h, p, c, s, size = 24) {
  const id = `pb${bars++}`, px = num((w - 4) * clamp(p, 0, 1)), t = (col, clip) => text(x + w / 2, y + h / 2 + size * 0.36, size, col, s, `${mid} clip-path="url(#${clip})"`);
  return field(x, y, w, h) + (px > 0 ? rect(x + 2, y + 2, px, h - 4, c) : "") + (s ? `<clipPath id="${id}a"><rect x="${x}" y="${y}" width="${px + 2}" height="${h}"/></clipPath><clipPath id="${id}b"><rect x="${x + 2 + px}" y="${y}" width="${num(w - px)}" height="${h}"/></clipPath>${t(c === K.yellow ? K.black : K.white, `${id}a`)}${t(K.black, `${id}b`)}` : "");
}
function group(x, y, w, h, title, fill = K.white) {  // a dialog's box with its title in the line
  const tw = title ? ev(width(title, 19)) + 12 : 0;
  return ring(x + 2, y + 2, w, h, K.white) + ring(x, y, w, h, K.shade) + (title ? rect(x + 12, y, tw, 4, fill) : "") + (title ? text(x + 18, y + 7, 19, K.black, title) : "");
}
function blue(title, a, b) {  // when something is missing
  return rect(200, 86, W - 200, H - 86, K.navy) + rect(896 - width(title, 26) / 2 - 16, 190, width(title, 26) + 32, 38, K.gray) + text(896, 218, 26, K.navy, title, mid) + plain(500, 292, 26, K.white, a) + plain(500, 330, 26, K.white, `*  ${b}`) + plain(896, 420, 26, K.white, "Tap anything on the left to continue _", mid);
}
// Weather in sixteen colors, with a black line around everything (100 x 100 box). Shade is a color
// between two of the sixteen, so it comes out dithered.
function wx(name, x, y, s) {
  const w = num((s > 120 ? 400 : 200) / s), ink = `stroke="${K.black}" stroke-width="${w}" stroke-linejoin="round"`, none = "none", at = (dx, dy, z, g) => `<g transform="translate(${dx} ${dy}) scale(${z})">${g}</g>`;
  const rays = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, b = 0.2, p = (q, r) => `${num(50 + r * Math.cos(q))} ${num(50 + r * Math.sin(q))}`; return `M${p(a - b, 25)} L${p(a, 44)} L${p(a + b, 25)} Z`; }).join(" ");
  const M = "M50.3 18 A32 32 0 1 0 78.9 63.7 A27 27 0 0 1 50.3 18 Z", C = "M28 68 a18 18 0 0 1 2 -35 a24 24 0 0 1 45 -3 a16 16 0 0 1 1 38 Z";
  const sun = `<path d="${rays}" fill="${K.yellow}" ${ink}/><circle cx="50" cy="50" r="22" fill="#ffa000"/><circle cx="47" cy="47" r="18" fill="${K.yellow}"/><circle cx="50" cy="50" r="22" fill="none" ${ink}/>`;
  const moon = `<path d="${M}" fill="${K.yellow}"/><path d="M22 60 A32 32 0 0 0 78.9 63.7 A27 27 0 0 1 60 64 A34 34 0 0 1 22 60 Z" fill="#c0a000"/><path d="${M}" fill="none" ${ink}/>`;
  const cloud = (top = K.white, low = "#d0d0d0") => `<path d="${C}" fill="${low}"/><path d="M27 60 a14 14 0 0 1 4 -25 a22 22 0 0 1 42 -3 a14 14 0 0 1 6 24 q-10 6 -24 0 q-14 8 -28 4 Z" fill="${top}"/><path d="${C}" fill="none" ${ink}/>`;
  const drops = (n) => Array.from({ length: n }, (_, i) => `<path d="M${34 + i * 16} 74 l-7 18 h5 l7 -18 Z" fill="${K.blue}"/>`).join(""), gray = () => cloud(K.gray, "#909090");
  const g = { sun, moon, pcloud: at(-6, -10, 0.72, sun) + cloud(), pcloudN: at(-4, -12, 0.72, moon) + cloud(), cloud: cloud("#e8e8e8", "#a8a8a8"), fog: gray() + `<path d="M20 76 h62 v5 h-62 Z M28 87 h46 v5 h-46 Z" fill="${K.shade}"/>`, drizzle: cloud() + drops(2), rain: gray() + drops(3),
    snow: cloud() + [34, 50, 66].map((cx, i) => { const cy = i === 1 ? 88 : 80; return `<path d="M${cx - 5} ${cy - 2} h3 v-3 h4 v3 h3 v4 h-3 v3 h-4 v-3 h-3 Z" fill="${K.blue}"/>`; }).join(""), storm: cloud(K.shade, "#606060") + `<path d="M54 58 l-14 20 h12 l-8 18 l22 -24 h-11 l9 -14 Z" fill="${K.yellow}" ${ink}/>` }[name] || cloud();
  return `<g transform="translate(${num(x)} ${num(y)}) scale(${s / 100})">${g}</g>`;
}

// ---- the frame
const X0 = 204, X1 = 1596;
function rail(active) {  // a list, picked in navy; the first letters underlined, as if there were a keyboard
  return rect(0, 0, 198, H, K.gray) + rect(198, 0, 2, H, K.black) + field(6, 74, 186, 520) + PAGES.map((p, k) => {
    const on = p.id === active, y = 76 + k * 64, c = on ? K.white : K.black, w = ev(width(p.label, 24));
    return `<g data-page="${p.id}" style="cursor:pointer">${icon93(p.nav, 18, y + 16)}${on ? rect(56, y + 16, w + 12, 32, K.navy) : ""}${text(62, y + 40, 24, c, p.label)}${rect(62, y + 44, ev(width(p.label[0], 24)) - 2, 2, c)}</g>`;
  }).join("");
}
function usage(c) {
  const one = (y, tag, w) => {
    if (!w) return "";
    const col = c.age > STALE_S ? K.shade : level(w.pct), v = Math.round(w.pct);
    return text(10, y + 20, 20, K.black, tag) + field(44, y, 92, 26) + (v > 0 ? rect(48, y + 4, ev(84 * clamp(v, 0, 100) / 100), 18, bright(col)) : "") + text(192, y + 20, 20, dark(col), `${v}%`, end);
  };
  return c ? `<g data-page="claude" style="cursor:pointer">${one(8, "5H", c.five)}${one(40, "7D", c.week)}</g>` : "";
}
function gear(on) {
  return key(1536, 22, 48, 48, on) + icon93("gear", 1544, 30, 2, on ? { w: K.yellow, g: K.yellow } : {});
}
function header(d, id, hdr) {  // a toolbar
  const S = STRIP, np = id === "music" ? null : d.np, room = np ? 1512 - (S.x + S.w + 24) : 500;
  return rect(200, 0, W - 200, 86, K.gray) + rect(200, 82, W - 200, 2, K.shade) + rect(200, 84, W - 200, 2, K.black) + (hdr.mark === "elgringo" ? elgringo(222, { ...palette }) : text(222, 56, 28, K.black, hdr.left)) + plain(1512, 55, 20, K.text, fitThin(hdr.right || "", 20, room), end) + (np ? strip(np) : "");
}
function strip(np) {
  const S = STRIP, cy = S.y + S.h / 2, x0 = S.x + 164, room = S.x + S.w - 14 - x0 - 8;
  const b = stripButtons().map(([act, cx]) => key(cx - 23, cy - 22, 46, 44) + `<path d="${act === "toggle" ? (np.playing ? PAUSE : PLAY)(cx, cy, 1) : SKIP(cx, cy, 0.9, act === "next" ? 1 : -1)}" fill="${K.black}"/>`).join("");
  const t = fit(np.track, 20, room), left = room - width(t, 20) - 14, a = np.artist && left > 70 ? fit(np.artist, 20, left) : "";
  return b + field(x0, cy - 22, S.x + S.w - x0, 44) + text(x0 + 10, cy + 7, 20, K.black, t) + (a ? plain(x0 + width(t, 20) + 22, cy + 7, 20, K.text, a) : "");
}

// ---- pages
function weather(d) {  // Program Manager: two windows and a group of icons
  const c = d.current, t = d.time.hhmm, hrs = d.hours.slice(0, 12), bw = 46.5, bx = 224, none = Math.max(...hrs.map((h) => h.pop)) < 5, base = 414;
  const rain = text(bx, 330, 19, K.black, "Rain chance") + (none ? plain(bx + 12 * bw, 330, 19, K.text, "None ahead", end) : "") + line([0.5, 1].map((q) => `M${bx} ${ev(base - q * 66) + 1} h${12 * bw}`).join(" "), K.gray, 2) +
    hrs.map((h, i) => { const n = Math.max(0, h.pop) * 0.66; return (n >= 1 ? outline(Math.round(bx + i * bw) + 5, base - n, 36, n + 1, h.pop >= 50 ? K.blue : K.teal) : "") + (i % 3 === 0 ? plain(bx + i * bw + 5, base + 21, 17, K.text, h.label) : ""); }).join("") + rect(bx, base, 12 * bw, 2, K.black);
  const nx = 812, stats = [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`]].map(([k, v], i) => { const x = nx + 14 + i * 256; return text(x, 376, 19, K.black, k) + field(x, 386, 240, 46) + text(x + 14, 419, 30, K.black, v); }).join("");
  const n = d.days.length, cw = (X1 - X0 - 10) / n;
  const days = d.days.map((q, i) => { const m = X0 + 5 + (i + 0.5) * cw, on = i === 0, w = width(q.dow, 20) + 14; return wx(wmo(q.code)[1], m - 98, 494, 74) + (on ? rect(m - 61 - w / 2, 568, w, 23, K.navy) : "") + text(m - 61, 586, 20, on ? K.white : K.black, q.dow, mid) + text(m, 546, 42, K.black, deg(q.hi)) + plain(m, 581, 27, K.text, deg(q.lo)); }).join("");
  const tw = width(t, 132);
  return win(X0, 90, 594, 356, "Time") + text(222, 246, 132, K.black, t) + text(228 + tw, 246, 44, K.black, d.time.ampm) + text(224, 294, 30, K.navy, d.time.dateLine) + rain +
    win(802, 90, X1 - 802, 356, wmo(c.code)[0]) + wx(wxIcon(c.code, c.night), nx + 14, 142, 190) + text(nx + 226, 310, 176, K.black, deg(c.temp)) + [["High", c.hi, K.red], ["Low", c.lo, K.blue]].map(([k, v, col], i) => { const y = 146 + i * 96; return group(1424, y, 154, 76, k) + outline(1438, y + 24, 16, 40, col) + text(1566, y + 60, 46, K.black, deg(v), end); }).join("") + stats +
    win(X0, 450, X1 - X0, 148, `Next ${n} Days`) + days;
}
function hourly(d) {  // the spreadsheet
  const hrs = d.hours.slice(0, 12), n = hrs.length, x0 = X0 + 8, x1 = X1 - 8, hw = x1 - x0 - n * ev((x1 - x0 - 90) / n), cw = ev((x1 - x0 - 90) / n), at = (i) => x0 + hw + i * cw, temps = hrs.map((h) => h.temp);
  let lo = Math.min(...temps), hi = Math.max(...temps);
  const widen = Math.max(0, 12 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  const ys = [124, 160, 234, 454, 504, 590], cell = (x, y, w, h, s, on) => rect(x, y, w, h, on ? K.navy : K.gray) + (on ? "" : relief(x, y, w - 2, h - 2, K.white, K.shade)) + rect(x + w - 2, y, 2, h, K.black) + rect(x, y + h - 2, w, 2, K.black) + text(x + w / 2, y + h / 2 + 7, 19, on ? K.white : K.black, s, mid);
  let net = ys.slice(2, 5).map((y) => `M${x0 + hw} ${y - 1} H${x1}`).join(" ");
  for (let i = 1; i < n; i++) net += ` M${at(i) - 1} ${ys[1]} V${ys[5]}`;
  const b0 = ys[3] - 2, side = 10;
  return win(X0, 90, X1 - X0, 508, "HOURLY.XLS") + cell(x0, ys[0], hw, 36, "") + ["Sky", "Temp", "Rain"].map((s, i) => cell(x0, ys[i + 1], hw, (i < 2 ? ys[i + 2] : ys[5]) - ys[i + 1], s)).join("") + line(net, K.gray, 2) + rect(at(0), ys[1], cw - 2, ys[5] - ys[1], "#ffffc0") + line(ys.slice(2, 5).map((y) => `M${at(0)} ${y - 1} h${cw}`).join(" "), K.gray, 2) +
    hrs.map((h, i) => {
      const x = at(i), m = x + cw / 2, t = ev(24 + (h.temp - lo) / (hi - lo) * 128), bx = ev(m - 27), c = i ? K.teal : K.blue, pop = Math.max(0, h.pop);
      return cell(x, ys[0], cw, 36, h.label, !i) + wx(wxIcon(h.code, h.night), m - 34, 162, 68) + `<path d="M${num(bx)} ${num(b0 - t)} l${side} ${-side} h45 v${num(t)} l${-side} ${side} Z" fill="${i ? K.teal : K.navy}" stroke="${K.black}" stroke-width="2"/>` + outline(bx, b0 - t, 46, t, c) + text(m, b0 - t - 18, 34, K.black, deg(h.temp), mid) +
        text(m, 486, 27, pop >= 20 ? K.blue : K.soft, `${pop}%`, mid) + (pop > 0 ? rect(m - 30, 588 - ev(pop * 0.8), 60, ev(pop * 0.8), K.blue) : "");
    }).join("");
}
function clock(d) {  // with hands
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, t = d.time.hhmm, m = minutes(`${t} ${d.time.ampm}`) ?? 0, cx = 430, cy = 360, r = 192, p = daylight(d);
  const pt = (a, q) => `${num(cx + q * Math.sin(a))} ${num(cy - q * Math.cos(a))}`, hand = (a, len, w) => `<path d="M${pt(a, len)} L${pt(a + Math.PI / 2, w)} L${pt(a + Math.PI, 34)} L${pt(a - Math.PI / 2, w)} Z" fill="${K.teal}" stroke="${K.black}" stroke-width="2"/>`;
  let dots = "";
  for (let i = 0; i < 60; i++) { const [x, y] = pt(i * Math.PI / 30, r).split(" "); dots += i % 5 ? rect(ev(+x - 2), ev(+y - 2), 4, 4, K.teal) : rect(ev(+x - 7), ev(+y - 7), 14, 14, K.black) + rect(ev(+x - 7), ev(+y - 7), 12, 12, "#00ffff") + rect(ev(+x - 5), ev(+y - 5), 10, 10, K.teal); }
  const tw = width(t, 250);
  return win(X0, 90, X1 - X0, 508, "Clock") + dots + hand(m * Math.PI / 360, 112, 11) + hand(m * Math.PI / 30, 166, 9) + text(676, 330, 250, K.black, t) + text(690 + tw, 330, 78, K.black, d.time.ampm) + text(690, 400, 44, K.navy, d.time.dateLine) +
    group(690, 446, 880, 126, "Daylight") + (p === null ? "" : progress(712, 468, 836, 38, p, K.navy, s.dayLen, 22)) + text(712, 550, 30, K.black, s.rise) + plain(712 + width(s.rise, 30) + 14, 550, 21, K.text, "sunrise") + text(1548, 550, 30, K.black, s.set, end) + plain(1548 - width(s.set, 30) - 14, 550, 21, K.text, "sunset", end);
}
function claude(d) {
  const c = d.claude;
  if (!c) return blue("Claude", "No usage data.", "The status line sends it every 30 seconds while Claude Code runs.");
  const stale = c.age > STALE_S, when = (w) => w && w.resetIn ? `Resets in ${w.resetIn}, ${w.resetAt}` : "";
  const one = (i, name, pct, col, sub) => {
    const y = 146 + i * 128, s = pct == null ? "\u2014" : `${Math.round(pct)}%`;
    return group(226, y, 1348, 104, name, K.gray) + progress(248, y + 22, 1130, 40, (pct ?? 0) / 100, bright(col), "") + plain(248, y + 91, 22, K.text, sub) + text(1556, y + 72, 64, pct == null ? K.soft : dark(col), s, end);
  };
  return win(X0, 90, X1 - X0, 508, "Claude Setup", { fill: K.gray }) + one(0, "5-hour session", c.five?.pct, level(c.five?.pct ?? 0), when(c.five)) + one(1, "7-day week", c.week?.pct, level(c.week?.pct ?? 0), when(c.week)) + one(2, "Context", c.ctx?.pct, K.navy, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    field(226, 532, 900, 44) + text(242, 562, 24, K.black, `Model:  ${c.model || "\u2014"}`) + field(1134, 532, 440, 44) + plain(1150, 562, 22, stale ? dark(LEVEL.warn) : K.text, c.sample ? "Sample data" : stale ? `Stale, last heard ${ago(c.age)}` : `Live, ${ago(c.age)}`);
}
function launch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) return blue("Launch", "No launch pad yet.", "Install the helper on the Mac: launchpad/install.sh");
  const off = !lp.online;
  return rect(X0, 88, X1 - X0, 508, K.white) + relief(X0, 88, X1 - X0, 508, K.black, K.shade) + launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 8;
    return launchIcon(b, ix, iy, LAUNCH.icon, off) + plain(t.x + t.w / 2, iy + LAUNCH.icon + 22, 18, off ? K.shade : K.black, fitThin(b.label || b.id, 18, t.w), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), A = M.art, B = NP.bar, V = palette.viz, trouble = musicTrouble(m), y0 = 98, h = A - 8;
  const back = pane(X0, 90, 1084 - X0, 508) + pane(1088, 90, X1 - 1088, 508) + listCard(m, d.listMode, d.playlistsOk);
  const empty = rect(M.artX, y0, A, h, K.white) + icon93("music", M.artX + A / 2 - 64, y0 + ev(h / 2) - 64, 8), frame = rect(M.artX - 4, y0 - 4, A + 8, h + 8, K.black) + relief(M.artX - 4, y0 - 4, A + 8, h + 8, K.shade, K.white), lx = M.colX - 10, lw = M.colW + 16;
  const say = (a, b) => back + frame + empty + field(lx, 98, lw, 130) + text(lx + 14, 146, 30, K.black, fit(a, 30, lw - 28)) + plain(lx + 14, 184, 20, K.text, fitThin(b, 20, lw - 28));
  if (trouble) return say(...trouble);
  const buttons = musicButtons().map(([act, cx, cy]) => {
    if (act === "toggle") return key(cx - 58, cy - 44, 116, 88) + `<path d="${(m.playing ? PAUSE : PLAY)(cx, cy, 2.2)}" fill="${K.black}"/>`;
    if (act === "prev" || act === "next") return key(cx - 45, cy - 36, 90, 72) + `<path d="${SKIP(cx, cy, 1.6, act === "next" ? 1 : -1)}" fill="${K.black}"/>`;
    const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off";
    return key(cx - 30, cy - 30, 60, 60, on) + line((act === "shuffle" ? SHUFFLE : REPEAT)(cx, cy), on ? K.blue : K.black, 4) + (act === "repeat" && m.repeat === "track" ? text(cx + 14, cy - 11, 17, K.blue, "1") : "");
  }).join("");
  if (m.idle) return say("Nothing playing", "Start something on any Spotify device") + buttons;
  const p = m.duration ? clamp(m.progress / m.duration, 0, 1) : 0, live = !d.clientProgress;
  return back + frame + (m.artHref ? `<!--art ${M.artX} ${y0} ${A} ${h}--><image x="${M.artX}" y="${y0}" width="${A}" height="${h}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}"/>` : empty) + field(lx, 98, lw, 130) + text(lx + 14, 138, 33, K.black, fit(m.track, 33, lw - 28)) + text(lx + 14, 176, 25, K.navy, fit(m.artist, 25, lw - 28)) + plain(lx + 14, 209, 21, K.text, fitThin(m.album, 21, lw - 28)) + buttons +
    rect(V.x - 2, V.y - 2, V.w + 4, V.h + 4, K.black) + relief(V.x - 2, V.y - 2, V.w + 4, V.h + 4, K.shade, K.white) + (d.vizDraws ? "" : line(`M${V.x} ${V.y + V.h / 2} h${V.w}`, "#00ff00", 2)) + rect(B.x - 2, B.y - 2, B.w + 4, B.h + 4, K.white) + relief(B.x - 2, B.y - 2, B.w + 4, B.h + 4, K.shade, K.white) + (live && p > 0 ? rect(B.x, B.y, Math.max(10, B.w * p), B.h, m.playing ? K.navy : K.shade) + plain(B.x, NP.clock.y, 22, K.text, mmss(m.progress)) : "") + plain(B.x + B.w, NP.clock.y, 22, K.text, mmss(m.duration), end);
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", word = pls ? "Back" : "Playlists", ww = Math.round(width(word, 19)) + 34, x1 = L.x + L.w, none = listNote(m, mode, plsOk);
  return field(L.x, L.y + 58, L.w, L.h - 58) + text(L.x + 10, L.y + 38, 22, K.black, fit(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist", 22, L.w - ww - 30)) + key(x1 - ww, L.y + 8, ww, 44) + text(x1 - ww / 2, L.y + 37, 19, K.black, word, mid) + (none ? plain(L.x + L.w / 2, L.y + L.h / 2 + 20, 19, K.text, none, mid) : "");
}
const SX = 1292, SX1 = 1584;
const pane = (x, y, w, h) => outline(x, y, w, h, K.gray) + relief(x + 2, y + 2, w - 4, h - 4, K.white, K.shade);
const side = (R, title, sub, c = K.text) => pane(X0, 4, R.dx + R.dw + 14 - X0, 592) + pane(1280, 4, 316, 592) + field(R.dx - 4, R.dy - 4, R.dw + 8, R.dh + 8, K.black) + text(SX, 46, 27, K.black, title) + plain(SX, 78, 20, c, fitThin(sub, 20, 236));
function radar(d) {
  const R = RADAR, c = d.current, img = (h) => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}"/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}"/></clipPath>` + side(R, "Radar", d.radarTime ? `As of ${d.radarTime}` : "NOAA reflectivity") + `<rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" fill="#18202f"/><!--raw ${R.dx} ${R.dy} ${R.dw} ${R.dh}-->` + img(d.radarBaseHref) + img(d.radarHref) +
    field(SX, 94, SX1 - SX, 176) + text(SX + 14, 206, 124, K.black, deg(c.temp)) + text(SX + 18, 252, 27, K.navy, fit(wmo(c.code)[0], 27, SX1 - SX - 34)) +
    [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["High", deg(c.hi)], ["Low", deg(c.lo)]].map(([k, v], i) => { const y = 284 + i * 61; return text(SX, y + 32, 21, K.black, k) + field(SX1 - 148, y, 148, 48) + text(SX1 - 16, y + 35, 30, K.black, v, end); }).join("");
}
function space(d) {
  const f = spaceFacts(d), n = Math.max(1, f.bars.length), x0 = SX + 8, bw = (SX1 - SX - 16) / n, base = 322, now = f.bars.findIndex((b) => b.future);
  return side(SPACE, "Space weather", f.watch || "No storms expected", f.watch ? dark(LEVEL.warn) : K.text) + `<rect x="${SPACE.dx}" y="${SPACE.dy}" width="${SPACE.dw}" height="${SPACE.dh}" fill="${K.black}"/>` + (d.spaceDraws ? "" : plain(SPACE.dx + SPACE.dw / 2, H / 2, 26, K.white, "The 3D view needs newer mirror firmware", mid)) +
    field(SX, 94, SX1 - SX, 90) + text(SX + 12, 166, 76, K.black, f.kp) + plain(SX1 - 14, 130, 19, K.text, "Kp index", end) + text(SX1 - 14, 164, 25, dark(f.kpColor) || K.text, f.kpWord, end) + field(SX, 194, SX1 - SX, 134) +
    f.bars.map((b, i) => { const h = Math.max(4, clamp(b.kp / 9, 0, 1) * 118), c = bright(b.color); return rect(x0 + i * bw, base - h, bw - 2, h, c, b.future ? 'fill-opacity="0.5"' : ""); }).join("") + rect(x0, base, SX1 - SX - 16, 2, K.black) + (now > 0 ? plain(SX, 351, 18, K.text, "Past day") + plain(SX1, 351, 18, K.text, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => { const y = 366 + i * 74; return text(SX, y + 18, 19, K.black, k) + field(SX, y + 26, SX1 - SX, 40) + plain(SX + 10, y + 54, 23, K.black, fitThin(v.replace(" nT ", " nanotesla "), 23, SX1 - SX - 20)); }).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };

// Settings' tabs: buttons, the open one pushed in.
export function tabs(list, active) {
  return list.map((t) => { const on = t.id === active; return key(t.x, t.y, t.w, t.h, on) + (on ? rect(ev(t.x) + 6, ev(t.y) + 6, ev(t.w) - 12, ev(t.h) - 12, K.navy) : "") + text(t.x + t.w / 2, t.y + 30, 20, on ? K.white : K.black, t.label, mid); }).join("");
}

// The whole page. body: dashboard.mjs's, for the pages that have none here.
export function render(d, page, hdr, body) {
  const id = page.id, full = FULL.includes(id);
  bars = 0;
  return `${sheet(K.gray)}` + (full ? "" : header(d, id, hdr)) + (pages[id] ? pages[id](d) : body()) + gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) + rail(id) + usage(d.claude);
}
