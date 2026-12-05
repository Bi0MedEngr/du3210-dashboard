import { initWasm, Resvg } from "@resvg/resvg-wasm";
import resvgWasm from "@resvg/resvg-wasm/index_bg.wasm";
import regularTtf from "../../fonts/DejaVuSans.ttf";
import boldTtf from "../../fonts/DejaVuSans-Bold.ttf";
import { renderSVG, PAGES, tapTargets } from "../../dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE, radarUrl, buildClaude } from "../../data.mjs";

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

function same(a, b) {
  const x = new TextEncoder().encode(a), y = new TextEncoder().encode(b);
  return x.byteLength === y.byteLength && crypto.subtle.timingSafeEqual(x, y);
}

// Optional gate for the usage data: only enforced when the DASH_KEY secret is set.
const keyOk = (url, env) => !env.DASH_KEY || same(url.searchParams.get("key") || "", env.DASH_KEY);

async function claudeUsage(env, cfg) {
  if (!env.RELAY_TOKEN) return null;
  try {
    const req = new Request(`${env.RELAY_URL}/usage`, { headers: { authorization: `Bearer ${env.RELAY_TOKEN}` } });
    // Deployed Workers can't fetch another workers.dev Worker on the same account; use the service binding.
    const r = await (env.RELAY ? env.RELAY.fetch(req) : fetch(req));
    return r.ok ? buildClaude(await r.json(), new Date(), cfg.tz) : null;
  } catch {
    return null;
  }
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname === "/health") return new Response("ok");
    if (url.pathname === "/layout.txt") return new Response(tapTargets(), { headers: { "content-type": "text/plain", "cache-control": "no-store" } });

    const cfg = resolveConfig(url.search);
    if (url.pathname === "/claude.json") {
      if (!keyOk(url, env)) return new Response("unauthorized\n", { status: 401, headers: { "access-control-allow-origin": "*" } });
      return Response.json(await claudeUsage(env, cfg), { headers: { "cache-control": "no-store", "access-control-allow-origin": "*" } });
    }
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

    data.claude = keyOk(url, env) ? await claudeUsage(env, cfg) : null;

    const svg = renderSVG(data, { page });
    await ensureWasm();
    const resvg = new Resvg(svg, {
      font: { fontBuffers: [REG, BOLD], defaultFontFamily: "DejaVu Sans", loadSystemFonts: false },
    });
    const png = resvg.render().asPng();

    return new Response(png, {
      headers: {
        "content-type": "image/png",
        "cache-control": "no-store",
        "access-control-allow-origin": "*",
      },
    });
  },
};
