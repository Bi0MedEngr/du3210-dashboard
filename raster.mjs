// What some looks do to a page on its way to pixels. Shared by the Worker, preview.mjs and the tools.
//   vga    (Windows 3.1): drawn at half size without smoothing, in lettering made of pixels, brought
//          down to the sixteen colors with the dither of the time, then every pixel doubled
//   bloom  (Cyberpunk): everything bright glows into what is around it
// Marks in the page: <!--raw X Y W H--> a picture to leave alone, <!--art X Y W H--> a photo, which
// gets the 216 colors of a better graphics card.
import WIDTHS from "./win93.mjs";

export const RASTER = { win31: "vga", cyber: "bloom" };

// ---- the lettering
const SIZES = { R: [], B: [], M: [] };
for (const k of Object.keys(WIDTHS)) SIZES[k[0]].push(+k.slice(1));
const of = (id, c) => { const n = c.charCodeAt(0); return n < 127 ? WIDTHS[id][0].charCodeAt(n - 32) - 48 : WIDTHS[id][1][c] ?? +id.slice(1) * 0.6; };
export function strike(size, bold, s = "") {  // the nearest size that has all of these characters
  const w = bold ? "B" : "R", can = SIZES[w].filter((n) => n <= 16 || [...s].every((c) => c.charCodeAt(0) >= 127 ? WIDTHS[w + n][1][c] : of(w + n, c) > 0)), t = size / 2 + (bold ? 0 : 0.5);
  return w + can.reduce((a, b) => (Math.abs(b - t) <= Math.abs(a - t) ? b : a));
}
export const width93 = (s, size, bold) => { const id = strike(size, bold, String(s)); return 2 * [...String(s)].reduce((n, c) => n + of(id, c), 0); };
const get = (a, k) => new RegExp(`(?:^|\\s)${k}="([^"]*)"`).exec(a)?.[1], drop = (a) => a.replace(/\s(?:font-(?:family|size|weight)|letter-spacing)="[^"]*"/g, "");
function retype(svg) {
  return svg.replace(/<text\b([^>]*)>([\s\S]*?)<\/text>/g, (all, a, body) => {
    const fam = get(a, "font-family"), size = +get(a, "font-size"), bold = +(get(a, "font-weight") || 400) >= 600;
    if (!size || (fam && !fam.includes("Dash93")) || fam?.includes(" M")) return all;
    const face = (sz, b, s) => { const id = strike(sz, b, s.replace(/<[^>]*>/g, "").replace(/&[a-z]+;/g, "&")); return ` font-family="'Dash93 ${id}', 'DejaVu Sans'" font-size="${2 * id.slice(1)}"`; };
    const inner = body.replace(/<tspan\b([^>]*)>([^<]*)/g, (t, b, s) => `<tspan${drop(b)}${face(+(get(b, "font-size") || size), +(get(b, "font-weight") || (bold ? 700 : 400)) >= 600, s)}>${s}`);
    return `<text${drop(a)}${face(size, bold, body)}>${inner}</text>`;
  });
}

// ---- sixteen colors
const VGA = [0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0, 0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff];
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5].map((v) => (v + 0.5) / 16 - 0.5);
// Colors of the shared pages that mean something: solid, not dithered.
const SOLID = new Map([[0x4cd97b, 0x008000], [0xffc83d, 0xffff00], [0xff5a5a, 0xff0000], [0x5d6a80, 0x808080],
  [0xe2452c, 0xff0000], [0xc9a227, 0x808000], [0x3fb6e8, 0x008080], [0x9fbf3b, 0x008000], [0x35c28b, 0x800080], [0xe9eef7, 0x0000ff], [0x70bef5, 0x000080],
  [0xff7a4d, 0x800000], [0xb98cff, 0xff00ff], [0xffd166, 0x000000], [0xff9a3c, 0xff0000], [0xe8503a, 0x800000]]);  // the games' names
