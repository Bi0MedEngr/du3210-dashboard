# DU3210 Dashboard

A widescreen info dashboard (1600×600) for a repurposed DU3210 "streaming mirror"
— an Allwinner `sun8iw19p1` touchscreen running OpenWrt. The stock dashcam app
(`sdvcam`, no camera on this board) is replaced by a thin on-device client that
fetches a rendered PNG over HTTPS and blits it to `/dev/fb0`.

## Pieces

- **`dashboard.mjs`** — the renderer. `renderSVG(data)` → a 1600×600 SVG. One
  source of truth, shared by the preview page, the Worker and the device.
- **`data.mjs`** — location config + live weather (Open-Meteo, no API key) and
  the clock. Falls back to sample data offline.
- **`index.html` / `app.mjs`** — the GitHub Pages live preview (this page),
  so changes can be seen in a browser without flashing the device.
- **`preview.mjs`** — Node script that writes `preview.svg` for local checks.
- **`worker/`** — Cloudflare Worker that renders the SVG to a PNG the device
  fetches (`@resvg/resvg-wasm`).
- **`client/`** — the musl-armhf framebuffer client for the device.

## Live preview

https://bi0medengr.github.io/du3210-dashboard/

Location is configurable by query string:
`?lat=29.78&lon=-95.82&place=Katy,%20TX&tz=America/Chicago`

## Local preview

```
node preview.mjs      # writes preview.svg
rsvg-convert -w 1600 -h 600 preview.svg -o preview.png
```
