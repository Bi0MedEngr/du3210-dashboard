import { renderSVG, PAGES } from "./dashboard.mjs";
import { resolveConfig, loadDashboardData, SAMPLE_CLAUDE, getSpace } from "./data.mjs";
import { readFileSync, writeFileSync } from "node:fs";

const cfg = resolveConfig("");
const data = await loadDashboardData(new Date(), cfg);
if (data._error) console.error("live fetch failed, using sample:", data._error);
data.claude ??= SAMPLE_CLAUDE;
data.space = await getSpace(), data.spaceDraws = true;

// Radar: basemap only (the Worker adds the newest NOAA frame).
data.radarBaseHref = `data:image/png;base64,${readFileSync(new URL("./worker/assets/radar_base.png", import.meta.url)).toString("base64")}`;

for (const p of PAGES) {
  writeFileSync(new URL(`./preview-${p.id}.svg`, import.meta.url), renderSVG(data, { page: p.id }));
  console.log(`wrote preview-${p.id}.svg`);
}
