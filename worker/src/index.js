import { initWasm, Resvg } from "@resvg/resvg-wasm";
import resvgWasm from "@resvg/resvg-wasm/index_bg.wasm";
import dejavuR from "../../fonts/DejaVuSans-Regular.ttf";
import dejavuB from "../../fonts/DejaVuSans-Bold.ttf";
import interR from "../../fonts/Inter-Regular.ttf";
import interB from "../../fonts/Inter-Bold.ttf";
import nunitoR from "../../fonts/Nunito-Regular.ttf";
import nunitoB from "../../fonts/Nunito-Bold.ttf";
import barlowR from "../../fonts/Barlow-Regular.ttf";
import barlowB from "../../fonts/Barlow-Bold.ttf";
import rajdhaniR from "../../fonts/Rajdhani-Regular.ttf";
import rajdhaniB from "../../fonts/Rajdhani-Bold.ttf";
import monoR from "../../fonts/JetBrainsMono-Regular.ttf";
import monoB from "../../fonts/JetBrainsMono-Bold.ttf";
import comicR from "../../fonts/ComicNeue-Regular.ttf";
import comicB from "../../fonts/ComicNeue-Bold.ttf";
import fancyR from "../../fonts/MonsieurLaDoulaise-Regular.ttf";
import fancyB from "../../fonts/MonsieurLaDoulaise-Bold.ttf";
import blobsR from "../../fonts/FlowCircular-Regular.ttf";
import blobsB from "../../fonts/FlowCircular-Bold.ttf";
import creepyR from "../../fonts/Creepster-Regular.ttf";
import creepyB from "../../fonts/Creepster-Bold.ttf";
import arcadeR from "../../fonts/PressStart2P-Regular.ttf";
import arcadeB from "../../fonts/PressStart2P-Bold.ttf";
import gothicR from "../../fonts/UnifrakturMaguntia-Regular.ttf";
import gothicB from "../../fonts/UnifrakturMaguntia-Bold.ttf";
import neonR from "../../fonts/Monoton-Regular.ttf";
import neonB from "../../fonts/Monoton-Bold.ttf";
import lcarsR from "../../fonts/Antonio-Regular.ttf";
import lcarsB from "../../fonts/Antonio-Bold.ttf";
import tronR from "../../fonts/Oxanium-Regular.ttf";
import tronB from "../../fonts/Oxanium-Bold.ttf";
import terminalR from "../../fonts/DashTerminal-Regular.ttf";
import jerseyR from "../../fonts/Jersey10-Regular.ttf";
import win93 from "../../fonts/Dash93.ttc";
import { rasterize, skips, RASTER } from "../../raster.mjs";
import { renderSVG, ALL_PAGES, FONTS, LOOKS, fontListSVG, tapTargets, RADAR, radarLabelsSVG, LIST, LIST_COLORS, VIZ, KNOB, listTileSVG, trackRows, playlistTileRows, NP, NP_COLORS, digitCells, digitsSVG, launchTiles, LAUNCH_MAX, LAUNCH, LAUNCH_ICON_IDS, logBox, glyphSheetSVG, LOG_COLORS, logLinesTxt, STRIP_PAGES, stripTargets, usageText } from "../../dashboard.mjs";
import { fetchLaunches, fetchLaunches2, launchRows, fetchStation, skyText, getSpace, spaceText, SPACE_SUN, SPACE_AURORA, resolveConfig, getWeather, buildData, SAMPLE, buildClaude, buildLogs, radarCapsUrl, radarFrameUrl, radarTimes, radarLabel, RADAR_TIME } from "../../data.mjs";
import radarBasePng from "../assets/radar_base.png";
import radarWin31Png from "../assets/radar_base_win31.png";
import earthDay from "../assets/earth_day.jpg";
import earthNight from "../assets/earth_night.jpg";
import moon from "../assets/moon.jpg";
import moonRelief from "../assets/relief.jpg";
import places from "../assets/places.png";
import placeNames from "../assets/places.txt";
import standardPic from "../assets/look_standard.png";
import lcarsPic from "../assets/look_lcars.png";
import tronPic from "../assets/look_tron.png";
import pipboyPic from "../assets/look_pipboy.png";
import winampPic from "../assets/look_winamp.png";
import win31Pic from "../assets/look_win31.png";
import cyberPic from "../assets/look_cyber.png";
import { ECLIPSES, SHOWERS } from "../../space_sky.mjs";
import RADAR_AREA from "../assets/radar_area.json";
import { spotifyRoute, nowPlaying, playingList, listTracks, playlistRows, playlistsList, playerState, npLine } from "./spotify.js";

