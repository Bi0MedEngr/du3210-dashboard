import { initWasm, Resvg } from "@resvg/resvg-wasm";
import resvgWasm from "@resvg/resvg-wasm/index_bg.wasm";
import regularTtf from "../../fonts/DejaVuSans.ttf";
import boldTtf from "../../fonts/DejaVuSans-Bold.ttf";
import { renderSVG, PAGES, tapTargets, radarGeometry } from "../../dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE, radarUrl, radarLoopUrl, buildClaude } from "../../data.mjs";

const REG = new Uint8Array(regularTtf);
const BOLD = new Uint8Array(boldTtf);

let wasmReady;

// Rendering is close to the free plan's CPU limit (error 1102 -> 503), so keep each
// rendered page for a short while in the isolate; workers.dev has no Cache API.
const RENDERED = new Map();
const RENDER_TTL_MS = 20000;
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
    // Device radar animation: where to draw (/radar.txt) and the NWS loop itself, passed
    // through untouched so the Worker spends no CPU on it.
    if (url.pathname === "/radar.txt") return new Response(radarGeometry(), { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
    if (url.pathname === "/radar.gif") {
      const r = await fetch(radarLoopUrl(cfg.radar), { cf: { cacheTtl: 120, cacheEverything: true } });
      return new Response(r.body, { status: r.status, headers: { "content-type": "image/gif", "cache-control": "no-store" } });
    }
    if (url.pathname === "/claude.json") {
      if (!keyOk(url, env)) return new Response("unauthorized\n", { status: 401, headers: { "access-control-allow-origin": "*" } });
      return Response.json(await claudeUsage(env, cfg), { headers: { "cache-control": "no-store", "access-control-allow-origin": "*" } });
    }
    let page = url.searchParams.get("page");
    if (!PAGES.some((p) => p.id === page)) page = PAGES[0].id;

    const cacheKey = `${url.search}|${keyOk(url, env)}`;
    const hit = RENDERED.get(cacheKey);
    if (hit && Date.now() - hit.at < RENDER_TTL_MS) return pngResponse(hit.png);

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
    if (RENDERED.size > 50) RENDERED.clear();
    RENDERED.set(cacheKey, { at: Date.now(), png });
    return pngResponse(png);
  },
};

function pngResponse(png) {
  return new Response(png, {
    headers: {
      "content-type": "image/png",
      "cache-control": "no-store",
      "access-control-allow-origin": "*",
    },
  });
}
