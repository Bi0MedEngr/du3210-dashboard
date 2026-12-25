export const DEFAULTS = { lat: 29.7858, lon: -95.8245, place: "Katy, TX", tz: "America/Chicago" };

export function resolveConfig(search = "") {
  const q = new URLSearchParams(search);
  return {
    lat: parseFloat(q.get("lat")) || DEFAULTS.lat,
    lon: parseFloat(q.get("lon")) || DEFAULTS.lon,
    place: q.get("place") || DEFAULTS.place,
    tz: q.get("tz") || DEFAULTS.tz,
  };
}

// Radar: NOAA's MRMS base-reflectivity mosaic as a WMS (any bbox/size, a frame every ~2 min,
// transparent PNG), drawn over our own basemap (tools/radar_basemap.py).
const RADAR_WMS = "https://opengeo.ncep.noaa.gov/geoserver/conus/conus_bref_qcd/ows";
export const radarCapsUrl = () => `${RADAR_WMS}?service=WMS&version=1.3.0&request=GetCapabilities`;
export const radarFrameUrl = (area, t) =>
  `${RADAR_WMS}?service=WMS&version=1.3.0&request=GetMap&layers=conus_bref_qcd&styles=&crs=EPSG:3857` +
  `&bbox=${area.bbox.join(",")}&width=${area.width}&height=${area.height}&format=image/png&transparent=true&time=${t}`;
export const RADAR_TIME = /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(\.\d+)?Z$/;
// The newest n frame times, every step-th one (~4 min apart), oldest first.
export function radarTimes(capsXml, n = 10, step = 2) {
  const m = /<Dimension[^>]*name="time"[^>]*>([^<]+)</.exec(capsXml);
  const all = m ? m[1].split(",").map((x) => x.trim()).filter((x) => RADAR_TIME.test(x)) : [];
  const out = [];
  for (let i = all.length - 1; i >= 0 && out.length < n; i -= step) out.unshift(all[i]);
  return out;
}
export function radarLabel(iso, tz) {
  return new Intl.DateTimeFormat("en-US", { timeZone: tz, hour: "numeric", minute: "2-digit", hour12: true }).format(new Date(iso));
}

export function clock(now, tz) {
  const p = new Intl.DateTimeFormat("en-US", { timeZone: tz, hour: "numeric", minute: "2-digit", hour12: true }).formatToParts(now);
  const hh = p.find((x) => x.type === "hour").value;
  const mm = p.find((x) => x.type === "minute").value;
  const ampm = p.find((x) => x.type === "dayPeriod").value;
  const dateLine = new Intl.DateTimeFormat("en-US", { timeZone: tz, weekday: "long", month: "long", day: "numeric" }).format(now);
  return { hhmm: `${hh}:${mm}`, ampm, dateLine, updated: `${hh}:${mm} ${ampm}` };
}

function hourKey(now, tz) {
  const p = new Intl.DateTimeFormat("en-CA", { timeZone: tz, year: "numeric", month: "2-digit", day: "2-digit", hour: "2-digit", hour12: false }).formatToParts(now);
  const g = (t) => p.find((x) => x.type === t).value;
  return `${g("year")}-${g("month")}-${g("day")}T${g("hour") === "24" ? "00" : g("hour")}:00`;
}

function minuteKey(now, tz) {
  const p = new Intl.DateTimeFormat("en-CA", { timeZone: tz, year: "numeric", month: "2-digit", day: "2-digit", hour: "2-digit", minute: "2-digit", hour12: false }).formatToParts(now);
  const g = (t) => p.find((x) => x.type === t).value;
  return `${g("year")}-${g("month")}-${g("day")}T${g("hour") === "24" ? "00" : g("hour")}:${g("minute")}`;
}

// Night = before that day's sunrise or at/after its sunset. Open-Meteo's daily
// sunrise/sunset and hourly times are local ISO strings ("2026-12-05T07:05"), so
// they compare as strings. Falls back to Open-Meteo's is_day if a day is missing.
function isNight(iso, dy, fallback) {
  const i = dy && dy.time && dy.sunrise ? dy.time.indexOf(iso.slice(0, 10)) : -1;
  if (i < 0) return fallback;
  return iso < dy.sunrise[i] || iso >= dy.sunset[i];
}