// Subset fonts (tools/make_fonts.py); DejaVu Sans is always loaded as the fallback.
const FONT_FILES = {
  dejavu: [dejavuR, dejavuB], inter: [interR, interB], nunito: [nunitoR, nunitoB],
  barlow: [barlowR, barlowB], rajdhani: [rajdhaniR, rajdhaniB], mono: [monoR, monoB],
  comic: [comicR, comicB], fancy: [fancyR, fancyB], blobs: [blobsR, blobsB], creepy: [creepyR, creepyB],
  arcade: [arcadeR, arcadeB], gothic: [gothicR, gothicB], neon: [neonR, neonB], lcars: [lcarsR, lcarsB], tron: [tronR, tronB],
  pipboy: [terminalR], winamp: [jerseyR], win31: [win93], cyber: [rajdhaniR, rajdhaniB],
};
const fontBufs = (ids) => [...new Set(["dejavu", ...ids])].flatMap((id) => FONT_FILES[id].map((b) => new Uint8Array(b)));
const baseFont = (url) => (FONT_FILES[url.searchParams.get("font")] ? url.searchParams.get("font") : FONTS[0].id);
// What to draw in: a skin counts unless a font was picked after it (older clients only set fonts).
const fontParam = (url) => {
  const q = url.search, skin = url.searchParams.get("skin");
  return LOOKS.some((l) => l.id === skin && FONT_FILES[skin]) && q.lastIndexOf("skin=") > q.lastIndexOf("font=") ? skin : baseFont(url);
};

let wasmReady;
const radarBaseOf = (font) => (font === "win31" ? radarWin31Png : radarBasePng);
const radarBaseHref = {};  // data: URL of the basemap by look, built once per isolate
let lookPics;  // the same for the small pictures on Settings (tools/look_pictures.mjs)

async function radarFrameTimes() {
  try {
    const r = await fetch(radarCapsUrl(), { cf: { cacheTtl: 60, cacheEverything: true } });
    return r.ok ? radarTimes(await r.text()) : [];
  } catch {
    return [];
  }
}

const fetchRadarFrame = (t) => fetch(radarFrameUrl(RADAR_AREA, t), { cf: { cacheTtl: 86400, cacheEverything: true } });

async function renderPng(svg, fontIds = ["dejavu"], { alpha = false, dark = alpha } = {}) {  // dark: the mirror adds the look's glow
  await ensureWasm();
  const font = { fontBuffers: fontBufs(fontIds), defaultFontFamily: "DejaVu Sans", loadSystemFonts: false };
  const img = rasterize(svg, fontIds[0], (s, o) => new Resvg(s, { ...o, font }).render(), dark);  // fontIds[0]: the look
  return encodePng(img.width, img.height, img.pixels, alpha, dark && !alpha ? skips(svg, fontIds[0]) : "");
}

