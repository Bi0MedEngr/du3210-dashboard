import { renderSVG } from "./dashboard.mjs";
import { resolveConfig, getWeather, buildData, SAMPLE } from "./data.mjs";

const cfg = resolveConfig(location.search);
const stage = document.getElementById("stage");
const badge = document.getElementById("badge");
let wx = null;

function paint() {
  const now = new Date();
  stage.innerHTML = renderSVG(wx ? buildData(now, wx, cfg) : SAMPLE(now, cfg));
  const svg = stage.firstElementChild;
  svg.removeAttribute("width");
  svg.removeAttribute("height");
  svg.style.width = "100%";
  svg.style.height = "100%";
}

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

fetchWeather();
setInterval(paint, 1000);
setInterval(fetchWeather, 10 * 60 * 1000);
