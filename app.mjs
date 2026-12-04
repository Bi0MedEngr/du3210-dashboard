import { renderSVG, PAGES } from "./dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE, SAMPLE_CLAUDE } from "./data.mjs";

const cfg = resolveConfig(location.search);
const stage = document.getElementById("stage");
const badge = document.getElementById("badge");
let wx = null;
let claude = null;
const q = new URLSearchParams(location.search);
const WORKER = q.get("worker") || "https://du3210-dashboard.kris-hoffman.workers.dev";
const KEY = q.get("key");
let active = new URLSearchParams(location.search).get("page");
if (!PAGES.some((p) => p.id === active)) active = PAGES[0].id;

function paint() {
  const now = new Date();
  const data = wx ? buildData(now, wx, cfg) : SAMPLE(now, cfg);
  data.claude = claude || SAMPLE_CLAUDE;
  stage.innerHTML = renderSVG(data, { page: active });
  const svg = stage.firstElementChild;
  svg.removeAttribute("width");
  svg.removeAttribute("height");
  svg.style.width = "100%";
  svg.style.height = "100%";
}

stage.addEventListener("click", (e) => {
  const g = e.target.closest("[data-page]");
  if (!g) return;
  active = g.getAttribute("data-page");
  const u = new URL(location.href);
  u.searchParams.set("page", active);
  history.replaceState(null, "", u);
  paint();
});

async function fetchWeather() {
  try {
    wx = await getWeather(cfg);
    badge.style.display = "none";
  } catch {
    wx = null;
    badge.textContent = "offline · sample data";
    badge.style.display = "block";
  }
  paint();
}

async function fetchClaude() {
  try {
    const r = await fetch(`${WORKER}/claude.json${KEY ? `?key=${encodeURIComponent(KEY)}` : ""}`);
    claude = r.ok ? await r.json() : null;
  } catch {
    claude = null;
  }
  paint();
}

fetchWeather();
fetchClaude();
setInterval(paint, 1000);
setInterval(fetchClaude, 30 * 1000);
setInterval(fetchWeather, 10 * 60 * 1000);
