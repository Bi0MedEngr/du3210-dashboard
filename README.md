# DU3210 Dashboard

A widescreen info dashboard (1600×600) for a repurposed DU3210 "streaming mirror"
— an Allwinner `sun8iw19p1` touchscreen running OpenWrt. The stock dashcam app
(`sdvcam`, no camera on this board) is replaced by a thin on-device client that
fetches a rendered PNG over HTTPS and blits it to `/dev/fb0`.

A left **nav rail** selects pages: **Weather**, **Hourly**, **Radar**, **Clock**, **Claude**.

## Pieces

- **`dashboard.mjs`** — the renderer. `renderSVG(data, {page})` → a 1600×600 SVG,
  including the nav rail. One source of truth, shared by the preview page, the
  Worker and the device. Pages are registered in the exported `PAGES`.
- **`data.mjs`** — location/radar config + live weather (Open-Meteo, no API key),
  the clock, and the NWS radar URL. Falls back to sample data offline.
- **`index.html` / `app.mjs`** — the GitHub Pages live preview. Tap a nav item to
  switch pages. Lets us iterate in a browser without flashing the device.
- **`fonts/`** — DejaVu Sans (regular + bold), embedded by the Worker so the
  device PNG matches the preview exactly.
- **`preview.mjs`** — Node script that writes `preview-<page>.svg` for local checks.
- **`worker/`** — Cloudflare Worker: renders each page to a PNG with
  `@resvg/resvg-wasm`, inlining the radar image. This is what the device fetches.
- **`client/`** — the musl-armhf framebuffer client for the device (to come).

## Live preview

https://bi0medengr.github.io/du3210-dashboard/

Query string overrides:
`?page=radar&lat=29.78&lon=-95.82&place=Katy,%20TX&tz=America/Chicago&radar=KHGX`

- `page` — `weather` | `hourly` | `radar` | `clock` | `claude`
- `radar` — NWS RIDGE station (e.g. `KHGX` for Houston/Katy)

## Worker (device image source)

```
cd worker
npm install
npx wrangler deploy        # first run prompts a Cloudflare login
./set-secrets.sh           # copies the claude-relay token into RELAY_TOKEN
```

The device requests, e.g.:
`https://du3210-dashboard.<subdomain>.workers.dev/?page=weather`

Weather comes from Open-Meteo; radar from NWS RIDGE. No API keys.

## Claude page

Claude Code usage (5-hour and 7-day limits as rings, colored green/yellow/red at
60/85%; context as a number; model; freshness). The Worker reads it server-side
from the `claude-relay` Worker with the `RELAY_TOKEN` secret. The token never
reaches the device or the browser. `GET /claude.json` serves the same display
model (no project name) to the Pages preview, which shows sample data until the
Worker is deployed.

The Mac's status line only feeds the relay when it's set to push there every
time: `"always": true` in `~/.claude/claude-meter/relay.json`. Without it the
relay is only a fallback and goes stale while the ring board is on the LAN.

Optional: set a `DASH_KEY` secret to require `?key=` for the Claude page and
`/claude.json`.

## Local preview

```
npm install           # dev-only, for @resvg/resvg-js
node preview.mjs      # writes preview-<page>.svg
rsvg-convert -w 1600 -h 600 preview-weather.svg -o preview-weather.png
```
