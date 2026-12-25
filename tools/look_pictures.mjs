// The small pictures of the looks on the Settings page: Weather with sample data in each look, at
// the size they are shown, to worker/assets/look_ID.png. Run again when a look or the cards change.
// Usage: node tools/look_pictures.mjs   (needs npm install in worker/)
import { readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { renderSVG, LOOKS, FONTS, lookPic, H, W } from "../dashboard.mjs";
import { SAMPLE, resolveConfig } from "../data.mjs";
import { rasterize } from "../raster.mjs";
const at = (p) => new URL(p, import.meta.url), { initWasm, Resvg } = createRequire(at("../worker/package.json"))("@resvg/resvg-wasm");
await initWasm(readFileSync(at("../worker/node_modules/@resvg/resvg-wasm/index_bg.wasm")));
const file = (n) => ["Regular", "Bold"].flatMap((s) => { try { return [readFileSync(at(`../fonts/${n}-${s}.ttf`))]; } catch { return []; } }), ttc = (n) => { try { return [readFileSync(at(`../fonts/${n}.ttc`))]; } catch { return []; } };
const now = new Date("2026-12-23T20:05:00Z"), d = { ...SAMPLE(now, resolveConfig("")), np: null }, pic = lookPic();
for (const { id } of LOOKS) {
  const font = id === "standard" ? "inter" : id, f = FONTS.find((q) => q.id === font), svg = renderSVG({ ...d, fontId: font }, { page: "weather", font });
  const options = { font: { fontBuffers: [...file("DejaVuSans"), ...file(f.file), ...ttc(f.file)], defaultFontFamily: "DejaVu Sans", loadSystemFonts: false } };
  const big = rasterize(svg, font, (s, o) => new Resvg(s, { ...options, ...o }).render()), px = big.pixels;
  const out = [], sx = big.width / pic.w, sy = big.height / pic.h;  // each pixel: the mean of what it covers
  for (let y = 0; y < pic.h; y++) for (let x = 0; x < pic.w; x++) {
    const m = [0, 0, 0];
    let n = 0;
    for (let v = Math.floor(y * sy); v < Math.min(big.height, (y + 1) * sy); v++) for (let u = Math.floor(x * sx); u < Math.min(big.width, (x + 1) * sx); u++, n++) for (let c = 0; c < 3; c++) m[c] += px[(v * big.width + u) * 4 + c];
    out.push(m.map((v) => Math.round(v / n).toString(16).padStart(2, "0")).join(""));
  }
  const { default: zlib } = await import("node:zlib"), raw = Buffer.alloc(pic.h * (1 + pic.w * 3));
  for (let y = 0; y < pic.h; y++) for (let x = 0; x < pic.w; x++) Buffer.from(out[y * pic.w + x], "hex").copy(raw, y * (1 + pic.w * 3) + 1 + x * 3);
  const chunk = (t, b) => { const o = Buffer.alloc(12 + b.length); o.writeUInt32BE(b.length), o.write(t, 4), b.copy(o, 8), o.writeUInt32BE(zlib.crc32(o.subarray(4, 8 + b.length)), 8 + b.length); return o; }, head = Buffer.alloc(13);
  head.writeUInt32BE(pic.w), head.writeUInt32BE(pic.h, 4), head.set([8, 2, 0, 0, 0], 8);
  const png = Buffer.concat([Buffer.from("89504e470d0a1a0a", "hex"), chunk("IHDR", head), chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
  writeFileSync(at(`../worker/assets/look_${id}.png`), png), console.log(id, `${pic.w}x${pic.h}`, png.length);
}
