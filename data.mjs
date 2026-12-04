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

export function clock(now, tz) {
  const p = new Intl.DateTimeFormat("en-US", { timeZone: tz, hour: "numeric", minute: "2-digit", hour12: true }).formatToParts(now);
  const hh = p.find((x) => x.type === "hour").value;
  const mm = p.find((x) => x.type === "minute").value;
  const ampm = p.find((x) => x.type === "dayPeriod").value;
  const dateLine = new Intl.DateTimeFormat("en-US", { timeZone: tz, weekday: "long", month: "long", day: "numeric" }).format(now);
  const updated = new Intl.DateTimeFormat("en-US", { timeZone: tz, hour: "numeric", minute: "2-digit", hour12: true }).format(now);
  return { hhmm: `${hh}:${mm}`, ampm, dateLine, updated };
}

export async function getWeather(cfg, fetchImpl = fetch) {
  const u = `https://api.open-meteo.com/v1/forecast?latitude=${cfg.lat}&longitude=${cfg.lon}` +
    `&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m` +
    `&daily=weather_code,temperature_2m_max,temperature_2m_min&temperature_unit=fahrenheit` +
    `&wind_speed_unit=mph&timezone=${encodeURIComponent(cfg.tz)}&forecast_days=6`;
  const r = await fetchImpl(u);
  if (!r.ok) throw new Error(`open-meteo ${r.status}`);
  return r.json();
}

export function buildData(now, wx, cfg) {
  const c = wx.current, dy = wx.daily;
  const dow = (iso) => new Intl.DateTimeFormat("en-US", { timeZone: cfg.tz, weekday: "short" }).format(new Date(iso + "T12:00:00"));
  const t = clock(now, cfg.tz);
  return {
    place: cfg.place, updated: t.updated, time: t,
    current: {
      temp: Math.round(c.temperature_2m), code: c.weather_code,
      feels: Math.round(c.apparent_temperature), hum: Math.round(c.relative_humidity_2m),
      wind: Math.round(c.wind_speed_10m), hi: Math.round(dy.temperature_2m_max[0]), lo: Math.round(dy.temperature_2m_min[0]),
    },
    days: dy.time.map((iso, i) => ({ dow: i === 0 ? "Today" : dow(iso), code: dy.weather_code[i], hi: Math.round(dy.temperature_2m_max[i]), lo: Math.round(dy.temperature_2m_min[i]) })),
  };
}

export const SAMPLE = (now, cfg) => ({
  place: cfg.place, updated: clock(now, cfg.tz).updated, time: clock(now, cfg.tz),
  current: { temp: 64, code: 2, feels: 61, hum: 78, wind: 8, hi: 69, lo: 52 },
  days: ["Today", "Fri", "Sat", "Sun", "Mon", "Tue"].map((dow, i) => ({ dow, code: [2, 3, 61, 80, 0, 1][i], hi: [69, 66, 58, 55, 60, 63][i], lo: [52, 49, 44, 42, 45, 48][i] })),
});

export async function loadDashboardData(now, cfg, fetchImpl = fetch) {
  try {
    return buildData(now, await getWeather(cfg, fetchImpl), cfg);
  } catch (e) {
    return { ...SAMPLE(now, cfg), _error: e.message };
  }
}
