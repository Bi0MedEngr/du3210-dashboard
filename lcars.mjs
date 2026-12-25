// The LCARS skin: Star Trek: The Next Generation's computer screens. Picked like a font (FONTS in
// dashboard.mjs). A black screen in a frame of colored blocks; the main pages have layouts of their
// own here, the rest are dashboard.mjs's in these colors. Everything that can be tapped stays where
// the standard skin has it, so both share one touch layout. The mirror's side is client/skin.c.
import { W, H, RAIL_W, PAGES, RADAR, SPACE, STRIP, LIST, NP, LOGBOX, stripButtons, musicButtons, musicBox, settingsTabs, launchTiles, LAUNCH,
  esc, icon, navIcon, wmo, wxIcon, launchIcon, elgringo, level, ago, mmss, spaceFacts, STALE_S, LEVEL } from "./dashboard.mjs";

const K = { tan: "#ffcc99", lav: "#cc99cc", peri: "#9999cc", salmon: "#cc6666", blue: "#99ccff", violet: "#9999ff", orange: "#ff9900", butter: "#ff9966", dark: "#1c1c30", black: "#000000" };
export const palette = {
  bg0: K.black, bg1: K.black, rail: K.black, card: "#12121f", cardEdge: "#4d4466",
  ink: K.tan, sub: K.lav, faint: K.peri, accent: K.orange, accentDim: "#4a2c00", warm: K.orange, cool: K.blue, rain: K.blue,
  btnOff: K.peri, btnOffEdge: K.peri, btnOffText: K.black, btnOn: K.orange, btnOnEdge: K.orange, btnOnText: K.black, btnR: 99,
  em: 0.53, grow: 1.15, caps: true, npSize: 26, npWidths: [0.5, 0.3], npBold: true,  // Antonio is narrow: shared layouts take it 15% larger
};

// Antonio Bold's advances, thousandths of an em, from the space up: to fit bars around words.
const ADV = [179, 251, 461, 629, 440, 1079, 514, 207, 302, 302, 469, 395, 238, 340, 260, 403, 493, 330, 464, 469, 464, 464, 464, 464, 464, 464, 271, 274, 356, 353, 356, 438, 733, 453, 480, 473, 492, 391, 386, 488, 508, 265, 462, 479, 367, 692, 522, 488, 460, 488, 484, 427, 345, 495, 454, 664, 438, 429, 365, 373, 424, 373, 503, 365, 224];
const up = (s) => String(s ?? "").toUpperCase();
const width = (s, size) => [...up(s)].reduce((n, c) => n + (ADV[c.charCodeAt(0) - 32] ?? 460), 0) * size / 1000;
const fit = (s, size, w) => {
  let t = String(s ?? "");
  if (width(t, size) <= w) return t;
  while (t && width(`${t}\u2026`, size) > w) t = t.slice(0, -1);
  return `${t.trimEnd()}\u2026`;
};
const num = (v) => Math.round(v * 10) / 10;
const rect = (x, y, w, h, c) => `<rect x="${num(x)}" y="${num(y)}" width="${num(w)}" height="${num(h)}" fill="${c}"/>`;
const text = (x, y, size, c, s, more = "") => `<text x="${num(x)}" y="${num(y)}" font-size="${size}" font-weight="700" fill="${c}" ${more}>${esc(s)}</text>`;
const end = 'text-anchor="end"', mid = 'text-anchor="middle"';
// A block with a rounded left and/or right end.
function cap(x, y, w, h, c, l, r, R = h / 2) {
  const a = l ? R : 0, b = r ? R : 0;
  return `<path d="M${num(x + a)} ${y} H${num(x + w - b)} ${b ? `A${b} ${b} 0 0 1 ${num(x + w)} ${y + b} V${y + h - b} A${b} ${b} 0 0 1 ${num(x + w - b)} ${y + h}` : `V${y + h}`} H${num(x + a)} ${a ? `A${a} ${a} 0 0 1 ${num(x)} ${y + h - a} V${y + a} A${a} ${a} 0 0 1 ${num(x + a)} ${y}` : ""} Z" fill="${c}"/>`;
}
// "LABEL" on a block, then its value.
const row = (x, y, lw, h, c, label, value, vc = K.orange, vs = Math.round(h * 1.02)) =>
  cap(x, y, lw, h, c, true, false) + text(x + lw - 10, y + h / 2 + 8, 19, K.black, label, end) + text(x + lw + 14, y + h / 2 + vs * 0.43, vs, vc, value);
