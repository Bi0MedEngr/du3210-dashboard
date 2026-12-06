import { initWasm, Resvg } from "@resvg/resvg-wasm";
import resvgWasm from "@resvg/resvg-wasm/index_bg.wasm";
import regularTtf from "../../fonts/DejaVuSans.ttf";
import boldTtf from "../../fonts/DejaVuSans-Bold.ttf";
import { renderSVG, PAGES, tapTargets, RADAR, radarLabelsSVG } from "../../dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE, buildClaude, radarCapsUrl, radarFrameUrl, radarTimes, radarLabel, RADAR_TIME } from "../../data.mjs";
import radarBasePng from "../assets/radar_base.png";
import RADAR_AREA from "../assets/radar_area.json";

const REG = new Uint8Array(regularTtf);
const BOLD = new Uint8Array(boldTtf);

let wasmReady;
let radarBaseHref;  // data: URL of the basemap, built once per isolate

async function radarFrameTimes() {
  try {
    const r = await fetch(radarCapsUrl(), { cf: { cacheTtl: 60, cacheEverything: true } });
    return r.ok ? radarTimes(await r.text()) : [];
  } catch {
    return [];
  }
}

const fetchRadarFrame = (t) => fetch(radarFrameUrl(RADAR_AREA, t), { cf: { cacheTtl: 86400, cacheEverything: true } });

async function renderPng(svg) {
  await ensureWasm();
  return new Resvg(svg, { font: { fontBuffers: [REG, BOLD], defaultFontFamily: "DejaVu Sans", loadSystemFonts: false } }).render().asPng();
}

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
    // Device radar animation (see client radar_fetch): geometry, basemap, frame list.
    if (url.pathname === "/radar.txt") {
      const times = await radarFrameTimes();
      const labels = times.map((t) => radarLabel(t, cfg.tz));
      const body = `${RADAR.dx} ${RADAR.dy} ${RADAR.dw} ${RADAR.dh} ${RADAR.r}\nbase /radar/base.png\n` +
        (times.length ? `labels /radar/labels.png?l=${labels.map(encodeURIComponent).join(",")}\n` : "") +
        times.map((t) => `frame /radar/f?t=${t}\n`).join("");
      return new Response(body, { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
    }
    if (url.pathname === "/radar/base.png") return pngResponse(radarBasePng, 86400);
    if (url.pathname === "/radar/f") {
      const t = url.searchParams.get("t") || "";
      if (!RADAR_TIME.test(t)) return new Response("bad time\n", { status: 400 });
      const r = await fetchRadarFrame(t);
      return new Response(r.body, { status: r.status, headers: { "content-type": r.headers.get("content-type") || "image/png", "cache-control": "public, max-age=86400" } });
    }
    if (url.pathname === "/radar/labels.png") {
      const labels = (url.searchParams.get("l") || "").split(",").filter((l) => /^[0-9: APM]{1,9}$/.test(l)).slice(0, 16);
      if (!labels.length) return new Response("no labels\n", { status: 400 });
      const key = `labels|${labels.join(",")}`;
      const hit = RENDERED.get(key);
      const png = hit ? hit.png : await renderPng(radarLabelsSVG(labels));
      if (!hit) RENDERED.set(key, { at: Date.now(), png });
      return pngResponse(png, 3600);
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

    if (page === "radar") {
      // The device asks with radar=0: it draws the map and frames itself.
      const times = await radarFrameTimes();
      const last = times[times.length - 1];
      data.radarTime = last ? radarLabel(last, cfg.tz) : null;
      if (url.searchParams.get("radar") !== "0") {
        radarBaseHref ??= `data:image/png;base64,${b64(new Uint8Array(radarBasePng))}`;
        data.radarBaseHref = radarBaseHref;
        try {
          const r = last ? await fetchRadarFrame(last) : null;
          if (r && r.ok) data.radarHref = `data:image/png;base64,${b64(new Uint8Array(await r.arrayBuffer()))}`;
        } catch { /* basemap only */ }
      }
    }

    data.claude = keyOk(url, env) ? await claudeUsage(env, cfg) : null;

    const png = await renderPng(renderSVG(data, { page }));
    if (RENDERED.size > 50) RENDERED.clear();
    RENDERED.set(cacheKey, { at: Date.now(), png });
    return pngResponse(png);
  },
};

function pngResponse(png, maxAge = 0) {
  return new Response(png, {
    headers: {
      "content-type": "image/png",
      "cache-control": maxAge ? `public, max-age=${maxAge}` : "no-store",
      "access-control-allow-origin": "*",
    },
  });
}