function hourLabel(iso) {
  const h = parseInt(iso.slice(11, 13), 10);
  const ampm = h < 12 ? "AM" : "PM";
  const h12 = h % 12 === 0 ? 12 : h % 12;
  return `${h12} ${ampm}`;
}

function hm12(iso) {
  const h = parseInt(iso.slice(11, 13), 10), m = iso.slice(14, 16);
  const ampm = h < 12 ? "AM" : "PM";
  const h12 = h % 12 === 0 ? 12 : h % 12;
  return `${h12}:${m} ${ampm}`;
}

export async function getWeather(cfg, fetchImpl = fetch) {
  const u = `https://api.open-meteo.com/v1/forecast?latitude=${cfg.lat}&longitude=${cfg.lon}` +
    `&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day` +
    `&hourly=temperature_2m,weather_code,precipitation_probability,is_day` +
    `&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset` +
    `&temperature_unit=fahrenheit&wind_speed_unit=mph&timezone=${encodeURIComponent(cfg.tz)}&forecast_days=6`;
  const r = await fetchImpl(u);
  if (!r.ok) throw new Error(`open-meteo ${r.status}`);
  return r.json();
}

export function buildData(now, wx, cfg) {
  const c = wx.current, dy = wx.daily, hr = wx.hourly;
  const dow = (iso) => new Intl.DateTimeFormat("en-US", { timeZone: cfg.tz, weekday: "short" }).format(new Date(iso + "T12:00:00"));
  const t = clock(now, cfg.tz);

  const nowNight = isNight(minuteKey(now, cfg.tz), dy, c.is_day === 0);
  let hi = hr && hr.time ? hr.time.findIndex((iso) => iso >= hourKey(now, cfg.tz)) : -1;
  if (hi < 0) hi = 0;
  const hours = hr && hr.time
    ? hr.time.slice(hi, hi + 12).map((iso, i) => ({
        label: i === 0 ? "Now" : hourLabel(iso),
        temp: Math.round(hr.temperature_2m[hi + i]),
        code: hr.weather_code[hi + i],
        pop: hr.precipitation_probability ? hr.precipitation_probability[hi + i] : 0,
        night: i === 0 ? nowNight : isNight(iso, dy, hr.is_day ? hr.is_day[hi + i] === 0 : false),
      }))
    : [];

  let dayLen = "";
  if (dy.sunrise && dy.sunset) {
    const a = new Date(dy.sunrise[0]), b = new Date(dy.sunset[0]);
    const mins = Math.round((b - a) / 60000);
    dayLen = `${Math.floor(mins / 60)}h ${mins % 60}m`;
  }

  return {
    // Open-Meteo's own observation time (every 15 min), not now: the header then changes only
    // when the weather does, so the Worker can skip re-rendering unchanged pages.
    place: cfg.place, updated: c.time ? hm12(c.time) : t.updated, time: t,
    current: {
      temp: Math.round(c.temperature_2m), code: c.weather_code, night: nowNight,
      feels: Math.round(c.apparent_temperature), hum: Math.round(c.relative_humidity_2m),
      wind: Math.round(c.wind_speed_10m), hi: Math.round(dy.temperature_2m_max[0]), lo: Math.round(dy.temperature_2m_min[0]),
    },
    days: dy.time.map((iso, i) => ({ dow: i === 0 ? "Today" : dow(iso), code: dy.weather_code[i], hi: Math.round(dy.temperature_2m_max[i]), lo: Math.round(dy.temperature_2m_min[i]) })),
    hours,
    sun: dy.sunrise ? { rise: hm12(dy.sunrise[0]), set: hm12(dy.sunset[0]), dayLen } : null,
    radarHref: null,
  };
}

