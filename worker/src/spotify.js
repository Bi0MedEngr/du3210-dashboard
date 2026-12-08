// Spotify: one linked account (the owner's), Authorization Code flow. The refresh token
// lives in KV; the device never sees Spotify credentials.
//   secrets: SPOTIFY_CLIENT_ID, SPOTIFY_CLIENT_SECRET
//   /spotify/login     start linking (only while nothing is linked, or with ?key=DASH_KEY)
//   /spotify/callback  Spotify redirects here; stores the refresh token
//   /spotify/act?do=toggle|play|pause|next|prev|shuffle|repeat, do=seek&ms=N, do=pick&pl=PLAYLIST&i=N (play track N of a playlist),
//     or do=startpl&v=VERSION&i=N (open row N of the playlists list in the track list, see
//     playlistRows: it only browses; nothing plays until a track is picked)
const API = "https://api.spotify.com/v1";
const SCOPES = "user-read-currently-playing user-read-playback-state user-modify-playback-state playlist-read-private playlist-read-collaborative user-read-recently-played";
const K_REFRESH = "spotify:refresh", K_ACCESS = "spotify:access", K_STATE = "spotify:state:";

const redirectUri = (url) => `${url.origin.replace(/^http:/, "https:")}/spotify/callback`;
const configured = (env) => env.SPOTIFY_CLIENT_ID && env.SPOTIFY_CLIENT_SECRET && env.DASH_KV;
const basic = (env) => `Basic ${btoa(`${env.SPOTIFY_CLIENT_ID}:${env.SPOTIFY_CLIENT_SECRET}`)}`;
const page = (title, body, status = 200) => new Response(
  `<!doctype html><meta name="viewport" content="width=device-width"><title>${title}</title>` +
  `<body style="font:18px system-ui;background:#0b1120;color:#f2f6ff;padding:2em;max-width:36em"><h2>${title}</h2>${body}</body>`,
  { status, headers: { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" } });

async function tokenRequest(env, params) {
  const r = await fetch("https://accounts.spotify.com/api/token", {
    method: "POST",
    headers: { authorization: basic(env), "content-type": "application/x-www-form-urlencoded" },
    body: new URLSearchParams(params),
  });
  return r.ok ? r.json() : null;
}

async function accessToken(env) {
  const cached = await env.DASH_KV.get(K_ACCESS);
  if (cached) return cached;
  const refresh = await env.DASH_KV.get(K_REFRESH);
  if (!refresh) return null;
  const t = await tokenRequest(env, { grant_type: "refresh_token", refresh_token: refresh });
  if (!t || !t.access_token) return null;
  if (t.refresh_token && t.refresh_token !== refresh) await env.DASH_KV.put(K_REFRESH, t.refresh_token);
  await env.DASH_KV.put(K_ACCESS, t.access_token, { expirationTtl: Math.max(60, (t.expires_in || 3600) - 120) });
  return t.access_token;
}

// ---- the remembered player. Spotify forgets a paused session after a while (/me/player then
// answers 204), so the last state seen is kept (isolate + KV) and shown paused, and "play"
// resumes it at the same spot on the same device.
const K_LAST = "spotify:last";
const LAST = { key: "", val: null };
function trimState(s) {
  const it = s.item;
  return {
    at: Date.now(), is_playing: !!s.is_playing, progress_ms: s.progress_ms || 0,
    shuffle_state: !!s.shuffle_state, repeat_state: s.repeat_state || "off",
    device: s.device ? { id: s.device.id, name: s.device.name } : null,
    context: s.context ? { type: s.context.type, uri: s.context.uri } : null,
    item: {
      uri: it.uri, name: it.name, duration_ms: it.duration_ms || 0, type: it.type,
      linked_from: it.linked_from ? { uri: it.linked_from.uri } : undefined,
      artists: (it.artists || []).map((a) => ({ name: a.name })),
      album: it.album ? { name: it.album.name, images: it.album.images || [] } : undefined,
      images: it.images, show: it.show ? { name: it.show.name } : undefined,
    },
  };
}
async function remember(env, s) {
  const it = s && s.item;
  if (!it || !it.uri) return;
  // Once per track and play state; while paused also per position (a seek while paused).
  const key = `${it.uri}|${s.is_playing ? 1 : `0|${Math.round((s.progress_ms || 0) / 2000)}`}`;
  if (LAST.key === key) return;
  LAST.key = key, LAST.val = trimState(s);
  await env.DASH_KV.put(K_LAST, JSON.stringify(LAST.val), { expirationTtl: 7 * 86400 }).catch(() => {});
}
// The remembered state, paused, or {} when there is none.
async function lastState(env) {
  const kv = await env.DASH_KV.get(K_LAST, "json").catch(() => null);
  const v = [kv, LAST.val].filter(Boolean).sort((a, b) => b.at - a.at)[0];
  return v ? { ...v, is_playing: false, remembered: true } : {};
}
// The live player answer (200 JSON), remembered; else the remembered one.
async function livePlayer(env, r) {
  if (r.status === 200) {
    const s = await r.json();
    if (s && s.item) return remember(env, s).then(() => s);
  } else if (r.status !== 204) {
    return null;
  }
  return lastState(env);
}

// Start playback; with no active device Spotify answers 404, so then ask for one: the
// remembered device if it's still around, else any available one.
async function play(env, call, body) {
  const r = await call("PUT", "/me/player/play", body);
  if (r.status !== 404) return r;
  const d = await call("GET", "/me/player/devices"), list = d.ok ? (await d.json()).devices || [] : [];
  const last = await lastState(env), want = last.device && last.device.id;
  const dev = list.find((x) => x.id === want) || list.find((x) => x.is_active) || list[0];
  return dev ? call("PUT", `/me/player/play?device_id=${encodeURIComponent(dev.id)}`, body) : r;
}
async function resume(env, call) {
  const v = await lastState(env), it = v.item;
  if (!it) return play(env, call);
  const pos = Math.max(0, Math.min(v.progress_ms || 0, (it.duration_ms || 1) - 1000));
  const ctxUri = v.context && /^spotify:(playlist|album|artist|show):/.test(v.context.uri || "") ? v.context.uri : null;
  let r = ctxUri ? await play(env, call, { context_uri: ctxUri, offset: { uri: it.uri }, position_ms: pos }) : null;
  if (!r || !r.ok) r = await play(env, call, { uris: [it.uri], position_ms: pos });
  return r;
}

// ---- browsing: a playlist picked from "Your playlists" fills the track list without playing.
// It holds until a track is picked, the player moves to another context, or 15 minutes pass.
// KV plus the isolate's copy, whichever is newer ({id: null} records a clear).
const K_BROWSE = "spotify:browse", BROWSE_MS = 15 * 60000;
let BROWSE = null;
async function setBrowse(env, b) {
  BROWSE = { ...(b || { id: null }), at: Date.now() };
  await env.DASH_KV.put(K_BROWSE, JSON.stringify(BROWSE), { expirationTtl: 3600 }).catch(() => {});
}
async function browseId(env, s) {
  const kv = await env.DASH_KV.get(K_BROWSE, "json").catch(() => null);
  const b = [kv, BROWSE].filter(Boolean).sort((x, y) => y.at - x.at)[0];
  if (!b || !b.id || Date.now() - b.at > BROWSE_MS || !PLAYLIST_ID.test(b.id)) return null;
  const now = contextPlaylist(s);
  return now === b.id || now !== b.ctx ? null : b.id;
}

export async function spotifyRoute(url, env, keyOk, ctx) {
  const p = url.pathname;
  if (p === "/spotify/act" && env.DASH_KEY && !keyOk) return new Response("unauthorized\n", { status: 401 });
  if (!configured(env)) return page("Spotify isn't set up", "<p>Add the SPOTIFY_CLIENT_ID and SPOTIFY_CLIENT_SECRET Worker secrets first.</p>", 503);
  if (p === "/spotify/login") {
    const linked = await env.DASH_KV.get(K_REFRESH);
    if (linked && !(env.DASH_KEY && keyOk)) return page("Already linked", "<p>A Spotify account is already linked. To link another, add <code>?key=</code> with the dashboard key.</p>", 403);
    const state = crypto.randomUUID();
    await env.DASH_KV.put(K_STATE + state, "1", { expirationTtl: 600 });
    const q = new URLSearchParams({ response_type: "code", client_id: env.SPOTIFY_CLIENT_ID, scope: SCOPES, redirect_uri: redirectUri(url), state });
    return Response.redirect(`https://accounts.spotify.com/authorize?${q}`, 302);
  }
  if (p === "/spotify/callback") {
    const state = url.searchParams.get("state") || "", code = url.searchParams.get("code");
    if (!code || !(await env.DASH_KV.get(K_STATE + state))) return page("Link failed", `<p>${url.searchParams.get("error") ? "Spotify said: " + url.searchParams.get("error").replace(/[<>&]/g, "") : "This link expired; start again from /spotify/login."}</p>`, 400);
    await env.DASH_KV.delete(K_STATE + state);
    const t = await tokenRequest(env, { grant_type: "authorization_code", code, redirect_uri: redirectUri(url) });
    if (!t || !t.refresh_token) return page("Link failed", "<p>Spotify didn't return a token. Check the client ID/secret and the redirect URI.</p>", 502);
    await env.DASH_KV.put(K_REFRESH, t.refresh_token);
    await env.DASH_KV.put(K_ACCESS, t.access_token, { expirationTtl: Math.max(60, (t.expires_in || 3600) - 120) });
    return page("Spotify linked", "<p>Done. The mirror's Music page will show what's playing.</p>");
  }
  if (p === "/spotify/act") {
    const tok = await accessToken(env);
    if (!tok) return new Response("not linked\n", { status: 409 });
    let act = url.searchParams.get("do");
    const call = (method, path, body) => fetch(`${API}${path}`, {
      method, headers: { authorization: `Bearer ${tok}`, ...(body ? { "content-type": "application/json" } : {}) },
      body: body ? JSON.stringify(body) : undefined,
    });
    if (act === "pick") {
      await setBrowse(env, null);
      const pl = url.searchParams.get("pl") || "", i = Number(url.searchParams.get("i"));
      if (!PLAYLIST_ID.test(pl) || !Number.isInteger(i) || i < 0 || i > 9999) return new Response("bad pick\n", { status: 400 });
      // By track, not position: Spotify skips unplayable entries, so a position can land further down.
      const tracks = await listTracks(env, pl).catch(() => null), t = tracks && tracks[i];
      if (t && !t.ok) return new Response("unplayable\n", { status: 409 });
      const ctx = `spotify:playlist:${pl}`;
      let r = await play(env, call, { context_uri: ctx, offset: t ? { uri: t.alt || t.uri } : { position: i } });
      if (!r.ok && t) r = await play(env, call, { context_uri: ctx, offset: { position: i } });
      return new Response(`pick ${r.status}\n`, { status: r.ok ? 200 : 502 });
    }
    if (act === "startpl") {
      const rows = await playlistRows(env, ctx), i = Number(url.searchParams.get("i"));
      const row = rows && rows.version === url.searchParams.get("v") && rows.rows[i];
      if (!row) return new Response("stale list\n", { status: 409 });
      const st = await playerState(env).catch(() => null);
      await setBrowse(env, { id: row.id, ctx: contextPlaylist(st) });
      return new Response(`browse ${row.id}\n`);
    }
    let live = null;  // the player, when this action needs it
    if (act === "toggle" || act === "play") {
      const s = await call("GET", "/me/player");
      live = s.status === 200 ? await s.json() : {};
      if (act === "toggle") act = live.is_playing ? "pause" : "play";
    }
    if (act === "play" && !(live && live.item)) {  // nothing active: resume the remembered track where it stopped
      const r = await resume(env, call);
      return new Response(`resume ${r.status}\n`, { status: r.ok ? 200 : 502 });
    }
    if (act === "seek") {  // scrubbing on the device: position in ms
      const ms = Number(url.searchParams.get("ms"));
      if (!Number.isInteger(ms) || ms < 0 || ms > 6 * 3600000) return new Response("bad seek\n", { status: 400 });
      const r = await call("PUT", `/me/player/seek?position_ms=${ms}`);
      return new Response(`seek ${ms} ${r.status}\n`, { status: r.ok ? 200 : 502 });
    }
    if (act === "shuffle" || act === "repeat") {  // flip shuffle; repeat cycles off -> context -> track
      const g = await call("GET", "/me/player"), s = g.status === 200 ? await g.json() : {};
      const next = act === "shuffle" ? String(!s.shuffle_state)
        : ({ off: "context", context: "track", track: "off" })[s.repeat_state || "off"] || "off";
      const r = await call("PUT", `/me/player/${act}?state=${next}`);
      return new Response(`${act} ${next} ${r.status}\n`, { status: r.ok ? 200 : 502 });
    }
    const r = act === "play" ? await call("PUT", "/me/player/play")
      : act === "pause" ? await call("PUT", "/me/player/pause")
      : act === "next" ? await call("POST", "/me/player/next")
      : act === "prev" ? await call("POST", "/me/player/previous") : null;
    if (!r) return new Response("bad action\n", { status: 400 });
    return new Response(`${act} ${r.status}\n`, { status: r.ok ? 200 : 502 });
  }
  return new Response("not found\n", { status: 404 });
}

// ---- playlist (the Music page's scrolling list)
// Since Spotify's Feb 2026 Web API changes, playlist tracks come from /playlists/{id}/items
// (each entry's track is under "item"; /tracks answers 403), and only for playlists the
// linked user owns or collaborates on.
const PLAYLIST_ID = /^[A-Za-z0-9]{10,40}$/;
const MAX_TRACKS = 1000;
const META = new Map();   // id -> {at, meta}: name/snapshot, rechecked every 60 s
const TRACKS = new Map(); // id|snapshot -> [{uri, alt, name, artist, dur}]

async function playlistMeta(tok, id) {
  const hit = META.get(id);
  if (hit && Date.now() - hit.at < 60000) return hit.meta;
  const r = await fetch(`${API}/playlists/${id}?fields=name,snapshot_id,items(total)`, { headers: { authorization: `Bearer ${tok}` } });
  if (!r.ok) return null;
  const j = await r.json();
  const meta = { id, name: j.name || "Playlist", snap: j.snapshot_id || "", total: (j.items && j.items.total) || 0 };
  if (META.size > 20) META.clear();
  META.set(id, { at: Date.now(), meta });
  return meta;
}

// Cached per snapshot (a playlist edit makes a new one): isolate memory, then KV.
async function playlistTracks(env, tok, meta) {
  const key = `${meta.id}|${meta.snap}`, kvKey = `spotify:pl3:${meta.id}:${meta.snap}`;
  if (TRACKS.has(key)) return TRACKS.get(key);
  const stored = await env.DASH_KV.get(kvKey, "json").catch(() => null);
  if (Array.isArray(stored)) return TRACKS.set(key, stored), stored;
  const fields = "next,items(is_local,item(uri,linked_from(uri),is_playable,name,duration_ms,artists(name),show(name)))";
  const out = [];
  for (let off = 0; off < Math.min(meta.total, MAX_TRACKS); off += 100) {
    const r = await fetch(`${API}/playlists/${meta.id}/items?market=from_token&limit=100&offset=${off}&fields=${encodeURIComponent(fields)}`, { headers: { authorization: `Bearer ${tok}` } });
    if (!r.ok) return null;
    const j = await r.json();
    for (const e of j.items || []) {
      const it = e.item || {};  // null for removed tracks; keep the slot so positions line up
      out.push({ ok: !!it.uri && it.is_playable !== false && !e.is_local, uri: (it.linked_from && it.linked_from.uri) || it.uri || "", alt: it.uri || "", name: it.name || "Unavailable", artist: (it.artists || []).map((a) => a.name).join(", ") || (it.show && it.show.name) || "", dur: it.duration_ms || 0 });
    }
    if (!j.next) break;
  }
  if (TRACKS.size > 4) TRACKS.clear();
  TRACKS.set(key, out);
  await env.DASH_KV.put(kvKey, JSON.stringify(out), { expirationTtl: 14 * 86400 }).catch(() => {});
  return out;
}

const contextPlaylist = (s) => {
  const m = s && s.context && s.context.type === "playlist" && /^spotify:playlist:([A-Za-z0-9]+)$/.exec(s.context.uri || "");
  return m && PLAYLIST_ID.test(m[1]) ? m[1] : null;
};

// The list for /music/list.txt: {id, name, snap, tracks, cur} for the playlist that is playing,
// {none: reason} otherwise, or null when Spotify can't be asked.
// The player's state, once per /music/list.txt: the parsed /me/player answer, {} when
// nothing is playing (204), or null when Spotify can't be asked.
// market=from_token: Spotify may play a relinked copy of a track (another URI); with a
// market both answers carry the original in linked_from, so either URI can match.
export async function playerState(env) {
  if (!configured(env)) return null;
  const tok = await accessToken(env);
  if (!tok) return null;
  const r = await fetch(`${API}/me/player?market=from_token`, { headers: { authorization: `Bearer ${tok}` } });
  return livePlayer(env, r);
}

// "np ID PLAYING PROGRESS_MS DURATION_MS" for the device's progress bar and clock.
export function npLine(s) {
  const it = s && s.item;
  if (!it) return "np - 0 0 0";
  // The shuffle/repeat state rides on the id: the device redraws the page when the id changes.
  const id = (/[A-Za-z0-9]{10,40}$/.exec(it.uri || "") || ["-"])[0] + `.s${s.shuffle_state ? 1 : 0}${(s.repeat_state || "off")[0]}`;
  return `np ${id} ${s.is_playing ? 1 : 0} ${s.progress_ms || 0} ${it.duration_ms || 0}`;
}

export async function playingList(env, s) {
  if (!s) return null;
  const tok = await accessToken(env);
  if (!tok) return null;
  const browse = await browseId(env, s);
  if (!browse && !s.item && !s.context) return { none: "idle" };
  const id = browse || contextPlaylist(s);
  if (!id) return { none: "context" };
  const meta = await playlistMeta(tok, id);
  if (!meta) return { none: "private" };
  const tracks = await playlistTracks(env, tok, meta);
  if (!tracks) return { none: "private" };
  return { ...meta, tracks, cur: playingRow(tracks, s.item) };
}

// The row of the playing track. Spotify sometimes plays another copy of a song than the one in
// the playlist (a different URI, and no linked_from), so fall back to title + first artist,
// taking the closest length when the playlist has the song more than once.
const norm = (t) => String(t || "").toLowerCase().replace(/\s+-\s+.*$|\s*[([].*?[)\]]/g, "").replace(/[^a-z0-9]+/g, " ").trim();
function playingRow(tracks, it) {
  if (!it) return -1;
  const ids = [it.uri, it.linked_from && it.linked_from.uri].filter(Boolean);
  const exact = tracks.findIndex((t) => ids.includes(t.uri) || ids.includes(t.alt));
  if (exact >= 0) return exact;
  const name = norm(it.name), artist = norm(it.artists && it.artists[0] && it.artists[0].name);
  let best = -1;
  tracks.forEach((t, i) => {
    if (norm(t.name) !== name || norm(t.artist.split(", ")[0]) !== artist) return;
    if (best < 0 || Math.abs(t.dur - it.duration_ms) < Math.abs(tracks[best].dur - it.duration_ms)) best = i;
  });
  return best;
}

// Rows for one tile of the list (the device asks for tiles as it scrolls).
export async function listTracks(env, id) {
  if (!configured(env) || !PLAYLIST_ID.test(id)) return null;
  const tok = await accessToken(env);
  const meta = tok && (await playlistMeta(tok, id));
  return meta ? playlistTracks(env, tok, meta) : null;
}

// ---- playlists (the list's other mode): recently played playlists first, then the library
// {version, rows: [{id, name, sub, recent}]} or null (not linked / missing scopes).
// Building it takes several Spotify calls, so it is kept in KV and served at once; a copy
// older than 2 minutes is rebuilt in the background (ctx.waitUntil).
const K_ROWS = "spotify:rows";
const ROWS = { at: 0, val: null };
export async function playlistRows(env, ctx) {
  if (ROWS.val && Date.now() - ROWS.at < 30000) return ROWS.val;
  const kv = await env.DASH_KV.get(K_ROWS, "json").catch(() => null);
  if (kv && kv.val) {
    ROWS.val = kv.val, ROWS.at = Date.now();
    if (Date.now() - kv.at > 120000 && ctx) ctx.waitUntil(buildRows(env).catch(() => null));
    return kv.val;
  }
  return buildRows(env);
}

async function buildRows(env) {
  if (!configured(env)) return null;
  const tok = await accessToken(env);
  if (!tok) return null;
  const get = async (path) => {
    const r = await fetch(`${API}${path}`, { headers: { authorization: `Bearer ${tok}` } });
    return r.ok ? r.json() : null;
  };
  const page = (off) => get(`/me/playlists?limit=50&offset=${off}`);
  const [first, played] = await Promise.all([page(0), get("/me/player/recently-played?limit=50")]);
  if (!first) return null;  // most likely the login predates the playlist scopes
  const rest = [];
  for (let off = 50; off < Math.min(first.total || 0, 300); off += 50) rest.push(page(off));
  const lib = [];
  for (const j of [first, ...(await Promise.all(rest))]) {
    for (const p of (j && j.items) || []) {
      if (!p || !PLAYLIST_ID.test(p.id || "")) continue;
      const n = (p.items && p.items.total) ?? (p.tracks && p.tracks.total);
      const owner = p.owner && (p.owner.display_name || p.owner.id);
      lib.push({ id: p.id, name: p.name || "Playlist", sub: [n != null ? `${n} track${n === 1 ? "" : "s"}` : "", owner].filter(Boolean).join(" · ") });
    }
  }
  const ids = [];
  for (const it of (played && played.items) || []) {
    const id = contextPlaylist(it);
    if (id && !ids.includes(id) && ids.length < 4) ids.push(id);
  }
  const recent = (await Promise.all(ids.map(async (id) => {
    const known = lib.find((p) => p.id === id);
    const meta = known || (await get(`/playlists/${id}?fields=name,owner(display_name,id)`).catch(() => null));
    return meta && { id, name: meta.name || "Playlist", sub: `Played recently · ${known ? known.sub : (meta.owner && (meta.owner.display_name || meta.owner.id)) || ""}`, recent: true };
  }))).filter(Boolean);
  const rows = [...recent, ...lib];
  let h = 0;
  for (const c of rows.map((r) => r.id).join(",")) h = (h * 31 + c.charCodeAt(0)) >>> 0;
  const val = { version: h.toString(36), rows };
  ROWS.val = val, ROWS.at = Date.now();
  await env.DASH_KV.put(K_ROWS, JSON.stringify({ at: Date.now(), val })).catch(() => {});
  return val;
}

// The playlists list plus the playing playlist's row, for /music/list.txt?mode=playlists.
export async function playlistsList(env, ctx, s) {
  const pl = await playlistRows(env, ctx);
  if (!pl) return null;
  const id = contextPlaylist(s);
  return { ...pl, cur: id ? pl.rows.findIndex((x) => x.id === id) : -1 };
}

// Display model for the Music page: {linked, playing, track, artist, album, art, progress, duration, device} or null.
export async function nowPlaying(env) {
  if (!configured(env)) return { linked: false, setup: true };
  const tok = await accessToken(env);
  if (!tok) return { linked: false };
  const r = await fetch(`${API}/me/player?additional_types=episode`, { headers: { authorization: `Bearer ${tok}` } });
  const s = await livePlayer(env, r);
  if (!s) return { linked: true, error: r.status };
  const it = s.item || {}, browse = await browseId(env, s), plId = browse || contextPlaylist(s);
  const imgs = (it.album && it.album.images) || (it.images) || [];
  const art = imgs.find((i) => i.width && i.width <= 320) || imgs[imgs.length - 1] || imgs[0];
  return {
    linked: true, playing: !!s.is_playing, idle: !it.name,
    track: it.name || "", artist: (it.artists || []).map((a) => a.name).join(", ") || (it.show && it.show.name) || "",
    album: (it.album && it.album.name) || "", artUrl: art ? art.url : null,
    progress: s.progress_ms || 0, duration: it.duration_ms || 0,
    device: s.device ? s.device.name : "", shuffle: !!s.shuffle_state, repeat: s.repeat_state || "off",
    playlist: plId ? (await playlistMeta(tok, plId).catch(() => null)) || { none: "private" } : null,
  };
}
