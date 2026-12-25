// What the newer looks share (winamp.mjs, pipboy.mjs, win31.mjs): text that is measured, not guessed,
// beveled boxes, seven-segment digits and line icons. No layout and no colors of its own.
import { W, H, esc } from "./dashboard.mjs";

export const num = (v) => Math.round(v * 10) / 10;
export const end = 'text-anchor="end"', mid = 'text-anchor="middle"';
export const deg = (v) => `${v}\u00b0`;
export const rect = (x, y, w, h, c, more = "") => `<rect x="${num(x)}" y="${num(y)}" width="${num(w)}" height="${num(h)}" fill="${c}" ${more}/>`;
export const line = (d, c, w = 2, more = "") => `<path d="${d}" fill="none" stroke="${c}" stroke-width="${w}" ${more}/>`;
export const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

// Text in a look's font. adv: the advance of the characters from the space up, in thousandths of
// an em (or one number for them all); wide: of the ellipsis, the degree sign and anything else.
export function lettering(adv, wide = [600, 600, 600], weight = "") {
  const of = (c) => c === "\u2026" ? wide[0] : c === "\u00b0" ? wide[1] : typeof adv === "number" ? adv : adv[c.charCodeAt(0) - 32] ?? wide[2];
  const width = (s, size) => [...String(s)].reduce((n, c) => n + of(c), 0) * size / 1000;
  const fit = (s, size, w) => {
    let t = String(s ?? "");
    if (width(t, size) <= w) return t;
    while (t && width(`${t}\u2026`, size) > w) t = t.slice(0, -1);
    return `${t.trimEnd()}\u2026`;
  };
  const text = (x, y, size, c, s, more = "") => `<text x="${num(x)}" y="${num(y)}" font-size="${size}" ${weight} fill="${c}" ${more}>${esc(s)}</text>`;
  return { width, fit, text };
}

// Light from the top left: two edges light, two dark, t wide. A pressed or sunken box has them swapped.
export const bevel = (x, y, w, h, face, hi, lo, t = 2) => (face ? rect(x, y, w, h, face) : "") +
  `<path d="M${num(x)} ${num(y + h)} V${num(y)} H${num(x + w)} l${-t} ${t} H${num(x + t)} V${num(y + h - t)} Z" fill="${hi}"/><path d="M${num(x + w)} ${num(y)} V${num(y + h)} H${num(x)} l${t} ${-t} H${num(x + w - t)} V${num(y + t)} Z" fill="${lo}"/>`;

// Seven-segment digits, h tall, from the top left corner; every segment that is off shows faintly.
const SEG = { 0: "abcdef", 1: "bc", 2: "abdeg", 3: "abcdg", 4: "bcfg", 5: "acdfg", 6: "acdefg", 7: "abc", 8: "abcdefg", 9: "abcdfg", "-": "g", " ": "", "\u2014": "g" };
const cell = (h) => ({ w: h * 0.54, t: h * 0.125 });
export function seg7Width(s, h) {
  const { w, t } = cell(h);
  return [...String(s)].reduce((n, c) => n + (c === ":" ? t * 2.6 : c === "." ? t * 1.6 : c === "\u00b0" ? h * 0.3 : w + t * 0.85), 0) - t * 0.85;
}
export function seg7(x, y, h, s, on, off) {
  const { w, t } = cell(h), g = t * 0.1, k = t / 2, m = h / 2;
  const bar = (x0, y0, x1) => `M${num(x0 + g)} ${num(y0)} l${num(k)} ${num(-k)} H${num(x1 - k - g)} l${num(k)} ${num(k)} l${num(-k)} ${num(k)} H${num(x0 + k + g)} Z`;
  const post = (x0, y0, y1) => `M${num(x0)} ${num(y0 + g)} l${num(k)} ${num(k)} V${num(y1 - k - g)} l${num(-k)} ${num(k)} l${num(-k)} ${num(-k)} V${num(y0 + k + g)} Z`;
  let lit = "", dark = "";
  for (const c of String(s)) {
    if (c === ":") { for (const f of [0.3, 0.7]) lit += `M${num(x + t * 0.35)} ${num(y + h * f - k)} h${num(t)} v${num(t)} h${num(-t)} Z`; x += t * 2.6; continue; }
    if (c === ".") { lit += `M${num(x)} ${num(y + h - t)} h${num(t)} v${num(t)} h${num(-t)} Z`; x += t * 1.6; continue; }
    if (c === "\u00b0") { const q = h * 0.22, i = q * 0.32; lit += `M${num(x)} ${num(y)} h${num(q)} v${num(q)} h${num(-q)} Z m${num(i)} ${num(i)} v${num(q - 2 * i)} h${num(q - 2 * i)} v${num(2 * i - q)} Z`; x += h * 0.3; continue; }
    const l = x + k, r = x + w - k, a = y + k, d = y + h - k, c7 = y + m;
    const part = { a: bar(l, a, r), g: bar(l, c7, r), d: bar(l, d, r), f: post(l, a, c7), b: post(r, a, c7), e: post(l, c7, d), c: post(r, c7, d) };
    for (const [n, p] of Object.entries(part)) if ((SEG[c] ?? "").includes(n)) lit += p; else dark += p;
    x += w + t * 0.85;
  }
  return (off && dark ? `<path d="${dark}" fill="${off}"/>` : "") + `<path d="${lit}" fill="${on}" fill-rule="evenodd"/>`;
}