export function SAMPLE(now, cfg) {
  const t = clock(now, cfg.tz);
  return {
    place: cfg.place, updated: t.updated, time: t,
    current: { temp: 64, code: 2, feels: 61, hum: 78, wind: 8, hi: 69, lo: 52 },
    days: ["Today", "Fri", "Sat", "Sun", "Mon", "Tue"].map((dow, i) => ({ dow, code: [2, 3, 61, 80, 0, 1][i], hi: [69, 66, 58, 55, 60, 63][i], lo: [52, 49, 44, 42, 45, 48][i] })),
    hours: Array.from({ length: 12 }, (_, i) => ({ label: i === 0 ? "Now" : `${((new Date(now).getHours() + i) % 12) || 12} ${((new Date(now).getHours() + i) % 24) < 12 ? "AM" : "PM"}`, temp: 64 - Math.round(Math.sin(i / 3) * 6), code: [2, 2, 3, 61, 61, 3, 2, 1, 0, 0, 1, 2][i], pop: [10, 10, 20, 60, 70, 40, 20, 10, 0, 0, 0, 10][i] })),
    sun: { rise: "6:58 AM", set: "5:24 PM", dayLen: "10h 26m" },
    radarHref: null,
    claude: SAMPLE_CLAUDE,
  };
}

function until(epochS, now) {
  const s = Math.max(0, Math.round(epochS - now.getTime() / 1000));
  const d = Math.floor(s / 86400), h = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
  return d ? `${d}d ${h}h` : h ? `${h}h ${m}m` : `${m}m`;
}

function tokens(n) {
  return n >= 1e6 ? `${+(n / 1e6).toFixed(1)}M` : n >= 1e3 ? `${Math.round(n / 1e3)}k` : String(n);
}

// Relay /usage body -> display model. Project name is deliberately dropped.
export function buildClaude(raw, now, tz) {
  if (!raw || raw.age_s === -1 || raw.five_pct == null && raw.week_pct == null) return null;
  const at = (epochS) => new Intl.DateTimeFormat("en-US", { timeZone: tz, weekday: "short", hour: "numeric", minute: "2-digit" }).format(new Date(epochS * 1000));
  const win = (pct, reset) => pct == null ? null : { pct, resetIn: reset ? until(reset, now) : "", resetAt: reset ? at(reset) : "" };
  return {
    five: win(raw.five_pct, raw.five_reset),
    week: win(raw.week_pct, raw.week_reset),
    ctx: raw.ctx_pct == null ? null : { pct: raw.ctx_pct, used: tokens(raw.ctx_tokens || 0), size: tokens(raw.ctx_size || 0) },
    model: raw.model || "",
    age: raw.age_s ?? 0,
  };
}

export const SAMPLE_CLAUDE = { five: { pct: 47, resetIn: "1h 52m", resetAt: "Fri 4:10 PM" }, week: { pct: 63, resetIn: "1d 12h", resetAt: "Sun 3:00 AM" }, ctx: { pct: 21, used: "86k", size: "1M" }, model: "Opus 5.5", age: 12, sample: true };

export async function loadDashboardData(now, cfg, fetchImpl = fetch) {
  try {
    return buildData(now, await getWeather(cfg, fetchImpl), cfg);
  } catch (e) {
    return { ...SAMPLE(now, cfg), _error: e.message };
  }
}

