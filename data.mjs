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
