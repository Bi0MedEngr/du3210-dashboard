// The Cyberpunk skin: signal yellow, cut corners, red hairlines and big numbers with a glitch in
// them. A city at night behind the clock, the hours as a chain of cells. Picked on Settings >
// Display (FONTS in dashboard.mjs). Everything that can be tapped stays where the standard skin has
// it. The mirror's side is client/skin.c. Drawn from scratch; the letters are Rajdhani (OFL).
import { W, H, PAGES, RADAR, SPACE, STRIP, LIST, NP, stripButtons, musicButtons, musicBox, launchTiles, LAUNCH,
  navIcon, wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";
import { num, end, mid, deg, rect, line, clamp, lettering, wxLines, PLAY, PAUSE, SKIP, SHUFFLE, REPEAT, daylight, listNote, musicTrouble, FULL, page as sheet } from "./lookkit.mjs";

const K = { bg: "#08060b", panel: "#140b13", cell: "#1f1019", edge: "#7d2334", line: "#3d1521", red: "#ff3b53", yellow: "#fcee0a", cyan: "#5ef6ff", ink: "#eafcff", sub: "#ff9aa3", faint: "#c4747f", black: "#0b0a02", ghost: "#2a1520" };
export const palette = {
  bg0: K.bg, bg1: K.bg, rail: K.bg, card: K.panel, cardEdge: K.edge,
  ink: K.ink, sub: K.sub, faint: K.faint, accent: K.yellow, accentDim: "#2e2b06", warm: K.yellow, cool: K.cyan, rain: K.cyan,
  btnOn: K.yellow, btnOnEdge: K.yellow, btnOnText: K.black,
  maxR: 3, em: 0.55, npSize: 26, npWidths: [0.55, 0.22], npBold: true, npInk: K.sub,
  tile: (x, y, s) => cut(x + 1, y + 1, s - 2, s - 2, 14, K.panel, K.red, 2),
  get viz() { const M = musicBox(); return { kind: 2, x: M.barX, y: 430, w: M.barW, h: 40 }; },
};
export const note = "Night in the city";  // on its card on the Settings page

const { width, fit, text } = lettering([220, 238, 353, 669, 527, 741, 618, 188, 306, 306, 398, 565, 204, 312, 204, 409, 536, 334, 493, 509, 541, 506, 525, 431, 542, 525, 204, 204, 563, 567, 567, 466, 746, 557, 555, 538, 553, 479, 450, 545, 576, 267, 521, 558, 449, 726, 585, 552, 530, 569, 547, 539, 443, 560, 521, 807, 540, 517, 521, 323, 409, 323, 511, 372, 298, 518, 526, 411, 526, 494, 354, 519, 523, 247, 247, 472, 247, 798, 523, 509, 526, 518, 349, 438, 353, 523, 468, 696, 462, 471, 449, 315, 231, 315, 565], [607, 379, 633], 'font-weight="700"');
const up = (s) => String(s ?? "").toUpperCase();
const lit = (c) => (c === LEVEL.ok ? K.cyan : c === LEVEL.warn ? K.yellow : c === LEVEL.bad ? K.red : c);

// ---- the pieces
function cut(x, y, w, h, c, fill = K.panel, edge = K.edge, sw = 1.5) {  // a box with two corners cut off
  return `<path d="M${num(x + c)} ${num(y)} H${num(x + w)} V${num(y + h - c)} L${num(x + w - c)} ${num(y + h)} H${num(x)} V${num(y + c)} Z" fill="${fill}" ${edge ? `stroke="${edge}" stroke-width="${sw}"` : ""}/>`;
}
const slab = (x, y, w, h, c, fill = K.yellow) => `<path d="M${num(x)} ${num(y)} H${num(x + w)} V${num(y + h - c)} L${num(x + w - c)} ${num(y + h)} H${num(x)} Z" fill="${fill}"/>`;
const tab = (x, y, s, size = 21) => slab(x, y, width(up(s), size) + 26, size + 7, 9) + text(x + 9, y + size - 0.5, size, K.black, up(s));  // black on yellow
// Big letters, torn: a red and a cyan shadow, and slits in the background's color through them.
function glitch(x, y, size, c, s, back = K.panel, more = "", w = width(s, size)) {
  const o = Math.max(2, size * 0.02), x0 = more ? x - w : x, slit = (q, a, b, h) => rect(x0 + w * a, y - size * q, w * (b - a), h, back), chip = (q, a, l, col) => rect(x0 + w * a, y - size * q, size * l, Math.max(2, size * 0.018), col);
  return text(x - o * 1.4, y + o * 0.5, size, K.red, s, `${more} fill-opacity="0.85"`) + text(x + o * 1.4, y - o * 0.5, size, "#00b7c8", s, `${more} fill-opacity="0.85"`) + text(x, y, size, c, s, more) +
    slit(0.47, -0.02, 0.62, size * 0.014) + slit(0.2, 0.38, 1.02, size * 0.014) + chip(0.44, -0.02, 0.14, K.red) + chip(0.17, 0.88, 0.15, K.cyan) + chip(0.51, 0.55, 0.1, K.yellow);
}
// A meter of leaning blocks.
function slants(x, y, w, h, p, c, n = Math.round(w / 16), gap = 4) {
  const lean = h * 0.4, s = (w - lean) / n, on = Math.round(clamp(p, 0, 1) * n), run = (a, b) => { let d = ""; for (let i = a; i < b; i++) d += `M${num(x + i * s)} ${num(y + h)} l${num(lean)} ${-h} h${num(s - gap)} l${num(-lean)} ${h} Z `; return d; };
  return (on < n ? `<path d="${run(on, n)}" fill="${K.ghost}"/>` : "") + (on ? `<path d="${run(0, on)}" fill="${c}"/>` : "");
}
function barcode(x, y, h, w, c) {
  let d = "", at = 0;
  for (let i = 0; at < w; i++) { const b = 1 + ((i * 7 + 3) % 5 >> 1), g = 2 + ((i * 5 + 1) % 4 >> 1); d += `M${x + at} ${y} h${b} v${h} h${-b} Z `; at += b + g; }
  return `<path d="${d}" fill="${c}"/>`;
}
const wx = (key, x, y, s, c = K.cyan, fill = K.panel, sun = K.yellow) => wxLines(key, x, y, s, { sun, moon: sun, cloud: c, fill, rain: c, snow: c, bolt: sun, fog: c });
const lost = (a, b) => cut(X0, 100, X1 - X0, 480, 30) + glitch(898, 330, 110, K.yellow, up(a), K.panel, mid, width(up(a), 110)) + text(898, 400, 30, K.sub, b, mid);
// The city, from its own numbers: the same every day, but for how many windows are lit.
function city(x0, x1, base, tall, on) {
  const r = (i) => { const v = Math.sin(i * 127.1 + 11.7) * 43758.5453; return v - Math.floor(v); };
  let back = "", front = "", a = "", b = "", c = "", i = 1;
  for (let x = x0; x < x1; i++) { const w = 34 + r(i) * 52, h = tall * (0.45 + 0.55 * r(i + 99)); back += `M${num(x)} ${base} V${num(base - h)} h${num(Math.min(w, x1 - x))} V${base} Z `; if (r(i + 7) > 0.6) back += `M${num(x + w / 2)} ${num(base - h)} v-${num(18 + 20 * r(i + 8))} h3 V${num(base - h)} Z `; x += w; }
  for (let x = x0 + 12; x < x1 - 30; i++) {
    const w = 44 + Math.floor(r(i) * 5) * 10, h = tall * (0.18 + 0.5 * r(i + 50)), wide = Math.min(w, x1 - x);
    front += `M${num(x)} ${base} V${num(base - h)} h${num(wide - 12)} l12 12 V${base} Z `;
    for (let y = base - h + 14; y < base - 8; y += 12) for (let q = x + 7; q < x + wide - 12; q += 10) { const v = r(q * 1.7 + y * 3.1); if (v < on) { const d = `M${num(q)} ${num(y)} h5 v5 h-5 Z `; v < on * 0.55 ? (a += d) : v < on * 0.82 ? (b += d) : (c += d); } }
    x += w + 6 + r(i + 3) * 26;
  }
  return `<path d="${back}" fill="#26122e"/><path d="${front}" fill="#38172b" stroke="${K.edge}" stroke-width="1"/><path d="${a}" fill="${K.yellow}" fill-opacity="0.8"/><path d="${b}" fill="${K.cyan}" fill-opacity="0.8"/><path d="${c}" fill="${K.red}"/>`;
}

// ---- the frame
const X0 = 208, X1 = 1592;
function rail(active) {
  return rect(197, 0, 1.5, H, K.edge) + PAGES.map((p, k) => {
    const on = p.id === active, y = 76 + k * 64, c = on ? K.black : K.sub;
    return `<g data-page="${p.id}" style="cursor:pointer">${on ? slab(0, y + 5, 188, 54, 14) + rect(0, y + 5, 6, 54, K.red) : rect(18, y + 63, 160, 1, K.line)}${navIcon(p.nav, 18, y + 16, 32, on ? K.black : K.red)}${text(62, y + 42, 27, c, up(p.label))}</g>`;
  }).join("");
}
function usage(c) {
  const one = (y, tag, w) => {
    if (!w) return "";
    const col = c.age > STALE_S ? K.faint : lit(level(w.pct));
    return text(14, y + 18, 21, K.sub, tag) + slants(42, y + 3, 100, 16, w.pct / 100, col, 10, 3) + text(186, y + 18, 22, col, Math.round(w.pct), end);
  };
  return c ? `<g data-page="claude" style="cursor:pointer">${one(10, "5H", c.five)}${one(40, "7D", c.week)}</g>` : "";
}
function gear(on) {
  const cx = 1560, cy = 46, c = on ? K.yellow : K.red;
  const teeth = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, x = Math.cos(a), y = Math.sin(a); return `M${num(cx + x * 11)} ${num(cy + y * 11)} L${num(cx + x * 17)} ${num(cy + y * 17)}`; }).join(" ");
  return line(teeth, c, 6) + `<circle cx="${cx}" cy="${cy}" r="10" fill="none" stroke="${c}" stroke-width="4"/>`;
}
function header(d, id, hdr) {
  const S = STRIP, mark = hdr.mark === "elgringo", np = id === "music" ? null : d.np, s = up(hdr.left), w = mark ? 0 : width(s, 32) + 40, x1 = mark ? 400 : 199 + w, right = fit(hdr.right || "", 21, np ? 1512 - (S.x + S.w + 24) : 420), rx = 1512 - width(right, 21);
  return (mark ? elgringo(222, { ...palette }) : slab(199, 16, w, 52, 16) + text(217, 53, 32, K.black, s)) + line(`M${x1 + 10} 80 H${W}`, K.edge, 1.5) + line(`M${x1 + 10} 80 h60`, K.red, 4) + (np || mark || rx - x1 < 460 ? "" : barcode(x1 + 26, 30, 26, 150, K.edge)) + text(1512, 53, 21, K.sub, right, end) + (np ? strip(np) : "");
}
function strip(np) {
  const S = STRIP, cy = S.y + S.h / 2, x0 = S.x + 164, room = S.x + S.w - 14 - x0;
  const b = stripButtons().map(([act, cx]) => cut(cx - 23, cy - 21, 46, 42, 10, K.panel, K.red) + `<path d="${act === "toggle" ? (np.playing ? PAUSE : PLAY)(cx, cy, 1) : SKIP(cx, cy, 0.9, act === "next" ? 1 : -1)}" fill="${K.yellow}"/>`).join("");
  const t = fit(np.track, 25, room), left = room - width(t, 25) - 14, a = np.artist && left > 70 ? fit(np.artist, 22, left) : "";
  return b + text(x0, cy + 8, 25, K.cyan, t) + (a ? text(x0 + width(t, 25) + 14, cy + 8, 22, K.sub, a) : "");
}