// ---- Logs page (Settings > Logs). The device POSTs "#key value" status lines and the tail
// of its log ("HH:MM:SS message", on its own unset clock: GMT since boot); `ctx` is what the
// Worker found out itself. Returns the display model for pageLogs().
const LOG_BAD = /failed|bad response|error|timed out|refused|exceeded|decode failed|no route|unreachable/i;
const LOG_INFO = /run: starting|layout:|settings|registered|installed|update/i;
const LOG_TOUCH = /^(touch|tap) /;
export function buildLogs(body, ctx) {
  const now = ctx.now ?? Date.now(), tz = ctx.tz;
  const meta = {}, raw = [];
  for (const l of String(body || "").split(/\r?\n/)) {
    const m = /^#(\w+) (.*)$/.exec(l);
    if (m) meta[m[1]] = m[2].trim();
    else if (/^\d\d:\d\d:\d\d /.test(l)) raw.push(l);
  }
  const devNow = Number(meta.now) || 0, devSod = devNow % 86400;
  const clock = (ms) => new Intl.DateTimeFormat("en-US", { timeZone: tz, hour: "numeric", minute: "2-digit", second: "2-digit", hour12: true }).format(new Date(ms));
  let touches = 0;
  const lines = [];
  for (const l of raw) {
    const msg = l.slice(9);
    if (LOG_TOUCH.test(msg)) { touches++; continue; }
    const sod = +l.slice(0, 2) * 3600 + +l.slice(3, 5) * 60 + +l.slice(6, 8);
    const at = devNow ? now - (((devSod - sod) % 86400 + 86400) % 86400) * 1000 : null;
    // "http PATH: bad response (N bytes) HTTP/1.1 503" -> "weather page: Worker answered 503 ..."
    const hf = /^http (\S+?): bad response.*HTTP\/1\.[01] (\d{3})/.exec(msg);
    const what = hf && (/^\/\?page=(\w+)/.exec(hf[1]) ? `${/^\/\?page=(\w+)/.exec(hf[1])[1]} page` : hf[1].split("?")[0]);
    const text = hf ? `${what}: Worker answered ${hf[2]}${hf[2] === "503" ? " (over its CPU limit)" : ""}` : msg;
    lines.push({ at, time: at ? clock(at) : l.slice(0, 8), text, kind: LOG_BAD.test(msg) ? "bad" : LOG_INFO.test(msg) ? "info" : "" });
  }
  // Worker health from the device's side: page fetches that failed in the last 10 minutes.
  const fails = lines.filter((l) => l.at && now - l.at < 600000 && /: Worker answered|^http \/|^connect:|^dns /.test(l.text));
  const ago = (s) => (s < 90 ? `${Math.round(s)} s` : s < 5400 ? `${Math.round(s / 60)} min` : `${Math.round(s / 3600)} h`);
  const st = [];
  const sig = Number(meta.sig);
  st.push(meta.sig ? { name: "Wi-Fi", state: sig >= -67 ? "ok" : sig >= -77 ? "warn" : "bad", detail: `${sig} dBm${meta.ip ? ` · ${meta.ip}` : ""}` }
    : { name: "Wi-Fi", state: devNow ? "ok" : "off", detail: devNow ? "connected" : "no data from the mirror" });
  st.push({ name: "Worker", state: !fails.length ? "ok" : fails.length <= 5 ? "warn" : "bad",
    detail: !fails.length ? "no errors in 10 min" : `${fails.length} failed · last ${fails[fails.length - 1].time.replace(/:\d\d (?=[AP]M)/, " ")}` });
  const L = ctx.launch, probe = (meta.mac || "").split(" ");  // "IP ok|fail MS"
  if (L || meta.mac) {
    const reach = probe[1] === "ok", seen = L && L.online;
    st.push({ name: (L && L.name) || "Launch pad", state: reach && seen ? "ok" : reach || seen ? "warn" : "bad",
      detail: reach ? `reachable · ${probe[2]} ms` : meta.mac ? `mirror can't reach ${probe[0]}` : seen ? `seen ${ago(L.age)} ago` : "offline" });
  }
  const m = ctx.music;
  st.push({ name: "Spotify", state: !m || m.setup || !m.linked ? "off" : m.error ? "warn" : "ok",
    detail: !m || m.setup ? "not set up" : !m.linked ? "not linked" : m.error ? `error ${m.error}` : m.idle ? "linked, idle" : m.playing ? "playing" : "paused" });
  const c = ctx.claude;
  st.push({ name: "Claude relay", state: !c ? "bad" : c.age > 900 ? "warn" : "ok", detail: !c ? "no data" : `updated ${ago(c.age)} ago` });
  st.push({ name: "Weather", state: ctx.weatherOk ? "ok" : "bad", detail: ctx.weatherOk ? "Open-Meteo ok" : "Open-Meteo failed" });
  st.push({ name: "Radar", state: ctx.radarFrames ? "ok" : "bad", detail: ctx.radarFrames ? `NOAA · ${ctx.radarFrames} frames` : "NOAA unavailable" });
  const up = Number(meta.up);
  const device = devNow ? [
    meta.up ? `up ${up >= 86400 ? `${Math.floor(up / 86400)}d ` : ""}${Math.floor((up % 86400) / 3600)}h ${Math.floor((up % 3600) / 60)}m` : "",
    meta.mem ? `${meta.mem} MB free` : "", meta.fw ? `firmware ${meta.fw}` : "",
  ].filter(Boolean).join("  ·  ") : "This mirror's software doesn't send logs yet (needs the v11 firmware).";
  return { status: st, device, touches, lines: lines.reverse() };
}

