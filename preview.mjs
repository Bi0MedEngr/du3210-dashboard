import { renderSVG, PAGES } from "./dashboard.mjs";
import { resolveConfig, loadDashboardData, radarUrl, SAMPLE_CLAUDE } from "./data.mjs";
import { writeFileSync } from "node:fs";

const cfg = resolveConfig("");
const data = await loadDashboardData(new Date(), cfg);
if (data._error) console.error("live fetch failed, using sample:", data._error);
data.claude ??= SAMPLE_CLAUDE;

try {
  const r = await fetch(radarUrl(cfg.radar));
  const buf = Buffer.from(await r.arrayBuffer());
  data.radarHref = `data:image/gif;base64,${buf.toString("base64")}`;
} catch (e) {
  console.error("radar inline failed:", e.message);
  data.radarHref = null;
}

for (const p of PAGES) {
  writeFileSync(new URL(`./preview-${p.id}.svg`, import.meta.url), renderSVG(data, { page: p.id }));
  console.log(`wrote preview-${p.id}.svg`);
}
