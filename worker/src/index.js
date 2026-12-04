import { initWasm, Resvg } from "@resvg/resvg-wasm";
import resvgWasm from "@resvg/resvg-wasm/index_bg.wasm";
import regularTtf from "../../fonts/DejaVuSans.ttf";
import boldTtf from "../../fonts/DejaVuSans-Bold.ttf";
import { renderSVG, PAGES } from "../../dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE, radarUrl } from "../../data.mjs";

const REG = new Uint8Array(regularTtf);
const BOLD = new Uint8Array(boldTtf);

let wasmReady;
function ensureWasm() {
  if (!wasmReady) wasmReady = initWasm(resvgWasm);
  return wasmReady;
}

function b64(bytes) {
  let s = "";
  for (let i = 0; i < bytes.length; i += 0x8000) s += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x8000));
  return btoa(s);
}

export default {
  async fetch(request) {
    const url = new URL(request.url);
    if (url.pathname === "/health") return new Response("ok");

    const cfg = resolveConfig(url.search);
    let page = url.searchParams.get("page");
    if (!PAGES.some((p) => p.id === page)) page = PAGES[0].id;

    let data;
    try {
      data = buildData(new Date(), await getWeather(cfg), cfg);
    } catch {
      data = SAMPLE(new Date(), cfg);
    }

    data.radarHref = null;
    if (page === "radar") {
      try {
        const r = await fetch(radarUrl(cfg.radar), { cf: { cacheTtl: 120, cacheEverything: true } });
        if (r.ok) data.radarHref = `data:image/gif;base64,${b64(new Uint8Array(await r.arrayBuffer()))}`;
      } catch { /* leave null -> placeholder */ }
    }

    const svg = renderSVG(data, { page });
    await ensureWasm();
    const resvg = new Resvg(svg, {
      font: { fontBuffers: [REG, BOLD], defaultFontFamily: "DejaVu Sans", loadSystemFonts: false },
    });
    const png = resvg.render().asPng();

    return new Response(png, {
      headers: {
        "content-type": "image/png",
        "cache-control": "public, max-age=60",
        "access-control-allow-origin": "*",
      },
    });
  },
};