// ---- space weather (NOAA SWPC, all public; the Space page and /space.txt)
const SWPC = "https://services.swpc.noaa.gov";
export const SPACE_SUN = "https://sdo.gsfc.nasa.gov/assets/img/latest/latest_512_0193.jpg";
export const SPACE_AURORA = `${SWPC}/json/ovation_aurora_latest.json`;
const FLARE = { A: 1e-8, B: 1e-7, C: 1e-6, M: 1e-5, X: 1e-4 };
// Each feed can fail on its own; what's missing is null.
export async function getSpace(fetchImpl = fetch) {
  const get = async (path, range, ttl = 60) => {
    try {
      const r = await fetchImpl(SWPC + path, { ...(range ? { headers: { range: `bytes=${range}` } } : { cf: { cacheTtl: ttl, cacheEverything: true } }), signal: AbortSignal.timeout(5000) });
      if (!r.ok) return null;
      // The big files are read in part (3 MB of wind, newest first): never pull a whole one by accident.
      if (range && r.status !== 206) return await r.body.cancel(), null;
      return range ? await r.text() : await r.json();
    } catch {
      return null;
    }
  };
  const [speed, mag, wind, kp1m, kpf, flare, scales] = await Promise.all([
    get("/products/summary/solar-wind-speed.json"), get("/products/summary/solar-wind-mag-field.json"),
    get("/json/rtsw/rtsw_wind_1m.json", "0-8000"), get("/json/planetary_k_index_1m.json", "-600"),
    get("/products/noaa-planetary-k-index-forecast.json", null, 600), get("/json/goes/primary/xray-flares-latest.json"), get("/products/noaa-scales.json", null, 600),
  ]);
  return buildSpace({ speed, mag, wind, kp1m, kpf, flare, scales });
}
export function buildSpace(f, now = new Date()) {
  const num = (v) => (v === null || v === undefined || v === "" || !Number.isFinite(Number(v)) ? null : Number(v));
  const first = (a) => (Array.isArray(a) && a.length ? a[0] : {});
  // The newest reading of the satellite NOAA is using that has a density.
  const act = (f.wind || "").split("}").find((r) => /"active": *true/.test(r) && /"proton_density": *[\d.]+/.test(r));
  const pick = (k) => (act ? num((new RegExp(`"${k}": *([\\d.]+)`).exec(act) || [])[1]) : null);
  const est = [...(f.kp1m || "").matchAll(/"estimated_kp": *([\d.]+)/g)].pop();
  const series = (Array.isArray(f.kpf) ? f.kpf : []).map((k) => ({ t: Date.parse(k.time_tag + "Z"), kp: num(k.kp), past: k.observed === "observed" })).filter((k) => k.kp !== null && k.t);
  const seen = series.filter((k) => k.t <= now), cls = String(first(f.flare).current_class || "");
  const watch = ["1", "2", "3"].map((k) => f.scales && f.scales[k]).filter((d) => d && d.G && num(d.G.Scale) >= 1).map((d) => ({ g: num(d.G.Scale), date: d.DateStamp }));
  return {
    kp: est ? num(est[1]) : seen.length ? seen[seen.length - 1].kp : null,
    bars: [...seen.slice(-8), ...series.filter((k) => k.t > now).slice(0, 16)].map((k) => ({ kp: k.kp, future: k.t > now })),
    speed: num(first(f.speed).proton_speed) ?? pick("proton_speed"),
    density: pick("proton_density"),
    bz: num(first(f.mag).bz_gsm),
    flare: /^[ABCMX]\d/.test(cls) ? cls : null,
    xray: /^[ABCMX]\d/.test(cls) ? FLARE[cls[0]] * parseFloat(cls.slice(1)) : null,
    watch: watch.sort((a, b) => b.g - a.g)[0] || null,
  };
}
// For the mirror's 3D scene (client space.c): only the lines we have.
export function spaceText(s) {
  return (s.speed !== null ? `wind ${s.speed} ${s.density ?? 5} ${s.bz ?? 0}\n` : "") + (s.kp !== null ? `kp ${s.kp}\n` : "") + (s.xray !== null ? `xray ${s.xray.toExponential(2)}\n` : "") || "none\n";
}