for (const c of VGA) SOLID.set(c, c);
// Any other color: the two of the sixteen that mix to it best, and how much of the second. Two that
// are far apart cost extra, they make noise.
const RGB = VGA.map((c) => [c >> 16, c >> 8 & 255, c & 255]), far = (a, b) => (a[0] - b[0]) ** 2 * 0.3 + (a[1] - b[1]) ** 2 * 0.59 + (a[2] - b[2]) ** 2 * 0.11, PAIRS = [];
for (let i = 0; i < 16; i++) for (let j = i; j < 16; j++) PAIRS.push([VGA[i], VGA[j], RGB[i], RGB[j], far(RGB[i], RGB[j])]);
function mixOf(r, g, b) {
  const c = [r, g, b];
  let best = 1e12, to = null;
  for (const [i, j, p, q, d] of PAIRS) {
    const n = (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 + (q[2] - p[2]) ** 2, t = n ? Math.max(0, Math.min(1, ((r - p[0]) * (q[0] - p[0]) + (g - p[1]) * (q[1] - p[1]) + (b - p[2]) * (q[2] - p[2])) / n)) : 0;
    const k = Math.round(t * 8) / 8, e = far(c, [p[0] + (q[0] - p[0]) * k, p[1] + (q[1] - p[1]) * k, p[2] + (q[2] - p[2]) * k]) + (k > 0 && k < 1 ? d * 0.05 : 0);
    if (e < best) best = e, to = [i, j, k];
  }
  return to;
}
const MIX = new Map();  // by color, five bits of each
const regions = (svg, k) => [...svg.matchAll(new RegExp(`<!--${k} ([\\d.]+) ([\\d.]+) ([\\d.]+) ([\\d.]+)-->`, "g"))].map((m) => m.slice(1).map(Number));
function vga({ width: w, height: h, pixels: p }, svg) {
  const kind = new Uint8Array(w * h), out = new Uint8Array(w * h * 16), o32 = new Uint32Array(out.buffer);
  for (const [k, name] of [[1, "raw"], [2, "art"]]) for (const [x, y, rw, rh] of regions(svg, name)) for (let j = Math.max(0, Math.round(y / 2)); j < Math.min(h, Math.round((y + rh) / 2)); j++) kind.fill(k, j * w + Math.max(0, Math.round(x / 2)), j * w + Math.min(w, Math.round((x + rw) / 2)));
  let last = -1, lastTo = 0;
  for (let y = 0, i = 0; y < h; y++) for (let x = 0; x < w; x++, i++) {
    const r = p[i * 4], g = p[i * 4 + 1], b = p[i * 4 + 2], a = p[i * 4 + 3], c = r << 16 | g << 8 | b;
    let to = c;
    if (c === last && kind[i] === 0) to = lastTo;
    else if (kind[i] === 2) { const t = BAYER[(y & 3) * 4 + (x & 3)] + 0.5, q = (v) => Math.floor(v / 51 + t) * 51; to = Math.min(255, q(r)) << 16 | Math.min(255, q(g)) << 8 | Math.min(255, q(b)); last = -1; }
    else if (kind[i] === 0) {
      const s = SOLID.get(c);
      if (s !== undefined) last = c, lastTo = to = s;
      else {
        const key = (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
        let m = MIX.get(key);
        if (!m) MIX.set(key, m = mixOf(r | r >> 5, g | g >> 5, b | b >> 5));
        to = BAYER[(y & 3) * 4 + (x & 3)] + 0.5 < m[2] ? m[1] : m[0], last = -1;
      }
    }
    const v = (a << 24 | (to & 255) << 16 | (to >> 8 & 255) << 8 | to >> 16) >>> 0, q = (y * 2 * w + x) * 2;
    o32[q] = o32[q + 1] = o32[q + 2 * w] = o32[q + 2 * w + 1] = v;
  }
  return { width: w * 2, height: h * 2, pixels: out };
}

// ---- glow
// A copy at a quarter of the size, without what is dark, blurred twice (close and wide), is added back.
// Where nearly everything is bright already (inside a yellow label) little is, so black letters stay black.
const CELL = 4, NEAR = 1, FAR = 4;
function box(src, w, h, r) {  // a running average along both axes
  const k = 1 / (2 * r + 1), row = w * 3, tmp = new Float32Array(src.length), out = new Float32Array(src.length), sum = new Float32Array(row);
  for (let y = 0; y < h; y++) {
    const a = y * row;
    let s0 = 0, s1 = 0, s2 = 0;
    for (let x = 0; x < r * 3; x += 3) s0 += src[a + x], s1 += src[a + x + 1], s2 += src[a + x + 2];
    for (let x = 0; x < row; x += 3) {
      const i = x + r * 3, o = x - r * 3 - 3;
      if (i < row) s0 += src[a + i], s1 += src[a + i + 1], s2 += src[a + i + 2];
      if (o >= 0) s0 -= src[a + o], s1 -= src[a + o + 1], s2 -= src[a + o + 2];
      tmp[a + x] = s0 * k, tmp[a + x + 1] = s1 * k, tmp[a + x + 2] = s2 * k;
    }
  }
  for (let y = 0; y < Math.min(r, h); y++) for (let i = 0; i < row; i++) sum[i] += tmp[y * row + i];
  for (let y = 0; y < h; y++) {
    const add = (y + r) * row, sub = (y - r - 1) * row, a = y * row;
    if (y + r < h) for (let i = 0; i < row; i++) sum[i] += tmp[add + i];
    if (sub >= 0) for (let i = 0; i < row; i++) sum[i] -= tmp[sub + i];
    for (let i = 0; i < row; i++) out[a + i] = sum[i] * k;
  }
  return out;
}
function bloom(img, svg) {
  const { width: w, height: h, pixels: p } = img, cw = Math.ceil(w / CELL), ch = Math.ceil(h / CELL), src = new Float32Array(cw * ch * 3), q32 = new Uint32Array(p.buffer, p.byteOffset, w * h);
  for (let j = 0, o = 0; j < ch; j++) for (let i = 0; i < cw; i++, o += 3) {
    let r = 0, g = 0, b = 0;
    for (let n = 0; n < 4; n++) {
      const y = j * CELL + (n & 2), x = i * CELL + 1 + 2 * (n & 1);
      if (y >= h || x >= w) continue;
      const v = q32[y * w + x], vr = v & 255, vg = v >> 8 & 255, vb = v >> 16 & 255;
      if (vr > 96 || vg > 96 || vb > 96) r += vr, g += vg, b += vb;
    }
    src[o] = r / 4, src[o + 1] = g / 4, src[o + 2] = b / 4;
  }
  for (const [x, y, rw, rh] of [...regions(svg, "raw"), ...regions(svg, "art")]) for (let j = Math.floor(y / CELL); j < Math.min(ch, Math.ceil((y + rh) / CELL)); j++) src.fill(0, (j * cw + Math.floor(x / CELL)) * 3, (j * cw + Math.min(cw, Math.ceil((x + rw) / CELL))) * 3);
  const a = box(src, cw, ch, NEAR), b = box(box(src, cw, ch, FAR), cw, ch, FAR);
  for (let i = 0; i < a.length; i += 3) {
    const l = Math.max(a[i], a[i + 1], a[i + 2]) / 255, k = Math.max(0, 1 - 1.35 * l), near = 0.42 * k * k, wide = 0.7 * k;
    for (let c = 0; c < 3; c++) a[i + c] = Math.max(0, a[i + c] * near + b[i + c] * wide - 3);  // -3: none of what would only show as stripes
  }
  const n3 = cw * 3, row = new Float32Array(n3 + 3), T = [0.625, 0.875, 0.125, 0.375], D = [-1, -1, 0, 0];  // the four pixels of a cell, between it and a neighbor
  for (let y = 0; y < h; y++) {
    const j0 = (y >> 2) + D[y & 3], t = T[y & 3], j = Math.max(0, j0) * n3, j2 = Math.min(ch - 1, j0 + 1) * n3;
    for (let i = 0; i < n3; i++) row[i] = a[j + i] * (1 - t) + a[j2 + i] * t;
    for (let i = 0; i < cw; i++) {
      const m = i * 3, l = i ? m - 3 : m, r = i < cw - 1 ? m + 3 : m;
      if (row[m] + row[m + 1] + row[m + 2] + row[l] + row[l + 1] + row[l + 2] + row[r] + row[r + 1] + row[r + 2] < 1) continue;
      for (let e = 0; e < 4 && i * 4 + e < w; e++) {
        const t2 = T[e], u = e < 2 ? l : m, v = e < 2 ? m : r, at = y * w + i * 4 + e, c = q32[at];
        const cr = (c & 255) + row[u] * (1 - t2) + row[v] * t2, cg = (c >> 8 & 255) + row[u + 1] * (1 - t2) + row[v + 1] * t2, cb = (c >> 16 & 255) + row[u + 2] * (1 - t2) + row[v + 2] * t2;
        q32[at] = 0xff000000 | (cb > 255 ? 255 : cb) << 16 | (cg > 255 ? 255 : cg) << 8 | (cr > 255 ? 255 : cr);
      }
    }
  }
  return img;
}

// The pictures that don't glow, for the mirror, which adds the glow itself (client/glow.c): "x y w h" each.
export const skips = (svg, font) => RASTER[font] !== "bloom" ? "" : [...regions(svg, "raw"), ...regions(svg, "art")].map((r) => r.map(Math.round).join(" ")).join(" ");
// The page as pixels. draw(svg, options) is resvg; dark: no glow, it is added later or the picture goes over a page.
export function rasterize(svg, font, draw, dark) {
  const how = RASTER[font];
  if (how === "vga") return vga(draw(retype(svg), { fitTo: { mode: "zoom", value: 0.5 }, shapeRendering: 0, textRendering: 0 }), svg);
  const img = draw(svg, {});
  return how === "bloom" && !dark ? bloom({ width: img.width, height: img.height, pixels: img.pixels }, svg) : img;
}