// A heading: a small block, words, and a line to the end.
function heading(x, y, w, c, label) {
  const lw = width(label, 21);
  return cap(x, y, 26, 20, c, true, false) + text(x + 34, y + 18.5, 21, c, label) + rect(x + lw + 46, y + 8, w - lw - 46, 4, c);
}
// A row of n lamps, pct of them lit.
function meter(x, y, w, h, pct, n, c, off = K.dark) {
  const g = 4, bw = (w - g * (n - 1)) / n, lit = pct > 0 ? Math.max(1, Math.round(Math.min(100, pct) / 100 * n)) : 0;
  return Array.from({ length: n }, (_, i) => rect(x + i * (bw + g), y, bw, h, i < lit ? c : off)).join("");
}
// Years since 1987 on from 41000: the show's own pace, a thousand a season.
export function stardate(now = new Date()) {
  const y = now.getUTCFullYear(), a = Date.UTC(y, 0, 1), f = (now - a) / (Date.UTC(y + 1, 0, 1) - a);
  return (41000 + (y - 1987 + f) * 1000).toFixed(1);
}

// ---- the frame
const RW = 184, TOP = 76, SLOT = 64;  // the rail's blocks; TOP and SLOT as railTop() and railSlotH()
const RAIL = [K.tan, K.lav, K.peri, K.salmon, K.lav, K.blue, K.peri, K.tan];
function rail(active, claude) {
  const n = PAGES.length, r0 = 34;
  const blocks = PAGES.map((p, i) => {
    const on = p.id === active, y = TOP + i * SLOT, h = i === n - 1 ? H - y : SLOT - 6, c = on ? K.orange : RAIL[i % RAIL.length];
    const shape = i < n - 1 ? rect(0, y, RW, h, c)
      : `<path d="M0 ${y} H${RW} V572 A18 18 0 0 0 ${RW + 18} 590 H420 V600 H${r0} A${r0} ${r0} 0 0 1 0 ${H - r0} Z" fill="${c}"/>`;
    return `<g data-page="${p.id}" style="cursor:pointer">${shape}${on ? rect(RW + 4, y, 10, i < n - 1 ? h : 40, K.orange) : ""}
      ${text(RW - 12, y + 46, 30, K.black, p.label, end)}</g>`;
  }).join("");
  return blocks + rect(426, 590, 334, 10, K.salmon) + rect(766, 590, 496, 10, K.lav) + cap(1268, 590, W - 1268, 10, K.peri, false, true);
}
function usage(c) {  // the two Claude gauges, in windows cut out of the frame
  if (!c) return "";
  const one = (x, tag, w) => {
    if (!w) return "";
    const col = c.age > STALE_S ? K.peri : level(w.pct);
    return `<rect x="${x}" y="36" width="78" height="30" rx="7" fill="${K.black}"/>${text(x + 9, 58, 17, K.peri, tag)}${text(x + 70, 60, 25, col, Math.round(w.pct), end)}`;
  };
  return `<g data-page="claude" style="cursor:pointer">${one(12, "5H", c.five)}${one(96, "7D", c.week)}</g>`;
}
function frame(active, d, thick, title) {
  const tb = thick ? 30 : 12, ri = thick ? 34 : 28, ex = 470;
  const elbow = `<path d="M56 0 H${ex} V${tb} H${RW + ri} A${ri} ${ri} 0 0 0 ${RW} ${tb + ri} V70 H0 V56 A56 56 0 0 1 56 0 Z" fill="${K.tan}"/>`;
  let bar;
  if (thick) {
    const x1 = 1556, tx = x1 - width(title, 32);
    bar = rect(476, 0, 250, tb, K.lav) + rect(732, 0, tx - 14 - 96 - 732, tb, K.peri) + rect(tx - 14 - 90, 0, 90, tb, K.butter) + text(x1, 28.5, 32, K.orange, title, end) + cap(1568, 0, W - 1568, tb, K.tan, false, true);
  } else bar = rect(476, 0, 284, tb, K.lav) + rect(766, 0, 496, tb, K.peri) + cap(1268, 0, W - 1268, tb, K.butter, false, true);
  return elbow + bar + usage(d.claude) + rail(active, d.claude);
}
function gear(on) {  // Settings, top right
  const cx = 1561, cy = 53, r = 12, c = K.black;
  return cap(1530, 36, 62, 34, on ? K.orange : K.lav, true, true) + Array.from({ length: 8 }, (_, i) => {
    const a = i * Math.PI / 4, x = Math.cos(a), y = Math.sin(a);
    return `<line x1="${num(cx + x * 7)}" y1="${num(cy + y * 7)}" x2="${num(cx + x * r)}" y2="${num(cy + y * r)}" stroke="${c}" stroke-width="4.2"/>`;
  }).join("") + `<circle cx="${cx}" cy="${cy}" r="7" fill="none" stroke="${c}" stroke-width="3.8"/>`;
}
function strip(np) {  // now playing
  const S = STRIP, y = 38, h = 34, cy = y + h / 2, x0 = S.x + 168;
  const g = { prev: (x) => `<path d="M${x + 9} ${cy - 8} L${x - 3} ${cy} L${x + 9} ${cy + 8} Z M${x - 8} ${cy - 8} h4 v16 h-4 Z"/>`, next: (x) => `<path d="M${x - 9} ${cy - 8} L${x + 3} ${cy} L${x - 9} ${cy + 8} Z M${x + 4} ${cy - 8} h4 v16 h-4 Z"/>`,
    toggle: (x) => np.playing ? `<path d="M${x - 7} ${cy - 9} h5 v18 h-5 Z M${x + 2} ${cy - 9} h5 v18 h-5 Z"/>` : `<path d="M${x - 5} ${cy - 10} L${x + 10} ${cy} L${x - 5} ${cy + 10} Z"/>` };
  const b = stripButtons().map(([act, cx], i) => cap(i ? cx - 22 : S.x, y, i ? 44 : cx + 22 - S.x, h, act === "toggle" ? K.orange : K.peri, !i, false) + `<g fill="${K.black}">${g[act](cx)}</g>`).join("");
  const room = S.x + S.w - x0 - 30, t = fit(np.track, 24, room), left = room - width(t, 24) - 14, a = np.artist && left > 60 ? fit(np.artist, 24, left) : "";
  return b + text(x0, cy + 10, 24, K.tan, t) + (a ? text(x0 + width(t, 24) + 14, cy + 10, 24, K.lav, a) : "") + cap(S.x + S.w - 22, y, 22, h, K.peri, false, true);
}