// ---- the rest of the Space page: launches, the space station, eclipses, meteor showers. All of it
// goes to the mirror as lines of "|"-separated fields (/space/sky.txt); it draws and counts down itself.
const LL2 = "https://ll.thespacedevs.com/2.3.0/launches/upcoming/?limit=12&mode=normal";  // free: 15 requests an hour
const TLE = "https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=TLE";
const RLL = "https://fdo.rocketlaunch.live/json/launches/next/5", TLE2 = "https://api.wheretheiss.at/v1/satellites/25544/tles";
const UA = { "user-agent": "space-dashboard/1.0" };
// Both free services count requests by address, and Cloudflare's addresses are shared: each has a second source.
async function ask(url, fetchImpl) {
  try {
    const r = await fetchImpl(url, { headers: UA, signal: AbortSignal.timeout(8000) });
    if (r.ok) return await r.text();
    await r.body?.cancel();
    console.log(`${new URL(url).host}: ${r.status}`);
  } catch (e) {
    console.log(`${new URL(url).host}: ${e.name}`);
  }
  return null;
}
const parsed = (t) => { try { return JSON.parse(t); } catch { return null; } };
export async function fetchLaunches(fetchImpl = fetch) {  // null = no answer
  const j = parsed(await ask(LL2, fetchImpl));
  return Array.isArray(j?.results) ? launchRows(j) : null;
}
export async function fetchLaunches2(fetchImpl = fetch) {
  const j = parsed(await ask(RLL, fetchImpl));
  return Array.isArray(j?.result) ? launchRows2(j) : null;
}
export async function fetchStation(fetchImpl = fetch) {  // the station's orbit: [line 1, line 2]
  const two = (t) => { const l = String(t || "").split(/\r?\n/).filter((x) => /^[12] 25544/.test(x)).map((x) => x.trimEnd()); return l.length === 2 && l[0].length === 69 && l[1].length === 69 ? l : null; };
  const j = parsed(await ask(TLE2, fetchImpl));
  return two(`${j?.line1}\n${j?.line2}`) || two(await ask(TLE, fetchImpl));  // CelesTrak doesn't answer Cloudflare
}
// The mirror's fonts are plain ASCII.
const LETTERS = { ø: "o", Ø: "O", æ: "ae", ł: "l", ß: "ss", ð: "d" };
const plain = (t, max = 60) => String(t ?? "").replace(/[øØæłßð]/g, (c) => LETTERS[c]).normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[\u2018\u2019]/g, "'").replace(/[\u201c\u201d]/g, '"').replace(/[\u2013\u2014]/g, "-").replace(/[^ -~]/g, "").replace(/\|/g, "/").trim().slice(0, max);
const STATE = { AK: "Alaska", CA: "California", FL: "Florida", TX: "Texas", VA: "Virginia" };
export function launchSite(name) {
  const p = plain(name, 120).split(",").map((x) => x.trim()), last = p[p.length - 1];
  if (last === "USA" && p.length > 2) return `${p[0].replace(/ (SFB|SFS|AFS|AFB)$/, "").replace(/^SpaceX /, "").replace("Kennedy Space Center", "Kennedy").replace("Wallops Flight Facility", "Wallops Island")}, ${STATE[p[p.length - 2]] || p[p.length - 2]}`;
  const land = { "People's Republic of China": "China", "Russian Federation": "Russia", "Republic of Kazakhstan": "Kazakhstan", "French Guiana": "French Guiana" }[last] || last;
  if (last === "French Guiana") return "Kourou, French Guiana";
  const town = (/Mahia/.test(name) ? "Mahia" : p[0]).replace(/ (Satellite Launch Center|Space Launch Site|Space Launch Center|Space Cent(er|re)|Cosmodrome|Spaceport)$/, "");
  return p.length > 1 && town !== land ? `${town}, ${land}` : town;
}
const LAUNCH_STATE = { 1: "Go", 2: "Date not set", 3: "Launched", 4: "Failed", 5: "On hold", 6: "In flight", 7: "Partly failed", 8: "Not confirmed", 9: "Launched" };
export function launchRows(j) {
  return (Array.isArray(j?.results) ? j.results : []).map((l) => {
    const [first, ...rest] = String(l.name || "").split(" | "), mission = rest.join(" ").replace(/^Unknown Payload$/i, "Payload not announced");
    return { id: String(l.id || "").replace(/[^0-9a-z]/g, "").slice(0, 8), t: Math.floor(Date.parse(l.net) / 1000), prec: l.net_precision?.abbrev || "MIN", state: LAUNCH_STATE[l.status?.id] || "", done: [3, 4, 7, 9].includes(l.status?.id), fly: l.status?.id === 6,
      live: !!l.webcast_live, rocket: plain(l.rocket?.configuration?.name || first, 28), mission: plain(mission, 60), site: launchSite(l.pad?.location?.name || ""), lat: Number(l.pad?.latitude), lon: Number(l.pad?.longitude) };
  }).filter((l) => l.t && l.id && Number.isFinite(l.lat) && Number.isFinite(l.lon));
}
// RocketLaunch.live has no coordinates and no word on go / no go.
const SITES = [[/Canaveral/, 28.49, -80.57], [/Kennedy/, 28.6, -80.62], [/Vandenberg/, 34.63, -120.61], [/Starbase|Boca Chica/, 25.997, -97.155], [/Wallops|Mid-Atlantic/, 37.84, -75.48], [/Kodiak|Pacific Spaceport/, 57.44, -152.34],
  [/Mahia/, -39.26, 177.86], [/Guiana|Kourou/, 5.24, -52.77], [/Baikonur/, 45.96, 63.31], [/Plesetsk/, 62.93, 40.58], [/Vostochny/, 51.88, 128.33], [/Jiuquan/, 40.96, 100.29], [/Xichang/, 28.25, 102.03], [/Taiyuan/, 38.85, 111.61],
  [/Wenchang|Hainan/, 19.61, 110.95], [/Haiyang|Yellow Sea/, 36.7, 121.2], [/Satish|Sriharikota/, 13.73, 80.23], [/Tanegashima/, 30.4, 130.97], [/Uchinoura/, 31.25, 131.08], [/Kii/, 33.54, 135.89], [/Naro/, 34.43, 127.54], [/Semnan/, 35.23, 53.92], [/Shahroud/, 36.2, 55.33], [/Palmachim/, 31.88, 34.68], [/And[o\u00f8]ya/, 69.29, 16.02], [/Esrange/, 67.89, 21.1], [/Saxa/, 60.82, -0.76], [/Bowen/, -19.96, 148.11]];