// ---- pages
function weather(d) {
  const c = d.current, t = d.time.hhmm, hrs = d.hours.slice(0, 12), bw = 43, bx = 236, base = 410, none = Math.max(...hrs.map((h) => h.pop)) < 5, tw = width(t, 190);
  const rain = text(bx, 330, 22, K.sub, "RAIN CHANCE") + (none ? text(bx + 12 * bw - 4, 330, 22, K.faint, "None ahead", end) : "") + hrs.map((h, i) => { const n = Math.max(3, h.pop * 0.62), x = bx + i * bw; return `<path d="M${num(x)} ${base} v${num(-n)} h27 l7 7 V${base} Z" fill="${h.pop >= 50 ? K.yellow : h.pop >= 5 ? K.cyan : K.ghost}"/>` + (i % 3 === 0 ? text(x, base + 21, 19, K.faint, h.label) : ""); }).join("");
  const n = d.days.length, cw = (X1 - X0 + 10) / n;
  const days = d.days.map((q, i) => { const x = X0 + i * cw, w = cw - 10, on = i === 0, k = on ? K.black : K.ink; return cut(x, 450, w, 144, 18, on ? K.yellow : K.panel, on ? K.yellow : K.edge) + text(x + 22, 484, 25, on ? K.black : K.red, up(q.dow)) + wx(wmo(q.code)[1], x + 14, 494, 88, on ? K.black : K.cyan, on ? K.yellow : K.panel, on ? K.black : K.yellow) + text(x + w - 16, 538, 54, k, deg(q.hi), end) + text(x + w - 16, 578, 34, on ? "#4a4603" : K.sub, deg(q.lo), end); }).join("");
  const sky = wmo(c.code)[0];
  return cut(X0, 96, 556, 344, 24) + glitch(232, 236, 190, K.yellow, t) + text(244 + tw, 236, 58, K.red, d.time.ampm) + text(234, 288, 32, K.ink, up(d.time.dateLine)) + rain +
    cut(774, 96, X1 - 774, 344, 24) + wx(wxIcon(c.code, c.night), 800, 128, 200) + glitch(1026, 290, 220, K.ink, deg(c.temp), K.panel, "", width(c.temp, 220)) + tab(806, 384, sky, 28) +
    [["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["High", deg(c.hi)], ["Low", deg(c.lo)]].map(([k, v], i) => { const y = 112 + i * 63; return (i ? rect(1356, y, 220, 1.5, K.line) : "") + text(1356, y + 42, 25, K.sub, up(k)) + text(1576, y + 44, 38, K.cyan, v, end); }).join("") + days;
}
function hourly(d) {  // a chain of cells, higher when it's warmer
  const hrs = d.hours.slice(0, 12), n = hrs.length, x0 = X0 + 14, cw = (X1 - X0 - 28) / n, at = (i) => x0 + (i + 0.5) * cw, temps = hrs.map((h) => h.temp);
  let lo = Math.min(...temps), hi = Math.max(...temps);
  const widen = Math.max(0, 12 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  const y = (t) => Math.round(404 - (t - lo) / (hi - lo) * 150), bw = 82, bh = 62;
  let chain = "";
  for (let i = 0; i < n - 1; i++) { const a = at(i) + bw / 2, b = at(i + 1) - bw / 2, m = (a + b) / 2; chain += `M${num(a)} ${y(temps[i])} H${num(m)} V${y(temps[i + 1])} H${num(b)} `; }
  let grid = "";
  for (let i = 1; i < n; i++) grid += `M${num(x0 + i * cw)} 146 V576 `;
  return cut(X0, 96, X1 - X0, 498, 26) + slab(x0, 104, cw, 36, 10) + `<path d="M${num(x0)} 140 H${num(x0 + cw)} V584 H${num(x0)} Z" fill="${K.yellow}" fill-opacity="0.07"/>` + line(grid, K.line, 1) + line(chain, K.red, 3) +
    hrs.map((h, i) => {
      const x = at(i), t = y(h.temp), on = i === 0, pop = Math.max(0, h.pop), c = pop >= 50 ? K.yellow : pop >= 20 ? K.cyan : K.faint;
      return text(x, 131, 25, on ? K.black : K.sub, up(h.label), mid) + wx(wxIcon(h.code, h.night), x - 36, 146, 72) + cut(x - bw / 2, t - bh / 2, bw, bh, 12, on ? K.yellow : K.cell, on ? K.yellow : K.red, 2) + text(x + 3, t + 15, 46, on ? K.black : K.ink, deg(h.temp), mid) +
        text(x, 500, 30, c, `${pop}%`, mid) + Array.from({ length: 5 }, (_, k) => rect(x - 32, 564 - k * 12, 64, 8, pop >= 10 + k * 20 ? c : K.ghost)).join("");
    }).join("") + rect(x0, 458, X1 - X0 - 28, 1.5, K.edge);
}
function clock(d) {  // the city, with more windows lit after dark
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, t = d.time.hhmm, p = daylight(d), tw = width(t, 330), night = p === null || p <= 0 || p >= 1;
  return cut(X0, 96, X1 - X0, 498, 26) + city(X0 + 640, X1 - 14, 470, 300, night ? 0.62 : 0.3) + rect(X0 + 2, 470, X1 - X0 - 4, 2, K.red) + glitch(234, 332, 330, K.yellow, t) + text(250 + tw, 332, 90, K.red, d.time.ampm) + text(240, 420, 50, K.ink, up(d.time.dateLine)) +
    text(240, 538, 42, K.cyan, s.rise) + text(240, 570, 22, K.sub, "SUNRISE") + slants(424, 506, 952, 30, p ?? 0, K.yellow, 56, 5) + text(900, 570, 24, K.sub, `${s.dayLen} OF DAYLIGHT`, mid) + text(1564, 538, 42, K.cyan, s.set, end) + text(1564, 570, 22, K.sub, "SUNSET", end);
}
function claude(d) {
  const c = d.claude;
  if (!c) return lost("No data", "The status line sends it every 30 seconds while Claude Code runs");
  const stale = c.age > STALE_S, when = (w) => w && w.resetIn ? `Resets in ${w.resetIn}, ${w.resetAt}` : "";
  const one = (i, name, pct, col, sub) => {
    const y = 96 + i * 142, s = pct == null ? "\u2014" : `${Math.round(pct)}%`, x = X1 - 24;
    return cut(X0, y, X1 - X0, 132, 20) + tab(X0 + 24, y + 14, name, 26) + slants(X0 + 24, y + 58, 1120, 34, (pct ?? 0) / 100, col, 50, 5) + text(X0 + 24, y + 120, 23, K.sub, sub) + (pct == null ? text(x, y + 98, 100, K.faint, s, end) : glitch(x, y + 98, 100, col, s, K.panel, end));
  };
  return one(0, "5-hour session", c.five?.pct, lit(level(c.five?.pct ?? 0)), when(c.five)) + one(1, "7-day week", c.week?.pct, lit(level(c.week?.pct ?? 0)), when(c.week)) + one(2, "Context", c.ctx?.pct, K.ink, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    cut(X0, 524, X1 - X0, 70, 18, K.panel, K.red) + text(X0 + 24, 569, 26, K.sub, "MODEL") + text(X0 + 116, 571, 38, K.yellow, c.model || "\u2014") + text(X1 - 24, 568, 25, stale ? K.yellow : K.sub, c.sample ? "Sample data" : stale ? `Stale, last heard ${ago(c.age)}` : `Live, ${ago(c.age)}`, end);
}
function launch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) return lost("Not connected", "Install the helper on the Mac: launchpad/install.sh");
  const off = !lp.online;
  return launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 8;
    return (b.logoHref ? `<!--raw ${ix} ${iy} ${LAUNCH.icon} ${LAUNCH.icon}-->` : "") + launchIcon(b, ix, iy, LAUNCH.icon, off) + text(t.x + t.w / 2, iy + LAUNCH.icon + 22, 20, off ? K.faint : K.ink, fit(b.label || b.id, 20, t.w - 4), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), A = M.art, B = NP.bar, card = listCard(m, d.listMode, d.playlistsOk), trouble = musicTrouble(m), y0 = 98, h = A - 10, V = palette.viz, c = 28;
  const corners = `<path d="M${M.artX} ${y0} h${c} l${-c} ${c} Z M${M.artX + A} ${y0 + h} h${-c} l${c} ${-c} Z" fill="${K.bg}"/>` + cut(M.artX, y0, A, h, c, "none", K.red, 2.5) + rect(M.artX - 8, y0 + 60, 4, 90, K.yellow);
  const empty = rect(M.artX, y0, A, h, K.panel) + navIcon("music", M.artX + A / 2 - 60, y0 + h / 2 - 60, 120, K.edge);
  const say = (a, b) => empty + corners + text(M.colX, 146, 40, K.yellow, fit(up(a), 40, M.colW)) + text(M.colX, 186, 24, K.sub, fit(b, 24, M.colW)) + card;
  if (trouble) return say(...trouble);
  const buttons = musicButtons().map(([act, cx, cy]) => {
    if (act === "toggle") return cut(cx - 56, cy - 44, 112, 88, 18, K.yellow, "") + `<path d="${(m.playing ? PAUSE : PLAY)(cx, cy, 2.2)}" fill="${K.black}"/>`;
    if (act === "prev" || act === "next") return cut(cx - 43, cy - 36, 86, 72, 14, K.panel, K.red, 2) + `<path d="${SKIP(cx, cy, 1.6, act === "next" ? 1 : -1)}" fill="${K.yellow}"/>`;
    const on = act === "shuffle" ? !!m.shuffle : m.repeat && m.repeat !== "off", k = on ? K.cyan : K.faint;
    return line((act === "shuffle" ? SHUFFLE : REPEAT)(cx, cy), k, 3) + (on ? rect(cx - 14, cy + 22, 28, 4, K.cyan) : "") + (act === "repeat" && m.repeat === "track" ? text(cx + 16, cy - 10, 20, k, "1") : "");
  }).join("");
  if (m.idle) return say("Nothing playing", "Start something on any Spotify device") + buttons;
  const p = m.duration ? clamp(m.progress / m.duration, 0, 1) : 0, live = !d.clientProgress;
  return (m.artHref ? `<!--raw ${M.artX} ${y0} ${A} ${h}--><image x="${M.artX}" y="${y0}" width="${A}" height="${h}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}"/>` : empty) + corners + text(M.colX, 138, 44, K.yellow, fit(m.track, 44, M.colW)) + text(M.colX, 180, 32, K.cyan, fit(m.artist, 32, M.colW)) + text(M.colX, 216, 25, K.sub, fit(m.album, 25, M.colW)) + buttons +
    (d.vizDraws ? "" : line(`M${V.x} ${V.y + V.h / 2} h${V.w}`, K.edge, 2)) + rect(B.x, B.y, B.w, B.h, K.ghost) + (live && p > 0 ? rect(B.x, B.y, Math.max(10, B.w * p), B.h, m.playing ? K.yellow : K.sub) + text(B.x, NP.clock.y, 26, K.sub, mmss(m.progress)) : "") + text(B.x + B.w, NP.clock.y, 26, K.sub, mmss(m.duration), end) + card;
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", word = pls ? "BACK" : "PLAYLISTS", ww = width(word, 22) + 30, x1 = L.x + L.w, none = listNote(m, mode, plsOk);
  return cut(L.x, L.y, L.w, L.h, 14) + text(L.x + 26, L.y + 40, 27, K.ink, fit(up(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist"), 27, L.w - ww - 62)) + slab(x1 - ww - 14, L.y + 12, ww, 36, 10) + text(x1 - 16 - ww / 2, L.y + 38, 22, K.black, word, mid) + rect(L.x + 14, L.y + 58, L.w - 28, 1.5, K.edge) + (none ? text(L.x + L.w / 2, L.y + L.h / 2 + 20, 22, K.sub, none, mid) : "");
}
const SX = 1290, SX1 = 1586;
const box = (R, fill) => `<rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}" fill="${fill}"/>` + cut(R.dx - 7, R.dy - 7, R.dw + 14, R.dh + 14, 26, "none", K.edge) + line(`M${R.dx - 7} ${R.dy + 100} V${R.dy + 19} l26 -26 h120 M${R.dx + R.dw + 7} ${R.dy + R.dh - 100} v81 l-26 26 h-120`, K.red, 4);
const rows = (list, y, step) => list.map(([k, v], i) => rect(SX, y + i * step, SX1 - SX, 1.5, K.line) + text(SX, y + 40 + i * step, 25, K.sub, up(k)) + text(SX1, y + 42 + i * step, 38, K.cyan, v, end)).join("");
function radar(d) {
  const R = RADAR, c = d.current, img = (h) => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}"/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}"/></clipPath>` + box(R, "#18202f") + `<!--raw ${R.dx} ${R.dy} ${R.dw} ${R.dh}-->` + img(d.radarBaseHref) + img(d.radarHref) +
    slab(SX, 18, 126, 42, 12) + text(SX + 14, 50, 31, K.black, "RADAR") + text(SX, 88, 22, K.sub, d.radarTime ? `As of ${d.radarTime}` : "NOAA reflectivity") + glitch(SX, 214, 156, K.ink, deg(c.temp), K.bg, "", width(c.temp, 156)) + text(SX, 262, 32, K.yellow, fit(up(wmo(c.code)[0]), 32, SX1 - SX)) +
    rows([["Feels", deg(c.feels)], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["High", deg(c.hi)], ["Low", deg(c.lo)]], 288, 59);
}
function space(d) {
  const f = spaceFacts(d), bw = (SX1 - SX) / Math.max(1, f.bars.length), base = 340, now = f.bars.findIndex((b) => b.future), kc = lit(f.kpColor) || K.sub;
  return box(SPACE, "#05060d") + (d.spaceDraws ? "" : text(SPACE.dx + SPACE.dw / 2, H / 2, 28, K.sub, "The 3D view needs newer mirror firmware", mid)) + slab(SX, 18, 226, 42, 12) + text(SX + 14, 50, 29, K.black, "SPACE WEATHER") + text(SX, 88, 22, f.watch ? K.yellow : K.sub, fit(f.watch || "No storms expected", 22, 240)) +
    glitch(SX, 190, 116, K.ink, f.kp, K.bg) + text(SX1, 146, 23, K.sub, "KP INDEX", end) + text(SX1, 184, 32, kc, up(f.kpWord), end) +
    f.bars.map((b, i) => { const h = Math.max(4, clamp(b.kp / 9, 0, 1) * 118); return rect(SX + i * bw, base - h, bw - 3, h, lit(b.color), b.future ? 'fill-opacity="0.45"' : ""); }).join("") + rect(SX, base + 3, SX1 - SX, 1.5, K.red) + (now > 0 ? text(SX, base + 26, 20, K.faint, "Past day") + text(SX1, base + 26, 20, K.faint, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => { const y = 378 + i * 68; return rect(SX, y, SX1 - SX, 1.5, K.line) + text(SX, y + 25, 21, K.sub, up(k)) + text(SX, y + 56, 30, K.cyan, fit(v.replace(" nT ", " nanotesla "), 30, SX1 - SX)); }).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };

export function tabs(list, active) {
  return list.map((t) => { const on = t.id === active; return cut(t.x, t.y, t.w, t.h, 12, on ? K.yellow : K.panel, on ? "" : K.red) + text(t.x + t.w / 2, t.y + 31, 25, on ? K.black : K.sub, up(t.label), mid); }).join("");
}

// The whole page. body: dashboard.mjs's, for the pages that have none here.
export function render(d, page, hdr, body) {
  const id = page.id, full = FULL.includes(id);
  return `${sheet(K.bg)}` + (full ? "" : header(d, id, hdr)) + (pages[id] ? pages[id](d) : body()) + gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) + rail(id) + usage(d.claude);
}
