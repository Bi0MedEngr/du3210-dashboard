# DU3210 Dashboard

A widescreen info dashboard (1600×600) for a repurposed DU3210 "streaming mirror"
— an Allwinner `sun8iw19p1` touchscreen running OpenWrt. The stock dashcam app
(`sdvcam`, no camera on this board) is replaced by a thin on-device client that
fetches a rendered PNG over HTTPS and blits it to `/dev/fb0`.

A left **nav rail** selects pages: **Weather**, **Hourly**, **Radar**, **Clock**, **Music**, **Claude**.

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

## Launch page

A Stream Deck-style grid (up to 15 tiles) that runs things on a Mac. The Mac runs
`launchpad/launchpad.py` (stdlib Python; `launchpad/install.sh` sets it up as a
LaunchAgent). Buttons live in `~/.config/du3210-launchpad/buttons.json` (see
`buttons.example.json`): `open` (app, path or URL), `shortcut` (Shortcuts name),
`shell`, `applescript`, `keys` (e.g. `cmd+shift+m`, needs Accessibility permission).

- The helper registers its LAN address and button list with the Worker
  (`POST /launch/register`, keyed) every minute; the Worker draws the page and adds
  the tiles (`launch:ID`) and `! launch IP PORT` to `/layout.txt?v=5`.
- The device sends taps straight to the Mac: `GET http://IP:PORT/run?id=ID&key=...`.
  Only buttons in the Mac's file can run. The tile tints blue, then green (ran) or red.
- Works while the Mac is on the same network as the mirror.
- Real logos when one can be found: the helper takes an app's, folder's or file's own
  icon from macOS, or a site's apple-touch-icon / favicon (`"logo"` overrides: app name,
  path, URL or `none`), and uploads each once by hash (`POST /launch/logo`, one KV value
  `launch:logos`). Buttons without one keep the drawn iOS-style icon.
- Several Macs can share one button file (install.sh links `../../launchpad-config/buttons.json`
  if it exists); its `"host"` names the Mac that runs the pad, the others stay on standby.

## Settings page

Font (13 choices) and screen brightness (Night, Dim, Medium, Bright, Full), stored on
the mirror. Brightness drives the panel backlight through `/dev/disp`
(`DISP_LCD_SET_BRIGHTNESS` 0x102, level 12..255, the call and floor the stock app uses);
Night also darkens the picture. Without backlight control the client dims the picture.

## Music page

Spotify now playing with prev/play/next, and the playing playlist on the right,
scrolled with a finger on the device. One linked account (`/spotify/login`); the
refresh token stays in the Worker's KV, and the device only sends `DASH_KEY`.

- `/music/list.txt` gives the list's on-screen box and colors, the playlist, its
  row count and the playing row. `/music/tile.png?...&t=K` renders 16 rows at a
  time. The client fetches tiles around the view (at most 6 kept), tints the
  playing row itself, and follows the song unless the list was touched in the last 15 s.
- Tap a row to play it (`/spotify/act?do=pick&pl=ID&i=N`).
- Tap the card header ("Playlists ›") to list your playlists instead: up to 4 recently
  played first, then your library (`/music/list.txt?mode=playlists`). Tap one to start it
  (`do=startpl&v=VERSION&i=N`); "‹ Back" returns to the tracks. Needs the scopes
  `playlist-read-private playlist-read-collaborative user-read-recently-played`; a login
  from before they were added must be redone (`/spotify/login?key=...`).
- Track lists are cached per playlist snapshot in KV (`spotify:pl2:*`, 14 days).
- Spotify (Feb 2026 API) lists only playlists the linked user owns or collaborates
  on, from `/playlists/{id}/items`. Albums, radio and others' playlists show a note.
- Spotify sometimes plays a different copy of a song than the playlist holds (another
  URI, no `linked_from`), so the playing row falls back to title + artist, closest length.

## Local preview

```
npm install           # dev-only, for @resvg/resvg-js
node preview.mjs      # writes preview-<page>.svg
rsvg-convert -w 1600 -h 600 preview-weather.svg -o preview-weather.png
```