// ---- pages
const wxStats = (c) => [["Feels", `${c.feels}\u00b0`], ["Humidity", `${c.hum}%`], ["Wind", `${c.wind} mph`], ["Hi / Lo", `${c.hi}\u00b0 / ${c.lo}\u00b0`]];
function weather(d) {
  const x0 = 236, x1 = 790, c = d.current, n = d.days.length, gap = 10, cw = (W - 24 - x0 - gap * (n - 1)) / n;
  const tw = width(d.time.hhmm, 200), hrs = d.hours.slice(0, 12), bw = (x1 - 40 - x0) / 12;
  const rain = hrs.map((h, i) => {
    const lit = Math.round(Math.max(0, h.pop) / 100 * 5), x = x0 + i * bw;
    return Array.from({ length: 5 }, (_, k) => rect(x, 408 - k * 9, bw - 8, 6, k < lit ? h.pop >= 25 ? K.blue : K.peri : K.dark)).join("") + (i % 3 === 0 ? text(x, 436, 18, K.peri, h.label) : "") + (h.pop >= 20 ? text(x + (bw - 8) / 2, 368, 16, K.blue, h.pop, mid) : "");
  }).join("");
  const days = d.days.map((day, i) => {
    const x = x0 + i * (cw + gap), col = i ? [K.lav, K.peri, K.tan][i % 3] : K.orange;
    return cap(x, 456, cw, 30, col, i === 0, i === n - 1) + text(x + 14 + (i ? 0 : 6), 482, 26, K.black, day.dow) + rect(x, 492, 8, 84, col) +
      icon(wmo(day.code)[1], x + 18, 500, 66) + text(x + cw - 6, 532, 38, K.tan, `${day.hi}\u00b0`, end) + text(x + cw - 6, 572, 30, K.peri, `${day.lo}\u00b0`, end);
  }).join("");
  return text(x0 - 6, 254, 190, K.orange, d.time.hhmm) + text(x0 + tw * 0.95 + 14, 254, 62, K.tan, d.time.ampm) + text(x0, 308, 38, K.lav, d.time.dateLine) +
    heading(x0, 326, x1 - 48 - x0, K.butter, "Rain chance, next 12 hours") + rain +
    rect(x1, 96, 10, 230, K.peri) + rect(x1, 332, 10, 60, K.butter) + rect(x1, 398, 10, 40, K.lav) +
    icon(wxIcon(c.code, c.night), 818, 94, 176) + text(1010, 254, 190, K.orange, `${c.temp}\u00b0`) + text(1310, 254, 46, K.tan, fit(wmo(c.code)[0], 46, 276)) +
    text(1310, 196, 24, K.lav, "Conditions") + rect(1310, 204, 266, 4, K.lav) +
    wxStats(c).map(([k, v], i) => row(824 + (i % 2) * 380, 292 + Math.floor(i / 2) * 60, 146, 46, [K.peri, K.lav, K.tan, K.butter][i], k, v, K.orange, 44)).join("") +
    rect(824, 418, W - 24 - 824, 4, K.salmon) + days;
}
function hourly(d) {
  const x0 = 236, n = Math.min(d.hours.length, 12), gap = 12, cw = (W - 24 - x0 - gap * (n - 1)) / n, hrs = d.hours.slice(0, n), temps = hrs.map((h) => h.temp);
  let lo = Math.min(d.current.lo, ...temps), hi = Math.max(d.current.hi, ...temps);
  const widen = Math.max(0, 10 - (hi - lo)) / 2;
  lo -= widen, hi += widen;
  return hrs.map((h, i) => {
    const x = x0 + i * (cw + gap), m = x + cw / 2, c = i ? [K.lav, K.peri][i % 2] : K.orange, k = 3 + Math.round((h.temp - lo) / (hi - lo) * 13), top = 470 - k * 13;
    return cap(x, 92, cw, 30, c, i === 0, i === n - 1) + text(m, 118, 25, K.black, h.label, mid) + icon(wxIcon(h.code, h.night), m - 27, 128, 54) +
      text(m, top - 14, 38, K.tan, `${h.temp}\u00b0`, mid) + Array.from({ length: k }, (_, j) => rect(x + 12, 460 - j * 13, cw - 24, 9, i ? (j === k - 1 ? K.butter : K.peri) : K.orange)).join("") +
      text(m, 510, 28, h.pop > 5 ? K.blue : K.peri, `${h.pop || 0}%`, mid);
  }).join("") + rect(x0, 474, W - 24 - x0, 4, K.salmon) + heading(x0, 536, W - 24 - x0, K.blue, "Rain chance");
}
function clock(d) {
  const s = d.sun || { rise: "\u2014", set: "\u2014", dayLen: "\u2014" }, tw = width(d.time.hhmm, 330), aw = width(d.time.ampm, 100), x = 906 - (tw + aw + 24) / 2;
  return text(x, 384, 330, K.orange, d.time.hhmm) + text(x + tw + 24, 384, 100, K.tan, d.time.ampm) + text(906, 452, 50, K.lav, d.time.dateLine, mid) +
    [["Sunrise", s.rise, K.butter], ["Daylight", s.dayLen, K.peri], ["Sunset", s.set, K.salmon]].map(([k, v, c], i) => row(236 + i * 452, 506, 180, 54, c, k, v, K.tan, 50)).join("");
}
function claude(d) {
  const c = d.claude, x0 = 236;
  if (!c) return text(906, 300, 60, K.orange, "No usage data", mid) + text(906, 350, 28, K.lav, "The status line sends it every 30 seconds while Claude Code runs", mid);
  const line = (y, col, name, pct, lamp, note) => cap(x0, y, 230, 92, col, true, false, 30) + text(x0 + 216, y + 80, 32, K.black, name, end) + meter(x0 + 238, y, 800, 92, pct ?? 0, 40, lamp) +
    text(x0 + 1062, y + 90, 104, pct == null ? K.peri : lamp, pct == null ? "\u2014" : `${Math.round(pct)}%`) + text(x0 + 238, y + 122, 25, K.peri, note);
  const win = (w) => w && w.resetIn ? `Resets in ${w.resetIn}, ${w.resetAt}` : "";
  const stale = c.age > STALE_S;
  return line(92, K.lav, "5-hour session", c.five?.pct, level(c.five?.pct ?? 0), win(c.five)) + line(236, K.peri, "7-day week", c.week?.pct, level(c.week?.pct ?? 0), win(c.week)) +
    line(380, K.tan, "Context", c.ctx?.pct, K.blue, c.ctx ? `${c.ctx.used} of ${c.ctx.size} tokens` : "") +
    row(x0, 526, 230, 46, K.butter, "Model", c.model || "\u2014", K.orange, 44) + text(W - 24, 566, 26, stale ? LEVEL.warn : K.peri, c.sample ? "Sample data" : stale ? `Stale, last heard ${ago(c.age)}` : `Live, ${ago(c.age)}`, end);
}
function launch(d) {
  const lp = d.launch;
  if (!lp || !lp.buttons || !lp.buttons.length) return text(906, 310, 60, K.orange, "No launch pad yet", mid) + text(906, 360, 28, K.lav, "Install the helper on the Mac: launchpad/install.sh", mid);
  const off = !lp.online;
  return launchTiles(lp.buttons.length).map((t, i) => {
    const b = lp.buttons[i], ix = t.x + (t.w - LAUNCH.icon) / 2, iy = t.y + 6;
    return launchIcon(b, ix, iy, LAUNCH.icon, off) + text(t.x + t.w / 2, iy + LAUNCH.icon + 25, 20, off ? K.peri : K.tan, fit(b.label || b.id, 20, t.w - 6), mid);
  }).join("");
}
function music(d) {
  const m = d.music, M = musicBox(), L = LIST, card = listCard(m, d.listMode, d.playlistsOk);
  const art = rect(M.artX, M.artY, M.art, M.art, K.dark), note = navIcon("music", M.artX + M.art / 2 - 60, M.artY + M.art / 2 - 60, 120, K.peri);
  const say = (a, b) => art + note + text(M.colX, 146, 46, K.orange, fit(a, 46, M.colW)) + text(M.colX, 190, 26, K.lav, fit(b, 26, M.colW)) + card;
  if (!m || m.setup) return say("Spotify isn't set up", "Add the Spotify app secrets to the Worker");
  if (!m.linked) return say("Spotify isn't linked", "Open /spotify/login on the dashboard's URL");
  if (m.error) return say("Spotify didn't answer", `Error ${m.error}, trying again shortly`);
  // One long control, cut where the round buttons' touch areas meet.
  const at = musicButtons(), buttons = at.map(([act, cx, cy], i) => {
    const l = i ? (at[i - 1][1] + at[i - 1][3] + cx - at[i][3]) / 2 + 3 : cx - 34, r = i < 4 ? (cx + at[i][3] + at[i + 1][1] - at[i + 1][3]) / 2 - 3 : cx + 34, y = cy - 42, h = 84;
    const on = act === "shuffle" ? !!m.shuffle : act === "repeat" ? m.repeat && m.repeat !== "off" : false;
    const g = act === "toggle" ? m.playing ? `<path d="M${cx - 20} ${cy - 25} h14 v50 h-14 Z M${cx + 6} ${cy - 25} h14 v50 h-14 Z"/>` : `<path d="M${cx - 15} ${cy - 27} L${cx + 27} ${cy} L${cx - 15} ${cy + 27} Z"/>`
      : act === "next" ? `<path d="M${cx - 18} ${cy - 18} L${cx + 6} ${cy} L${cx - 18} ${cy + 18} Z M${cx + 8} ${cy - 18} h8 v36 h-8 Z"/>` : act === "prev" ? `<path d="M${cx + 18} ${cy - 18} L${cx - 6} ${cy} L${cx + 18} ${cy + 18} Z M${cx - 16} ${cy - 18} h8 v36 h-8 Z"/>`
      : `<g fill="none" stroke="${K.black}" stroke-width="3.2">${act === "shuffle" ? `<path d="M${cx - 15} ${cy - 9} h6 c8 0 12 18 20 18 h5 M${cx - 15} ${cy + 9} h6 c8 0 12 -18 20 -18 h5 M${cx + 12} ${cy - 13} l5 4 l-5 4 M${cx + 12} ${cy + 5} l5 4 l-5 4"/>`
        : `<path d="M${cx - 12} ${cy + 3} v-5 a6 6 0 0 1 6 -6 h18 M${cx + 8} ${cy - 12} l4 4 l-4 4 M${cx + 12} ${cy - 3} v5 a6 6 0 0 1 -6 6 h-18 M${cx - 8} ${cy + 12} l-4 -4 l4 -4"/>`}</g>${act === "repeat" && m.repeat === "track" ? text(cx + 20, cy - 12, 18, K.black, "1") : ""}`;
    return cap(l, y, r - l, h, on || act === "toggle" ? K.orange : i % 2 ? K.lav : K.peri, i === 0, i === 4, 36) + `<g fill="${K.black}">${g}</g>`;
  }).join("");
  if (m.idle) return say("Nothing playing", "Start something on any Spotify device") + buttons;
  const p = m.duration ? Math.min(1, m.progress / m.duration) : 0, live = !d.clientProgress, B = NP.bar;
  return art + (m.artHref ? `<image x="${M.artX}" y="${M.artY}" width="${M.art}" height="${M.art}" preserveAspectRatio="xMidYMid slice" href="${m.artHref}"/>` : note) +
    rect(M.artX, M.artY + M.art + 6, M.art, 10, K.butter) + text(M.colX, 146, 46, K.orange, fit(m.track, 46, M.colW)) + text(M.colX, 192, 34, K.tan, fit(m.artist, 34, M.colW)) + text(M.colX, 228, 25, K.lav, fit(m.album, 25, M.colW)) + buttons +
    `<rect x="${B.x}" y="${B.y}" width="${B.w}" height="${B.h}" rx="5" fill="${K.dark}"/>` + (live && p > 0 ? `<rect x="${B.x}" y="${B.y}" width="${num(Math.max(10, B.w * p))}" height="${B.h}" rx="5" fill="${m.playing ? K.orange : K.lav}"/>` + text(B.x, NP.clock.y, 26, K.peri, mmss(m.progress)) : "") +
    text(B.x + B.w, NP.clock.y, 26, K.peri, mmss(m.duration), end) + card;
}
function listCard(m, mode, plsOk) {
  const L = LIST, pl = m && m.playlist, pls = mode === "playlists", pw = 150, x1 = L.x + L.w;
  const note = pls ? plsOk ? "" : "Link Spotify again to list playlists" : pl && !pl.none ? "" : !m || !m.linked || m.idle || m.error ? "Play a playlist, or pick one above" : !pl ? "Not playing from a playlist" : "Spotify only lists your own playlists";
  return cap(L.x, L.y, L.w - pw - 6, 50, K.peri, true, false) + text(L.x + 26, L.y + 37, 30, K.black, fit(pls ? "Your playlists" : pl && !pl.none ? pl.name : "Playlist", 30, L.w - pw - 50)) +
    cap(x1 - pw, L.y, pw, 50, K.orange, false, true) + text(x1 - pw / 2 - 4, L.y + 36, 27, K.black, pls ? "Back" : "Playlists", mid) +
    `<rect x="${L.x}" y="${L.y + 56}" width="${L.w}" height="${L.h - 56}" fill="${palette.card}"/>` + (note ? text(L.x + L.w / 2, L.y + L.h / 2 + 20, 24, K.peri, note, mid) : "");
}
function radar(d) {
  const R = RADAR, x = 1284, c = d.current, img = (h) => h ? `<image x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" preserveAspectRatio="none" clip-path="url(#rclip)" href="${h}"/>` : "";
  return `<clipPath id="rclip"><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}"/></clipPath><rect x="${R.dx}" y="${R.dy}" width="${R.dw}" height="${R.dh}" rx="${R.r}" fill="#18202f"/>${img(d.radarBaseHref)}${img(d.radarHref)}` +
    text(x, 64, 42, K.orange, "Radar") + text(x, 96, 24, K.lav, d.radarTime ? `As of ${d.radarTime}` : "NOAA reflectivity") + rect(x, 108, W - 14 - x, 6, K.lav) +
    text(x - 4, 270, 164, K.orange, `${c.temp}\u00b0`) + text(x, 322, 38, K.tan, fit(wmo(c.code)[0], 38, W - 14 - x)) +
    wxStats(c).map(([k, v], i) => row(x, 348 + i * 58, 128, 48, [K.peri, K.lav, K.tan, K.butter][i], k, v, K.orange, 40)).join("");
}
function space(d) {
  const S = SPACE, x = 1284, x1 = W - 14, f = spaceFacts(d), bw = (x1 - x) / Math.max(1, f.bars.length), base = 340, now = f.bars.findIndex((b) => b.future);
  const bars = f.bars.map((b, i) => Array.from({ length: Math.max(1, Math.round(Math.min(9, b.kp))) }, (_, k) => `<rect x="${num(x + i * bw)}" y="${base - 8 - k * 12}" width="${num(bw - 3)}" height="9" fill="${b.color}"${b.future ? ' fill-opacity="0.5"' : ""}/>`).join("")).join("");
  return `<rect x="${S.dx}" y="${S.dy}" width="${S.dw}" height="${S.dh}" rx="${S.r}" fill="#05060d"/>` + (d.spaceDraws ? "" : text(S.dx + S.dw / 2, H / 2, 30, K.peri, "The 3D view needs newer mirror firmware", mid)) +
    text(x, 64, 34, K.orange, "Space weather") + text(x, 96, 24, f.watch ? LEVEL.warn : K.lav, f.watch || "No storms expected") + rect(x, 108, x1 - x, 6, K.lav) +
    text(x - 3, 212, 104, K.orange, f.kp) + text(x1, 176, 24, K.peri, "Kp index", end) + text(x1, 210, 32, f.kpColor || K.peri, f.kpWord, end) + bars + rect(x, base + 4, x1 - x, 4, K.salmon) +
    (now > 0 ? text(x, base + 30, 20, K.peri, "Past day") + text(x1, base + 30, 20, K.peri, "Next 2 days", end) : "") +
    f.rows.map(([k, v], i) => cap(x, 388 + i * 66, x1 - x, 24, [K.peri, K.lav, K.butter][i], true, false) + text(x + 18, 407 + i * 66, 19, K.black, k) + text(x + 4, 445 + i * 66, 32, K.tan, fit(v.replace(" nT ", " nanotesla "), 32, x1 - x))).join("");
}
export const pages = { weather, hourly, clock, claude, launch, music, radar, space };
const THIN = ["radar", "space", "settings", "logs", "wifi", "games", "photos"];  // these fill the height: a slim bar on top