// Pixel art: rows of characters, one color for each; runs become one rectangle.
export function pixels(rows, x, y, k, colors) {
  const by = {};
  rows.forEach((r, j) => { for (let i = 0; i < r.length;) { let n = 1; while (r[i + n] === r[i]) n++; if (colors[r[i]]) (by[r[i]] ??= []).push(`M${num(x + i * k)} ${num(y + j * k)}h${num(n * k)}v${k}h${num(-n * k)}z`); i += n; } });
  return Object.entries(by).map(([c, d]) => `<path d="${d.join("")}" fill="${colors[c]}" shape-rendering="crispEdges"/>`).join("");
}
export const LLAMA = [  // drawn for this
  "..x..x..........",
  "..xx.xx.........",
  "..xxxxx.........",
  ".xx.xxx.........",
  "xxxxxxx.........",
  "xxxxxxx.........",
  "...xxxx.........",
  "...xxxx.......x.",
  "...xxxxx.....xxx",
  "...xxxxxxxxxxxxx",
  "...xxxxxxxxxxxx.",
  "...xxxxxxxxxxxx.",
  "....xxxxxxxxxxx.",
  "....xxxxxxxxxx..",
  "....xx.xx.xx.xx.",
  "....xx.xx.xx.xx.",
  "....xx.xx.xx.xx.",
  "....xx.xx.xx.xx.",
];

// Weather as lines (100 x 100 box). k: { sun, moon, cloud, fill, rain, snow, bolt, fog }
export function wxLines(key, x, y, s, k, w = s > 90 ? 3.6 : 5) {
  const draw = (d, c, fill = "none") => `<path d="${d}" fill="${fill}" stroke="${c}" stroke-width="${w}" stroke-linecap="round" stroke-linejoin="round"/>`, at = (dx, dy, z, g) => `<g transform="translate(${dx} ${dy}) scale(${z})">${g}</g>`;
  const ray = Array.from({ length: 8 }, (_, i) => { const a = i * Math.PI / 4, c = Math.cos(a), q = Math.sin(a); return `M${num(50 + c * 29)} ${num(50 + q * 29)} L${num(50 + c * 40)} ${num(50 + q * 40)}`; }).join(" ");
  const sun = draw(`M69 50 A19 19 0 1 0 31 50 A19 19 0 1 0 69 50 Z ${ray}`, k.sun), moon = draw("M50.3 18 A32 32 0 1 0 78.9 63.7 A27 27 0 0 1 50.3 18 Z", k.moon, k.fill);
  const cloud = draw("M28 68 a18 18 0 0 1 2 -35 a24 24 0 0 1 45 -3 a16 16 0 0 1 1 38 Z", k.cloud, k.fill), drops = (n) => draw(Array.from({ length: n }, (_, i) => `M${34 + i * 16} 76 l-4 14`).join(" "), k.rain);
  const g = { sun, moon, pcloud: at(-6, -10, 0.72, sun) + cloud, pcloudN: at(-4, -12, 0.72, moon) + cloud, cloud, fog: cloud + draw("M20 79 H82 M28 90 H74", k.fog), drizzle: cloud + drops(2), rain: cloud + drops(3),
    snow: cloud + [34, 50, 66].map((cx, i) => `<circle cx="${cx}" cy="${i === 1 ? 88 : 80}" r="3.6" fill="${k.snow}"/>`).join(""), storm: cloud + draw("M54 60 l-11 17 h12 l-6 15", k.bolt) }[key] || cloud;
  return `<g transform="translate(${num(x)} ${num(y)}) scale(${s / 100})">${g}</g>`;
}

