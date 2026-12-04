// Shared 1600x600 widescreen dashboard renderer.
// renderSVG(data) -> SVG string. Reused by the local preview and the Worker.
// Pure string templating: no DOM, runs in Node and in a Cloudflare Worker.

export const W = 1600, H = 600;

const C = {
  bg0: "#0b1120", bg1: "#111c32", card: "#16233f", cardEdge: "#223150",
  ink: "#f2f6ff", sub: "#8aa0c6", faint: "#5a6f95",
  accent: "#4aa8ff", warm: "#ffb24a", cool: "#6fe3c4", hot: "#ff6b6b",
};

// Open-Meteo WMO weather codes -> label + icon key
export function wmo(code) {
  const m = {
    0: ["Clear", "sun"], 1: ["Mostly clear", "sun"], 2: ["Partly cloudy", "pcloud"],
    3: ["Overcast", "cloud"], 45: ["Fog", "fog"], 48: ["Rime fog", "fog"],
    51: ["Light drizzle", "drizzle"], 53: ["Drizzle", "drizzle"], 55: ["Heavy drizzle", "drizzle"],
    61: ["Light rain", "rain"], 63: ["Rain", "rain"], 65: ["Heavy rain", "rain"],
    66: ["Freezing rain", "rain"], 67: ["Freezing rain", "rain"],
    71: ["Light snow", "snow"], 73: ["Snow", "snow"], 75: ["Heavy snow", "snow"], 77: ["Snow grains", "snow"],
    80: ["Rain showers", "rain"], 81: ["Rain showers", "rain"], 82: ["Heavy showers", "rain"],
    85: ["Snow showers", "snow"], 86: ["Snow showers", "snow"],
    95: ["Thunderstorm", "storm"], 96: ["Thunderstorm", "storm"], 99: ["Thunderstorm", "storm"],
  };
  return m[code] || ["—", "cloud"];
}