export const note = "The Next Generation";  // on its card on the Settings page

// Settings' tabs, as one row of blocks.
export function tabs(list, active) {
  return list.map((t, i) => {
    const on = t.id === active;
    return cap(t.x, t.y, t.w, t.h, on ? K.orange : [K.peri, K.lav][i % 2], i === 0, i === list.length - 1) + text(t.x + t.w - (i === list.length - 1 ? 22 : 12), t.y + 35, 26, K.black, t.label, end);
  }).join("");
}

// Shared pages, a little larger; not the font samples, nor the log's fixed columns.
function larger(svg, id) {
  if (id === "settings") return svg;
  const at = svg.indexOf("JetBrains"), end = at < 0 ? svg.length : at;
  return svg.slice(0, end).replace(/font-size="([\d.]+)"/g, (_, n) => `font-size="${num(n * palette.grow)}"`) + svg.slice(end);
}
// The whole page. body: dashboard.mjs's, for the pages that have none here.
export function render(d, page, hdr, body) {
  const id = page.id, thick = !THIN.includes(id), title = id === "weather" || id === "hourly" || id === "clock" ? `${d.place.split(",")[0]} ${page.label}` : id === "claude" ? "Claude usage" : page.label;
  const np = thick && id !== "music" ? d.np : null;
  const left = hdr.mark === "elgringo" ? `<g transform="translate(222 11)">${elgringo(0, { ink: K.tan })}</g>` : text(228, 66, 28, K.lav, `Stardate ${stardate(d.now)}`);
  const right = hdr.right || "", rw = 1512 - (STRIP.x + STRIP.w + 24);
  const svg = `<rect width="${W}" height="${H}" fill="${K.black}"/>` + frame(id, d, thick, title) + gear(["settings", "logs", "wifi", "games", "photos"].includes(id)) +
    (thick ? left + text(1512, 65, 25, K.peri, fit(right, 25, rw), end) + (np ? strip(np) : "") : "") + (pages[id] ? pages[id](d) : larger(body(), id));
  return caps(svg);
}
// LCARS speaks in capitals: every word drawn, not the markup or the entities.
export const caps = (svg) => svg.replace(/>([^<>]+)</g, (_, t) => `>${t.replace(/&\w+;|[^&]+/g, (m) => (m[0] === "&" ? m : m.toUpperCase()))}<`);
