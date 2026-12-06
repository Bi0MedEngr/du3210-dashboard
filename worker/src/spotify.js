// Spotify: one linked account (the owner's), Authorization Code flow. The refresh token
// lives in KV; the device never sees Spotify credentials.
//   secrets: SPOTIFY_CLIENT_ID, SPOTIFY_CLIENT_SECRET
//   /spotify/login     start linking (only while nothing is linked, or with ?key=DASH_KEY)
//   /spotify/callback  Spotify redirects here; stores the refresh token
//   /spotify/act?do=toggle|play|pause|next|prev
const API = "https://api.spotify.com/v1";
const SCOPES = "user-read-currently-playing user-read-playback-state user-modify-playback-state";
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

export async function spotifyRoute(url, env, keyOk) {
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
    const call = (method, path) => fetch(`${API}${path}`, { method, headers: { authorization: `Bearer ${tok}` } });
    if (act === "toggle") {
      const s = await call("GET", "/me/player");
      act = s.status === 200 && (await s.json()).is_playing ? "pause" : "play";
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

// Display model for the Music page: {linked, playing, track, artist, album, art, progress, duration, device} or null.
export async function nowPlaying(env) {
  if (!configured(env)) return { linked: false, setup: true };
  const tok = await accessToken(env);
  if (!tok) return { linked: false };
  const r = await fetch(`${API}/me/player?additional_types=episode`, { headers: { authorization: `Bearer ${tok}` } });
  if (r.status === 204) return { linked: true, playing: false, idle: true };
  if (!r.ok) return { linked: true, error: r.status };
  const s = await r.json(), it = s.item || {};
  const imgs = (it.album && it.album.images) || (it.images) || [];
  const art = imgs.find((i) => i.width && i.width <= 320) || imgs[imgs.length - 1] || imgs[0];
  return {
    linked: true, playing: !!s.is_playing, idle: !it.name,
    track: it.name || "", artist: (it.artists || []).map((a) => a.name).join(", ") || (it.show && it.show.name) || "",
    album: (it.album && it.album.name) || "", artUrl: art ? art.url : null,
    progress: s.progress_ms || 0, duration: it.duration_ms || 0,
    device: s.device ? s.device.name : "", shuffle: !!s.shuffle_state,
  };
}