export function launchRows2(j) {
  return j.result.map((l) => {
    const p = l.pad?.location || {}, at = SITES.find(([re]) => re.test(p.name || "")), exact = l.t0 || l.win_open;
    const mission = l.missions?.[0]?.name || l.name || "", rocket = l.vehicle?.name || "";
    return { id: `r${l.id}`, t: exact ? Math.floor(Date.parse(exact) / 1000) : Number(l.sort_date), prec: exact ? "MIN" : l.est_date?.day || /\d$/.test(l.date_str || "") ? "DAY" : "M", state: "", done: [0, 1, 2].includes(l.result), fly: false, live: false,
      rocket: /^Unconfirmed|^$|^TBD$/.test(rocket) ? "Rocket not announced" : plain(rocket, 28), mission: /^TBD$|^$/.test(mission) ? "Payload not announced" : plain(mission, 60),
      site: launchSite(p.state ? `${p.name}, ${p.state}, USA` : `${p.name}, ${p.country}`), lat: at?.[1], lon: at?.[2] };
  }).filter((l) => l.t && l.lat != null);
}
export function when(t, tz, now = Date.now(), prec = "MIN") {  // "Today 7:45 PM", "Thu around 8 AM", "Jan 4", "January"
  const d = new Date(t * 1000), f = (o, x = d) => new Intl.DateTimeFormat("en-US", { timeZone: tz, ...o }).format(x).replace(/\u202f/g, " ");
  if (!["SEC", "MIN", "HR", "DAY"].includes(prec)) return f({ month: "long", timeZone: "UTC" });
  const key = (x) => f({ year: "numeric", month: "2-digit", day: "2-digit" }, new Date(x)), ms = t * 1000;
  const day = key(ms) === key(now) ? "Today" : key(ms) === key(now + 864e5) ? "Tomorrow" : key(ms) === key(now - 864e5) ? "Yesterday" : Math.abs(ms - now) < 6 * 864e5 ? f({ weekday: "short" }) : f({ month: "short", day: "numeric" });
  return prec === "DAY" ? day : prec === "HR" ? `${day} around ${f({ hour: "numeric" })}` : `${day} ${f({ hour: "numeric", minute: "2-digit" })}`;
}
const zoneMin = (t, tz) => {  // minutes east of UTC at that moment
  const p = Object.fromEntries(new Intl.DateTimeFormat("en-US", { timeZone: tz, hourCycle: "h23", year: "numeric", month: "numeric", day: "numeric", hour: "numeric", minute: "numeric" }).formatToParts(new Date(t * 1000)).map((x) => [x.type, Number(x.value)]));
  return Math.round((Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute) - Math.floor(t / 60) * 6e4) / 6e4);
};
function clocksChange(s, tz) {  // [when, minutes east of UTC from then on], if it is within 45 days
  let a = s, b = s + 45 * 86400;
  const z = zoneMin(b, tz), old = zoneMin(a, tz);
  if (z === old) return null;
  while (b - a > 60) { const m = (a + b) / 2; if (zoneMin(m, tz) === old) a = m; else b = m; }
  return [Math.round(b / 900) * 900, z];
}
export function skyText({ launches, station, eclipses, showers }, cfg, now = Date.now()) {
  const s = now / 1000, line = (...a) => a.join("|") + "\n";
  const go = (launches || []).filter((l) => (l.done ? s - l.t < 5400 : s - l.t < 6 * 3600 || l.fly)).sort((a, b) => a.t - b.t).slice(0, 5);
  const clocks = clocksChange(s, cfg.tz);
  return line("place", plain(cfg.place.split(",")[0], 20), cfg.lat, cfg.lon) + (clocks ? line("clocks", ...clocks) : "") + (station ? line("iss", ...station) : "") +
    (launches ? line("launches", go.length) : "") +
    go.map((l) => line("launch", l.id, l.t, ["SEC", "MIN"].includes(l.prec) ? 1 : 0, l.done ? 2 : l.fly ? 1 : 0, l.live && !l.done ? "Live video is on" : l.state, l.rocket, l.mission, l.site, l.lat.toFixed(3), l.lon.toFixed(3), when(l.t, cfg.tz, now, l.prec))).join("") +
    showers.filter((r) => r.t > s - 36 * 3600).slice(0, 5).map((r) => line("shower", r.name, r.t, r.from <= s ? 1 : 0, r.zhr, r.ra, r.dec, r.v, r.moon, r.sky, when(r.t, cfg.tz, now, "DAY"))).join("") +
    eclipses.filter((e) => e.t > s - 4 * 3600).slice(0, 5).map((e) => line("eclipse", e.sun ? 1 : 0, e.kind, e.t, zoneMin(e.t, cfg.tz), ...e.x, ...e.y, e.pen, e.umb, e.name, e.day, e.see, e.seen ? 1 : 0)).join("");
}
