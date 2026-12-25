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
- **`lcars.mjs`**, **`tron.mjs`**, **`pipboy.mjs`**, **`winamp.mjs`**, **`win31.mjs`**, **`cyber.mjs`** — the looks
  (see Settings page): palette, frame and page layouts. `lookkit.mjs` holds what they share.
- **`raster.mjs`** — what two looks do to a finished page: Windows 3.1 comes down to sixteen colors and big pixels,
  Cyberpunk glows. `icons93.mjs` and `win93.mjs` are the pixel icons and letter widths for the first.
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

### On a phone or tablet

The helper also serves the buttons at `http://MAC:8765/pad` (`launchpad/pad.html`, works on
Chrome 53 and later). Each device has its own key and button set in
`~/.config/du3210-launchpad/pads.json` (format in `launchpad.py`); a pad's key runs only its
own buttons. `launchpad/android/` is a small kiosk app for it (Android 7+, `build.sh`, no
Gradle): full screen, awake while plugged in, reopens after a restart, and finds the Mac by
a UDP broadcast that the Mac answers with a signed reply. Set it up by pushing
`{"pad": "NAME", "key": "KEY"}` to `Android/data/com.bi0medengr.launchpad/files/pad.json`.

## Settings page

**Look**: Standard, or **LCARS**, a tribute to the computer screens of *Star Trek: The Next
Generation*, **TRON**, a nod to *Legacy* and *Ares*, **Pip-Boy** (*Fallout*), **Winamp**, **Windows 3.1**
for Workgroups, or **Cyberpunk**. All are fan-made and drawn from scratch, no studio or company artwork; the
letters are Antonio, Oxanium, Dash Terminal (from Share Tech Mono), Jersey 10, Dash93 (from Liberation) and
Rajdhani, all OFL. Each card shows a small picture of the Weather page in that look (`tools/look_pictures.mjs`). **Font**: 13 fonts for
the Standard look, in a list that scrolls with a finger; picking one goes back to Standard.

- The mirror keeps `skin=` and `font=` and sends both; a skin counts unless a font was picked after it.
- The mirror draws the list itself from `/fonts.png` (every row twice, plain and picked); the box
  and the ids are the `! fonts` line of `/layout.txt?v=10`. Older clients get the old grid of fonts.
- A look is an entry in `FONTS` with a `skin`: a module with a `palette`, `note`, `render()` and
  `tabs()`. Pages it doesn't draw itself come out in its colors. Touch targets stay where they
  are in every look, except on this page's own cards, which share the height between the looks.
- The mirror's own drawing (Wi-Fi keyboard, Space scene, buttons) follows through the table in
  `client/skin.c`; `client/test/skin_test.c` checks that both sides agree.
- Windows 3.1 is drawn at half size without smoothing, in letters made of pixels (`tools/make_win93.py`), dithered to
  the sixteen VGA colors and doubled. It has its own radar map (`tools/radar_basemap.py`).
- Cyberpunk's glow is added on the mirror (`client/glow.c`; it asks for pages with `glow=1`), so the pages stay small.
  The same light is in `raster.mjs` for browsers. Pictures that must not shine are marked in the page and listed in
  the PNG's `raw` text chunk.
- Music has a visualizer in four of the looks (`client/viz.c`). It is made up from the song and its position; it
  can't hear the music. A tap changes its style.

Also screen brightness (Night, Dim, Medium, Bright, Full). Both are stored on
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