// resvg's own PNG encoder (in wasm) took about half of every render's CPU time. The pages
// are opaque, so write 8-bit RGB, unfiltered, and let the runtime's native deflate do the rest.
// alpha: RGBA, for the few pictures the device lays over a page.
const CRC = new Int32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c;
});
function crc32(b, c = -1) {
  for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8);
  return c;
}
async function encodePng(w, h, rgba, alpha, note) {
  const px = alpha ? 4 : 3, row = w * px + 1, raw = new Uint8Array(row * h);  // each row: filter 0, then the pixels
  for (let y = 0, s = 0; y < h; y++) {
    let j = y * row + 1;
    if (!alpha) for (let x = 0; x < w; x++, s += 4, j += 3) raw[j] = rgba[s], raw[j + 1] = rgba[s + 1], raw[j + 2] = rgba[s + 2];
    else for (let x = 0; x < w; x++, s += 4, j += 4) {  // resvg's colors come multiplied by their alpha
      const a = raw[j + 3] = rgba[s + 3];
      for (let c = 0; a && c < 3; c++) raw[j + c] = Math.min(255, Math.round(rgba[s + c] * 255 / a));
    }
  }
  const z = new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new CompressionStream("deflate"))).arrayBuffer());
  const ihdr = new Uint8Array(13), dv = new DataView(ihdr.buffer);
  dv.setUint32(0, w), dv.setUint32(4, h), ihdr.set([8, alpha ? 6 : 2, 0, 0, 0], 8);
  const chunks = [["IHDR", ihdr], ...(note ? [["tEXt", new TextEncoder().encode(`raw\0${note}`)]] : []), ["IDAT", z], ["IEND", new Uint8Array(0)]];
  const out = new Uint8Array(8 + chunks.reduce((n, [, d]) => n + 12 + d.length, 0));
  out.set([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
  let o = 8;
  const odv = new DataView(out.buffer);
  for (const [type, d] of chunks) {
    odv.setUint32(o, d.length);
    for (let i = 0; i < 4; i++) out[o + 4 + i] = type.charCodeAt(i);
    out.set(d, o + 8);
    odv.setUint32(o + 8 + d.length, ~crc32(out.subarray(o + 4, o + 8 + d.length)) >>> 0);
    o += 12 + d.length;
  }
  return out;
}

async function contentTag(s) {
  const h = new Uint8Array(await crypto.subtle.digest("SHA-1", new TextEncoder().encode(s)));
  return [...h.subarray(0, 8)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

// Rendering is close to the free plan's CPU limit (error 1102 -> 503). Building a page's SVG
// is cheap; rasterizing it isn't. So pages are keyed by their content: a page that looks the
// same as one this isolate drew is served from memory, and a client that sends the page's
// ETag back (If-None-Match) gets a 304 and no render at all. workers.dev has no Cache API.
const RENDERED = new Map();
// Sent with every page and with /layout.txt: when a page's tag differs from its layout's, the
// device loads the tap regions again before it shows the page (client layout_check).
let layoutTag;
const layoutHeader = async () => ({ "x-layout": (layoutTag ||= (await contentTag(tapTargets(99))).slice(0, 16)) });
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

// ---- launch pad: the Mac helper (launchpad/launchpad.py) registers {name, ip, port, buttons}
// every minute; the page shows the buttons, and /layout.txt (v5) gives the device the tiles
// ("launch:ID") and where to send taps ("! launch IP PORT"). The device talks to the Mac directly.
const K_LAUNCH = "launch:cfg";
async function launchRegister(request, url, env) {
  const text = (b, status = 200) => new Response(b + "\n", { status, headers: { "content-type": "text/plain" } });
  if (request.method !== "POST") return text("POST only", 405);
  if (!env.DASH_KEY || !keyOk(url, env)) return text("unauthorized", 401);
  let j;
  try { j = await request.json(); } catch { return text("bad json", 400); }
  const ip = String(j.ip || ""), port = Number(j.port);
  // Only private LAN addresses: the device will connect there.
  if (!/^(10\.\d+|192\.168|172\.(1[6-9]|2\d|3[01]))\.\d+\.\d+$/.test(ip) || !Number.isInteger(port) || port < 1024 || port > 65535) return text("bad address", 400);
  const buttons = (Array.isArray(j.buttons) ? j.buttons : []).slice(0, LAUNCH_MAX).filter((b) => /^[a-z0-9_-]{1,24}$/.test(b && b.id)).map((b) => ({
    id: b.id, label: String(b.label || b.id).slice(0, 32), icon: LAUNCH_ICON_IDS.includes(b.icon) ? b.icon : "app",
    ...(/^#[0-9a-fA-F]{6}$/.test(b.color || "") ? { color: b.color } : {}),
    ...(/^[0-9a-f]{12}$/.test(b.logo || "") ? { logo: b.logo, logo_kind: ["web", "file", "pad"].includes(b.logo_kind) ? b.logo_kind : "app" } : {}),
  }));
  const cfg = { at: Date.now(), name: String(j.name || "Mac").slice(0, 32), ip, port, buttons };
  const old = await env.DASH_KV.get(K_LAUNCH, "json").catch(() => null);
  // KV writes are limited (1000/day free): rewrite only on a change, or to refresh "seen" every 10 min.
  const same = old && JSON.stringify({ ...old, at: 0 }) === JSON.stringify({ ...cfg, at: 0 });
  if (!same || Date.now() - old.at > 600000) await env.DASH_KV.put(K_LAUNCH, JSON.stringify(cfg));
  LAUNCH_SEEN.at = Date.now();
  // Ask for the logos we don't have (the helper uploads each once, by hash).
  const logos = (await env.DASH_KV.get(K_LOGOS, "json").catch(() => null)) || {};
  const need = buttons.filter((b) => b.logo && (!logos[b.id] || logos[b.id].h !== b.logo)).map((b) => b.id);
  return new Response(JSON.stringify({ ok: true, need }), { headers: { "content-type": "application/json" } });
}

// POST /launch/logo?id=&h=&kind=&key=  body: PNG (<= 64 KB). All logos live in one KV value.
const K_LOGOS = "launch:logos";
async function launchLogo(request, url, env) {
  const text = (b, status = 200) => new Response(b + "\n", { status, headers: { "content-type": "text/plain" } });
  if (request.method !== "POST") return text("POST only", 405);
  if (!env.DASH_KEY || !keyOk(url, env)) return text("unauthorized", 401);
  const id = url.searchParams.get("id") || "", h = url.searchParams.get("h") || "";
  if (!/^[a-z0-9_-]{1,24}$/.test(id) || !/^[0-9a-f]{12}$/.test(h)) return text("bad id", 400);
  const png = new Uint8Array(await request.arrayBuffer());
  if (png.length < 8 || png.length > 65536 || png[0] !== 0x89 || png[1] !== 0x50) return text("not a small PNG", 400);
  const logos = (await env.DASH_KV.get(K_LOGOS, "json").catch(() => null)) || {};
  const cfg = await env.DASH_KV.get(K_LAUNCH, "json").catch(() => null);
  const live = new Set(cfg ? cfg.buttons.map((b) => b.id) : []);
  for (const k of Object.keys(logos)) if (!live.has(k)) delete logos[k];  // drop removed buttons
  logos[id] = { h, kind: ["web", "file", "pad"].includes(url.searchParams.get("kind")) ? url.searchParams.get("kind") : "app", png: b64(png) };
  await env.DASH_KV.put(K_LOGOS, JSON.stringify(logos));
  return text("ok");
}
const LAUNCH_SEEN = { at: 0 };  // this isolate's last register (finer than the KV copy)
async function launchConfig(env, withLogos = false) {
  const [c, logos] = await Promise.all([
    env.DASH_KV.get(K_LAUNCH, "json").catch(() => null),
    withLogos ? env.DASH_KV.get(K_LOGOS, "json").catch(() => null) : null,
  ]);
  if (!c) return null;
  const at = Math.max(c.at, LAUNCH_SEEN.at), age = Math.round((Date.now() - at) / 1000);
  const buttons = c.buttons.map((b) => {
    const l = logos && b.logo && logos[b.id];
    return l && l.h === b.logo ? { ...b, logoHref: `data:image/png;base64,${l.png}`, logoKind: l.kind } : b;
  });
  return { ...c, buttons, age, online: age < 900 };
}
function launchLayout(c) {
  if (!c || !c.buttons.length) return "";
  return `! launch ${c.ip} ${c.port}\n! launchicon ${LAUNCH.icon} 6\n` + launchTiles(c.buttons.length).map((t, i) => `${t.x} ${t.y} ${t.w} ${t.h} launch:${c.buttons[i].id} launch\n`).join("");
}

// The now-playing strip's tap rows go last, and only when they all fit: the client keeps
// at most CLIENT_MAX_TAPS rows (MAXT in client/dash.c) and drops the rest.
const clientMaxTaps = (v) => (v >= 8 ? 160 : 96);
function stripLayout(body, v) {
  const used = body.split("\n").filter((l) => l && l[0] !== "!").length, rows = stripTargets();
  return used + rows.length <= clientMaxTaps(v) ? rows.map((r) => r.join(" ")).join("\n") + "\n" : "";
}

// The strip's player state: just what it draws, or null (nothing playing, no Spotify, or
// slow). It also keys the render cache, so a play/pause or a new track renders afresh.
async function stripState(env) {
  try {
    const s = await Promise.race([playerState(env), new Promise((r) => setTimeout(() => r(null), 1500))]);
    const it = s && s.item;
    if (!it || !it.name) return null;
    const artist = (it.artists || []).map((a) => a.name).join(", ");
    return { track: it.name, artist, playing: !!s.is_playing, key: `${it.uri}.${s.is_playing ? 1 : 0}` };
  } catch {
    return null;
  }
}

// Minutes from UTC to local time, now (daylight saving included).
function tzMinutes(tz, now = new Date()) {
  const p = Object.fromEntries(new Intl.DateTimeFormat("en-US", { timeZone: tz, year: "numeric", month: "numeric", day: "numeric", hour: "numeric", minute: "numeric", hourCycle: "h23" })
    .formatToParts(now).map((x) => [x.type, Number(x.value)]));
  return Math.round((Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute) - Math.floor(now / 60000) * 60000) / 60000);
}

// Open-Meteo updates every 15 minutes; keep a copy per isolate for 5.
const WX = new Map();
async function cachedWeather(cfg) {
  const key = `${cfg.lat},${cfg.lon},${cfg.tz}`, hit = WX.get(key);
  if (hit && Date.now() - hit.at < 300000) return hit.wx;
  const wx = await getWeather(cfg);
  WX.set(key, { at: Date.now(), wx });
  return wx;
}

// Space weather: a copy per isolate for a minute. A failed load keeps the old one for up to an hour.
const SPACE_WX = { at: 0, s: null };
async function cachedSpace() {
  if (SPACE_WX.s && Date.now() - SPACE_WX.at < 60000) return SPACE_WX.s;
  const s = await getSpace();
  if (s.kp === null && s.speed === null && Date.now() - SPACE_WX.at < 3600000 && SPACE_WX.s) return SPACE_WX.s;
  SPACE_WX.at = Date.now(), SPACE_WX.s = s;
  return s;
}
// Launches and the station's orbit, from free services that allow a few requests an hour: kept in KV
// (every isolate shares them), and an old copy is better than none. Launches are read more often
// around a launch.
async function cachedSky(env, ctx) {
  const now = Date.now(), old = (env.DASH_KV && (await env.DASH_KV.get("space:sky", "json").catch(() => null))) || {};
  const soon = (old.launches || []).some((l) => !l.done && Math.abs(l.t * 1000 - now) < 2400e3), ageL = now - (old.atL || 0);
  const mac = now - (old.macAt || 0) < 25 * 6e4;  // the Mac helper keeps the launches current (macLaunches)
  const dueL = !mac && now - (old.triedL || 0) > (soon || old.backup || !old.atL ? 300e3 : 900e3), dueS = now - (old.triedS || 0) > (old.station ? 6 * 36e5 : 300e3);
  if (!dueL && !dueS) return old;
  const next = { ...old };
  await Promise.all([
    dueL && (async () => {
      next.triedL = now;
      let l = await fetchLaunches();
      if (l) next.backup = false;
      else if (ageL > 1500e3 && (l = await fetchLaunches2())) next.backup = true;
      if (l) next.launches = l, next.atL = now;
    })(),
    dueS && (async () => {
      const s = await fetchStation();
      next.triedS = now;
      if (s) next.station = s, next.atS = now;
    })(),
  ]);
  if (env.DASH_KV) ctx.waitUntil(env.DASH_KV.put("space:sky", JSON.stringify(next)).catch(() => {}));
  return next;
}
async function macLaunches(request, url, env) {
  const text = (b, status = 200) => new Response(b + "\n", { status, headers: { "content-type": "text/plain" } });
  if (request.method !== "POST") return text("POST only", 405);
  if (!env.DASH_KEY || !keyOk(url, env)) return text("unauthorized", 401);
  let l;
  try { l = launchRows(await request.json()).slice(0, 12); } catch { return text("bad json", 400); }
  if (!l.length) return text("no launches", 400);
  const now = Date.now(), old = (await env.DASH_KV.get("space:sky", "json").catch(() => null)) || {};
  await env.DASH_KV.put("space:sky", JSON.stringify({ ...old, launches: l, atL: now, macAt: now, backup: false }));
  return text("ok");
}
// The mirror's 3D scene (client space.c). The Sun's picture and the aurora grid pass straight
// through: parsing 900 KB of JSON here would eat the CPU limit, so the mirror does it.
async function spaceRoute(url, env, ctx) {
  const jpg = (b) => new Response(b, { headers: { "content-type": "image/jpeg", "cache-control": "public, max-age=86400" } });
  if (url.pathname === "/space.txt") return new Response(spaceText(await cachedSpace()), { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
  if (url.pathname === "/space/sky.txt") {
    const k = await cachedSky(env, ctx), fresh = k.atL && Date.now() - k.atL < 12 * 36e5;
    return new Response(skyText({ launches: fresh ? k.launches : null, station: k.station, eclipses: ECLIPSES, showers: SHOWERS }, resolveConfig(url.search)), { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
  }
  if (url.pathname === "/space/places.png") return pngResponse(places, 86400);
  if (url.pathname === "/space/places.txt") return new Response(placeNames, { headers: { "content-type": "text/plain", "cache-control": "public, max-age=86400" } });
  if (url.pathname === "/space/moon.jpg") return jpg(moon);
  if (url.pathname === "/space/relief.jpg") return jpg(moonRelief);
  if (url.pathname === "/space/day.jpg") return jpg(earthDay);
  if (url.pathname === "/space/night.jpg") return jpg(earthNight);
  const src = { "/space/sun.jpg": [SPACE_SUN, 600, "image/jpeg"], "/space/aurora": [SPACE_AURORA, 300, "application/json"] }[url.pathname];
  if (!src) return new Response("not found\n", { status: 404 });
  try {
    const r = await fetch(src[0], { cf: { cacheTtl: src[1], cacheEverything: true }, signal: AbortSignal.timeout(15000) });
    return new Response(r.body, { status: r.ok ? 200 : 502, headers: { "content-type": src[2], "cache-control": "no-store" } });
  } catch {
    return new Response("no answer\n", { status: 502 });
  }
}

// What's playing is private: like the Claude data, only with the key (when one is set).
async function musicData(env, authed, art = true) {
  try {
    const m = authed ? await nowPlaying(env) : { linked: false };
    if (m.artUrl && art) {
      const r = await fetch(m.artUrl, { cf: { cacheTtl: 86400, cacheEverything: true } });
      if (r.ok) m.artHref = `data:${r.headers.get("content-type") || "image/jpeg"};base64,${b64(new Uint8Array(await r.arrayBuffer()))}`;
    }
    return m;
  } catch {
    return { linked: true, error: "fetch" };
  }
}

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
  async fetch(request, env, ctx) {
    const url = new URL(request.url);
    if (url.pathname === "/health") return new Response("ok");
    if (url.pathname === "/layout.txt") {
      const v = Number(url.searchParams.get("v")) || 1;
      let body = tapTargets(v);
      if (v >= 9) body += `! tz ${tzMinutes(resolveConfig(url.search).tz)}\n`;  // the mirror's clock (screensaver)
      if (v >= 5 && keyOk(url, env)) body += launchLayout(await launchConfig(env));
      if (v >= 7 && keyOk(url, env)) body += stripLayout(body, v);
      return new Response(body, { headers: { "content-type": "text/plain", "cache-control": "no-store", ...await layoutHeader() } });
    }
    if (url.pathname === "/usage.txt") {  // the screensaver's Claude bars (client saver.c)
      if (!keyOk(url, env)) return new Response("unauthorized\n", { status: 401 });
      return new Response(usageText(await claudeUsage(env, resolveConfig(url.search))) || "none\n", { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
    }
    if (url.pathname === "/launch/register") return launchRegister(request, url, env);
    if (url.pathname === "/launch/logo") return launchLogo(request, url, env);

    if (url.pathname.startsWith("/spotify/")) return spotifyRoute(url, env, keyOk(url, env), ctx);
    if (url.pathname.startsWith("/music/")) return musicRoute(url, env, ctx);
    if (url.pathname === "/space/launches") return macLaunches(request, url, env);
    if (url.pathname.startsWith("/space")) return spaceRoute(url, env, ctx);
    const cfg = resolveConfig(url.search);
    const font = fontParam(url), vizDraws = url.searchParams.get("viz") === "1";
    // Device radar animation (see client radar_fetch): geometry, basemap, frame list.
    if (url.pathname === "/radar.txt") {
      const times = await radarFrameTimes();
      const labels = times.map((t) => radarLabel(t, cfg.tz));
      const body = `${RADAR.dx} ${RADAR.dy} ${RADAR.dw} ${RADAR.dh} ${RASTER[font] === "vga" ? 0 : RADAR.r}\nbase /radar/base.png${font === "win31" ? "?skin=win31" : ""}\n` +
        (times.length ? `labels /radar/labels.png?font=${font}&l=${labels.map(encodeURIComponent).join(",")}\n` : "") +
        times.map((t) => `frame /radar/f?t=${t}\n`).join("");
      return new Response(body, { headers: { "content-type": "text/plain", "cache-control": "no-store" } });
    }
    if (url.pathname === "/radar/base.png") return pngResponse(radarBaseOf(font), 86400);
    if (url.pathname === "/radar/f") {
      const t = url.searchParams.get("t") || "";
      if (!RADAR_TIME.test(t)) return new Response("bad time\n", { status: 400 });
      const r = await fetchRadarFrame(t);
      return new Response(r.body, { status: r.status, headers: { "content-type": r.headers.get("content-type") || "image/png", "cache-control": "public, max-age=86400" } });
    }
    if (url.pathname === "/radar/labels.png") {
      const labels = (url.searchParams.get("l") || "").split(",").filter((l) => /^[0-9: APM]{1,9}$/.test(l)).slice(0, 16);
      if (!labels.length) return new Response("no labels\n", { status: 400 });
      const key = `labels|${font}|${labels.join(",")}`;
      const hit = RENDERED.get(key);
      const png = hit ? hit.png : await renderPng(radarLabelsSVG(labels, font), [font], { alpha: true });
      if (!hit) RENDERED.set(key, { at: Date.now(), png });
      return pngResponse(png, 3600);
    }

    // Logs page, scrolled on the device: its glyph sheet, and the log as lines.
    if (url.pathname === "/logs/glyphs.png") {
      const own = RASTER[font] === "vga", key = own ? `glyphs|${font}` : "glyphs", hit = RENDERED.get(key);
      const png = hit ? hit.png : await renderPng(glyphSheetSVG(font), own ? [font] : ["mono"]);
      if (!hit) RENDERED.set(key, { at: Date.now(), png });
      return pngResponse(png, 86400);
    }
    if (url.pathname === "/logs.txt") {
      if (!keyOk(url, env)) return new Response("unauthorized\n", { status: 401 });
      const body = request.method === "POST" ? (await request.text()).slice(-24576) : "";
      const L = logBox(font), hex = (c) => c.replace("#", "");
      const logs = buildLogs(body, { tz: cfg.tz });
      const head = `box ${L.x} ${L.y} ${L.w} ${L.h} ${L.rowh}\nglyphs /logs/glyphs.png${L.face ? `?font=${font}` : ""} ${L.cw} ${L.ch}\ncolors ${LOG_COLORS(font).map(hex).join(" ")}\nn ${logs.lines.length}\n`;
      return new Response(head + logLinesTxt(logs, font) + "\n", { headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" } });
    }

    if (url.pathname === "/fonts.png") {  // Settings' font list, see FONTLIST
      const svg = fontListSVG(font), key = `fonts|${await contentTag(svg)}`, hit = RENDERED.get(key);
      const png = hit ? hit.png : await renderPng(svg, FONTS.map((f) => f.id));
      if (!hit) RENDERED.set(key, { at: Date.now(), png });
      return pngResponse(png);
    }

    let page = url.searchParams.get("page");
    if (!ALL_PAGES().some((p) => p.id === page)) page = ALL_PAGES()[0].id;

    const np = STRIP_PAGES.includes(page) && keyOk(url, env) ? await stripState(env) : null;

    // The slow parts (weather, Claude usage, Spotify) run side by side.
    const authed = keyOk(url, env);
    const listMode = url.searchParams.get("list") === "playlists" ? "playlists" : "tracks";
    const T = {}, t0 = Date.now(), timed = (k, p) => Promise.resolve(p).then((v) => ((T[k] = Date.now() - t0), v));
    const logs = page === "logs";
    const [wx, claude, music, launch, playlistsOk, logNow, logBody, radarN, space] = await Promise.all([
      timed("wx", cachedWeather(cfg).catch(() => null)),
      timed("claude", authed ? claudeUsage(env, cfg) : null),
      timed("music", page === "music" ? musicData(env, authed, !(vizDraws && VIZ(font)?.kind === 1)) : null),
      (page === "launch" || logs) && authed ? launchConfig(env, page === "launch") : null,
      page === "music" && listMode === "playlists" && authed ? playlistRows(env, ctx).then((r) => !!r, () => false) : false,
      logs && authed ? nowPlaying(env).catch(() => ({ linked: true, error: "fetch" })) : null,
      logs && authed && request.method === "POST" ? request.text().then((t) => t.slice(-24576), () => "") : "",
      logs ? radarFrameTimes().then((t) => t.length) : 0,
      page === "space" ? timed("space", cachedSpace().catch(() => null)) : null,
    ]);
    let data;
    try {
      data = wx ? buildData(new Date(), wx, cfg) : SAMPLE(new Date(), cfg);
    } catch {
      data = SAMPLE(new Date(), cfg);
    }

    if (page === "radar") {
      // The device asks with radar=0: it draws the map and frames itself.
      const times = await radarFrameTimes();
      const last = times[times.length - 1];
      data.radarTime = last ? radarLabel(last, cfg.tz) : null;
      if (url.searchParams.get("radar") !== "0") {
        data.radarBaseHref = radarBaseHref[font] ||= `data:image/png;base64,${b64(new Uint8Array(radarBaseOf(font)))}`;
        try {
          const r = last ? await fetchRadarFrame(last) : null;
          if (r && r.ok) data.radarHref = `data:image/png;base64,${b64(new Uint8Array(await r.arrayBuffer()))}`;
        } catch { /* basemap only */ }
      }
    }

    data.claude = claude;
    data.launch = launch;
    data.np = np;
    data.space = space, data.spaceDraws = url.searchParams.get("space") === "1";
    if (logs) data.logs = authed ? buildLogs(logBody, { tz: cfg.tz, launch, music: logNow, claude, weatherOk: !!wx, radarFrames: radarN })
      : { status: [], lines: [], device: "Logs need the dashboard key." };
    if (logs) data.logs.clientDraws = url.searchParams.get("lines") === "1";
    data.bright = url.searchParams.get("bright");
    data.wifiTab = url.searchParams.get("wifi") === "1";
    data.gamesTab = url.searchParams.get("games") === "1";
    data.photosTab = url.searchParams.get("photos") === "1";
    data.looksTab = url.searchParams.get("looks") === "1";
    if (page === "settings" && data.looksTab) data.lookPics = lookPics ||= Object.fromEntries(Object.entries({ standard: standardPic, lcars: lcarsPic, tron: tronPic, pipboy: pipboyPic, winamp: winampPic, win31: win31Pic, cyber: cyberPic }).map(([id, png]) => [id, `data:image/png;base64,${b64(new Uint8Array(png))}`]));
    data.saver = url.searchParams.get("saver");
    data.slide = url.searchParams.get("slide");
    data.glitch = url.searchParams.get("glitch");
    if (page === "music") {
      data.listMode = listMode, data.playlistsOk = playlistsOk, data.clientProgress = url.searchParams.get("np") === "1", data.vizDraws = vizDraws;
      data.music = music;
    }

    data.fontId = font, data.baseFont = FONTS.find((f) => f.id === baseFont(url)).skin ? FONTS[0].id : baseFont(url);
    const fonts = page === "settings" ? (data.looksTab ? [font, "inter"] : FONTS.map((f) => f.id)) : logs ? [font, "inter", "mono"] : [font];
    const svg = renderSVG(data, { page, font }), dark = url.searchParams.get("glow") === "1";
    const etag = `"${await contentTag(`${fonts.join(",")}|${dark}|${svg}`)}"`;
    if (!logs && (request.headers.get("if-none-match") || "").split(/,\s*/).includes(etag))
      return new Response(null, { status: 304, headers: { etag, "cache-control": "no-store", ...await layoutHeader() } });
    const hit = logs ? null : RENDERED.get(etag);
    let png = hit && hit.png;
    if (!png) {
      const t1 = Date.now();
      png = await renderPng(svg, fonts, { dark });
      T.render = Date.now() - t1;
      if (RENDERED.size > 40) RENDERED.clear();
      if (!logs) RENDERED.set(etag, { at: Date.now(), png });
    }
    const res = pngResponse(png);
    if (!logs) res.headers.set("etag", etag);
    res.headers.set("x-layout", (await layoutHeader())["x-layout"]);
    res.headers.set("server-timing", Object.entries(T).map(([k, v]) => `${k};dur=${v}`).join(", "));
    return res;
  },
};

// The Music page's list, drawn and scrolled by the device (client list_*). mode=playlists
// lists the user's playlists instead of the playing playlist's tracks.
//   /music/list.txt   "box X Y W H ROWH PERTILE", "head X Y W H" (tap: switch mode),
//                     "colors CARD HL BAR" (hex), then "list KEY N CUR", "tile PATH" (the device
//                     adds &t=K) and "pick PATH" (adds &i=ROW), or "list none REASON"
//                     plus the player for the progress bar and clock: "np ID PLAYING PROG_MS DUR_MS",
//                     "bar X Y W H FILL PAUSED", "clock X BASELINE", "digits PATH H BASE W0..W10",
//                     and in some looks "viz KIND X Y W H" (a visualizer goes there) and "knob W H" (the bar is a slider)
//   /music/tile.png   rows K*PERTILE..; pl+s (tracks) or mode=playlists&v (playlists) only key caches
//   /music/digits.png the clock's digits 0-9 and ":" (RGBA), one row
const hex = (c) => c.replace("#", "");
async function musicRoute(url, env, ctx) {
  const text = (body, status = 200) => new Response(body, { status, headers: { "content-type": "text/plain", "cache-control": "no-store" } });
  if (!keyOk(url, env)) return text("unauthorized\n", 401);
  const V = LIST.view, Hd = LIST.head, pls = url.searchParams.get("mode") === "playlists";
  if (url.pathname === "/music/list.txt") {
    const font = fontParam(url), lc = LIST_COLORS(font), nc = NP_COLORS(font);
    let head = `box ${V.x} ${V.y} ${V.w} ${V.h} ${LIST.rowH} ${LIST.perTile}\nhead ${Hd.x} ${Hd.y} ${Hd.w} ${Hd.h}\n` +
      `colors ${hex(lc.card)} ${hex(lc.hl)} ${hex(lc.bar)}\n`;
    const st = await playerState(env).catch(() => null), dc = digitCells(font), vz = VIZ(font), knob = KNOB(font);
    head += `${npLine(st)}\nbar ${NP.bar.x} ${NP.bar.y} ${NP.bar.w} ${NP.bar.h} ${hex(nc.fill)} ${hex(nc.paused)}\n` +
      `clock ${NP.clock.x} ${NP.clock.y}\ndigits /music/digits.png?font=${font} ${dc.h} ${dc.base} ${dc.w.join(" ")}\n` +
      (vz ? `viz ${vz.kind} ${vz.x} ${vz.y} ${vz.w} ${vz.h}\n` : "") + (knob ? `knob ${knob.w} ${knob.h}\n` : "");
    let l = null;
    try { l = pls ? await playlistsList(env, ctx, st) : await playingList(env, st); } catch { /* reported as none */ }
    if (pls) {
      if (!l || !l.rows.length) return text(`${head}list none ${l ? "empty" : "scope"}\n`);
      return text(`${head}list pls-${l.version} ${l.rows.length} ${l.cur}\ntile /music/tile.png?mode=playlists&v=${l.version}\npick /spotify/act?do=startpl&v=${l.version}\n`);
    }
    if (!l || l.none || !l.tracks.length) return text(`${head}list none ${l ? l.none || "empty" : "error"}\n`);
    return text(`${head}list ${l.id} ${l.tracks.length} ${l.cur}\ntile /music/tile.png?pl=${l.id}&s=${encodeURIComponent(l.snap)}\npick /spotify/act?do=pick&pl=${l.id}\n`);
  }
  if (url.pathname === "/music/digits.png") {
    const font = fontParam(url), key = `digits|${font}`, hit = RENDERED.get(key);
    const png = hit ? hit.png : await renderPng(digitsSVG(font), [font], { alpha: true });
    if (!hit) RENDERED.set(key, { at: Date.now(), png });
    return pngResponse(png);
  }
  if (url.pathname === "/music/tile.png") {
    const id = url.searchParams.get("pl") || "", t = Number(url.searchParams.get("t"));
    if (!Number.isInteger(t) || t < 0 || t > 200) return text("bad tile\n", 400);
    const font = fontParam(url), key = `tile|${pls ? "pls|" + url.searchParams.get("v") : id + "|" + url.searchParams.get("s")}|${t}|${font}`;
    const hit = RENDERED.get(key);
    if (hit) return pngResponse(hit.png);
    let rows = null;
    if (pls) {
      const p = await playlistRows(env, ctx).catch(() => null);
      rows = p && playlistTileRows(p.rows);
    } else {
      const tracks = await listTracks(env, id).catch(() => null);
      rows = tracks && trackRows(tracks);
    }
    if (!rows) return text("no list\n", 404);
    const png = await renderPng(listTileSVG(rows, t * LIST.perTile, font), [font], { dark: true });
    if (RENDERED.size > 50) RENDERED.clear();
    RENDERED.set(key, { at: Date.now(), png });
    return pngResponse(png);
  }
  return text("not found\n", 404);
}

function pngResponse(png, maxAge = 0) {
  return new Response(png, {
    headers: {
      "content-type": "image/png",
      "cache-control": maxAge ? `public, max-age=${maxAge}` : "no-store",
      "access-control-allow-origin": "*",
    },
  });
}