const esc = (s) => String(s).replace(/[&<>]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" }[c]));

// --- weather icons: compact, drawn at a 0..100 box, translated/scaled by caller ---
function icon(key, x, y, s, color) {
  const g = (inner) => `<g transform="translate(${x} ${y}) scale(${s / 100})">${inner}</g>`;
  const sun = `<circle cx="50" cy="50" r="22" fill="${C.warm}"/>${
    Array.from({ length: 8 }, (_, i) => {
      const a = (i * Math.PI) / 4; const x1 = 50 + Math.cos(a) * 30, y1 = 50 + Math.sin(a) * 30;
      const x2 = 50 + Math.cos(a) * 40, y2 = 50 + Math.sin(a) * 40;
      return `<line x1="${x1.toFixed(1)}" y1="${y1.toFixed(1)}" x2="${x2.toFixed(1)}" y2="${y2.toFixed(1)}" stroke="${C.warm}" stroke-width="6" stroke-linecap="round"/>`;
    }).join("")}`;
  const cloud = (col = "#cdd9ef") => `<path d="M28 68 a18 18 0 0 1 2 -35 a24 24 0 0 1 45 -3 a16 16 0 0 1 1 38 Z" fill="${col}"/>`;
  const drops = (col, n = 3) => Array.from({ length: n }, (_, i) =>
    `<line x1="${34 + i * 16}" y1="72" x2="${30 + i * 16}" y2="88" stroke="${col}" stroke-width="5" stroke-linecap="round"/>`).join("");
  const flakes = (col) => Array.from({ length: 3 }, (_, i) =>
    `<circle cx="${34 + i * 16}" cy="80" r="4" fill="${col}"/>`).join("");
  switch (key) {
    case "sun": return g(sun);
    case "pcloud": return g(`<g transform="translate(-6 -10) scale(0.7)">${sun}</g>${cloud()}`);
    case "cloud": return g(cloud("#b9c6e0"));
    case "fog": return g(`${cloud("#b9c6e0")}${[78, 86].map((yy) => `<line x1="20" y1="${yy}" x2="82" y2="${yy}" stroke="${C.faint}" stroke-width="5" stroke-linecap="round"/>`).join("")}`);
    case "drizzle": return g(`${cloud()}${drops(C.accent, 2)}`);
    case "rain": return g(`${cloud()}${drops(C.accent, 3)}`);
    case "snow": return g(`${cloud()}${flakes("#dbe7ff")}`);
    case "storm": return g(`${cloud("#9fb0d0")}<path d="M52 70 l-12 18 h10 l-6 16 l20 -24 h-10 l8 -10 Z" fill="${C.warm}"/>`);
    default: return g(cloud());
  }
}

function round(x, y, w, h, r) { return `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ry="${r}"/>`; }

export function renderSVG(d) {
  const t = d.time; // {hhmm, ampm, dateLine}
  const cur = d.current; // {temp, code, feels, hum, wind, hi, lo}
  const [curLabel, curIcon] = wmo(cur.code);
  const days = d.days; // [{dow, code, hi, lo}]

  const divX = 760;
  // forecast strip geometry
  const stripY = 452, stripH = 116, pad = 48, gap = 18;
  const n = days.length;
  const colW = (W - pad * 2 - gap * (n - 1)) / n;

  const fcCols = days.map((day, i) => {
    const x = pad + i * (colW + gap);
    const [, ic] = wmo(day.code);
    return `
      <g>
        ${round(x, stripY, colW, stripH, 18).replace("<rect", `<rect fill="${i === 0 ? C.bg1 : C.card}" stroke="${C.cardEdge}" stroke-width="1.5"`)}
        <text x="${x + colW / 2}" y="${stripY + 30}" text-anchor="middle" font-size="24" font-weight="700" fill="${i === 0 ? C.accent : C.sub}">${esc(day.dow)}</text>
        ${icon(ic, x + colW / 2 - 28, stripY + 28, 56, C.ink)}
        <text x="${x + colW / 2}" y="${stripY + stripH - 20}" text-anchor="middle" font-size="26" fill="${C.ink}"><tspan font-weight="700">${day.hi}°</tspan><tspan fill="${C.sub}">  ${day.lo}°</tspan></text>
      </g>`;
  }).join("");

  return `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}" font-family="Helvetica, Arial, sans-serif">
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="${C.bg1}"/><stop offset="1" stop-color="${C.bg0}"/>
    </linearGradient>
  </defs>
  <rect width="${W}" height="${H}" fill="url(#bg)"/>

  <!-- location + updated -->
  <text x="48" y="58" font-size="26" font-weight="700" fill="${C.sub}" letter-spacing="2">${esc(d.place.toUpperCase())}</text>
  <text x="${W - 48}" y="58" text-anchor="end" font-size="22" fill="${C.faint}">updated ${esc(d.updated)}</text>

  <!-- clock -->
  <text x="48" y="250" font-size="210" font-weight="800" fill="${C.ink}" letter-spacing="-4">${esc(t.hhmm)}<tspan font-size="70" fill="${C.sub}" dx="14">${esc(t.ampm)}</tspan></text>
  <text x="54" y="330" font-size="40" font-weight="600" fill="${C.sub}">${esc(t.dateLine)}</text>

  <!-- divider -->
  <line x1="${divX}" y1="96" x2="${divX}" y2="380" stroke="${C.cardEdge}" stroke-width="2"/>

  <!-- current weather -->
  ${icon(curIcon, divX + 40, 110, 150, C.ink)}
  <text x="${divX + 220}" y="258" font-size="170" font-weight="800" fill="${C.ink}">${cur.temp}<tspan font-size="80" dy="-70" fill="${C.sub}">°</tspan></text>
  <text x="${divX + 44}" y="318" font-size="40" font-weight="600" fill="${C.ink}">${esc(curLabel)}</text>

  <!-- current detail chips -->
  ${[
    ["Feels", `${cur.feels}°`], ["Humidity", `${cur.hum}%`], ["Wind", `${cur.wind} mph`], ["Hi / Lo", `${cur.hi}° / ${cur.lo}°`],
  ].map(([k, v], i) => {
    const x = divX + 44 + i * 200;
    return `<text x="${x}" y="368" font-size="22" fill="${C.faint}">${esc(k)}</text>
            <text x="${x}" y="402" font-size="34" font-weight="700" fill="${C.ink}">${esc(v)}</text>`;
  }).join("")}

  <!-- forecast strip -->
  ${fcCols}
</svg>`;
}
