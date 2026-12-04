import { renderSVG } from "./dashboard.mjs";
import { resolveConfig, loadDashboardData } from "./data.mjs";
import { writeFileSync } from "node:fs";
const cfg = resolveConfig("");
const data = await loadDashboardData(new Date(), cfg);
if (data._error) console.error("live fetch failed, using sample:", data._error);
writeFileSync(new URL("./preview.svg", import.meta.url), renderSVG(data));
console.log("wrote preview.svg");