// ---- the player's glyphs, k times 20 pixels
export const PLAY = (cx, cy, k) => `M${num(cx - 5 * k)} ${num(cy - 10 * k)} L${num(cx + 10 * k)} ${cy} L${num(cx - 5 * k)} ${num(cy + 10 * k)} Z`;
export const PAUSE = (cx, cy, k) => `M${num(cx - 7 * k)} ${num(cy - 9 * k)} h${5 * k} v${18 * k} h${-5 * k} Z M${num(cx + 2 * k)} ${num(cy - 9 * k)} h${5 * k} v${18 * k} h${-5 * k} Z`;
export const SKIP = (cx, cy, k, s) => `M${num(cx - 9 * k * s)} ${num(cy - 9 * k)} L${num(cx + 3 * k * s)} ${cy} L${num(cx - 9 * k * s)} ${num(cy + 9 * k)} Z M${num(cx + 4 * k * s)} ${num(cy - 9 * k)} h${4 * k * s} v${18 * k} h${-4 * k * s} Z`;
export const SHUFFLE = (cx, cy) => `M${cx - 15} ${cy - 9} h6 c8 0 12 18 20 18 h5 M${cx - 15} ${cy + 9} h6 c8 0 12 -18 20 -18 h5 M${cx + 12} ${cy - 13} l5 4 l-5 4 M${cx + 12} ${cy + 5} l5 4 l-5 4`;
export const REPEAT = (cx, cy) => `M${cx - 12} ${cy + 3} v-5 a6 6 0 0 1 6 -6 h18 M${cx + 8} ${cy - 12} l4 4 l-4 4 M${cx + 12} ${cy - 3} v5 a6 6 0 0 1 -6 6 h-18 M${cx - 8} ${cy + 12} l-4 -4 l4 -4`;

// Minutes since midnight of "7:42 PM", and how much of the daylight is over (0 before, 1 after).
export const minutes = (s) => { const m = /(\d+):(\d+)\s*([AP])/.exec(s || ""); return m ? (m[1] % 12) * 60 + +m[2] + (m[3] === "P" ? 720 : 0) : null; };
export function daylight(d) {
  const a = minutes(d.sun?.rise), b = minutes(d.sun?.set), t = minutes(`${d.time.hhmm} ${d.time.ampm}`);
  return a === null || b === null || t === null || b <= a ? null : clamp((t - a) / (b - a), 0, 1);
}
// Why the Music page's list is empty, in a few words.
export function listNote(m, mode, plsOk) {
  const pl = m && m.playlist;
  return mode === "playlists" ? plsOk ? "" : "Link Spotify again to list playlists" : pl && !pl.none ? "" : !m || !m.linked || m.idle || m.error ? "Play a playlist, or pick one above" : !pl ? "Not playing from a playlist" : "Spotify only lists your own playlists";
}
export function musicTrouble(m) {  // [title, text] when there is no player to show
  return !m || m.setup ? ["Spotify isn't set up", "Add the Spotify app secrets to the Worker"] : !m.linked ? ["Spotify isn't linked", "Open /spotify/login on the dashboard's URL"] : m.error ? ["Spotify didn't answer", `Error ${m.error}, trying again shortly`] : null;
}
export const FULL = ["radar", "space", "settings", "logs", "wifi", "games", "photos"];  // pages that fill the height: no header
export const page = (bg) => rect(0, 0, W, H, bg);
