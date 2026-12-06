#!/usr/bin/env python3
"""DU3210 launch pad helper: runs the Launch page's buttons on this Mac.

The mirror sends GET /run?id=BUTTON&key=DASH_KEY straight to this helper over the home
network; only buttons defined in the config file can run. Every minute (and when the config
changes) the helper tells the Worker its address and button list, so the Worker can draw the
Launch page and tell the mirror where to send taps.

Config: ~/.config/du3210-launchpad/buttons.json (see buttons.example.json), with
  "worker": "https://du3210-dashboard.<you>.workers.dev",
  "key_file": path to a file holding DASH_KEY,
  "port": 8765,
  "host": the computer name of the Mac that runs the pad (others stay on standby, so one
          shared file can sit on several Macs; leave it out to let this Mac run it),
  "buttons": [{"id", "label", "icon", "type", "value", optional "color": "#rrggbb"}] (up to 40)
Types: open (app name, path or URL), shortcut (a Shortcuts name), shell (a /bin/zsh -lc
command), applescript (source), keys (e.g. "cmd+shift+m"; needs Accessibility permission).

Logos: each button shows a real logo when one can be found ("logo" overrides: an app name,
a path, a page or image URL, or "none"; "logo_pad": true insets a transparent logo on white): an app's or file's own icon from macOS, or a website's
apple-touch-icon / favicon. They are uploaded to the Worker once (by hash).

Standard library only.
"""
import hashlib
import hmac
import html.parser
import json
import os
import re
import socket
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

CONFIG = os.path.expanduser(os.environ.get("LAUNCHPAD_CONFIG", "~/.config/du3210-launchpad/buttons.json"))
TYPES = {"open", "shortcut", "shell", "applescript", "keys"}
ID_RE = re.compile(r"^[a-z0-9_-]{1,24}$")


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


class State:
    def __init__(self):
        self.lock = threading.Lock()
        self.cfg, self.mtime, self.key = None, 0, ""

    def load(self):
        try:
            mt = os.path.getmtime(CONFIG)
        except OSError:
            return False
        if mt == self.mtime:
            return False
        with open(CONFIG) as f:
            cfg = json.load(f)
        buttons = []
        for b in cfg.get("buttons", []):
            if not ID_RE.match(str(b.get("id", ""))) or b.get("type") not in TYPES or not b.get("value"):
                log("config: skipping bad button", b.get("id"))
                continue
            buttons.append(b)
        cfg["buttons"] = buttons[:40]  # the Launch page is 10 x 4
        with open(os.path.expanduser(cfg["key_file"])) as f:
            key = f.read().strip()
        with self.lock:
            self.cfg, self.mtime, self.key = cfg, mt, key
        log(f"config: {len(buttons)} buttons")
        return True


ST = State()


def keystroke_script(combo):
    """'cmd+shift+m' -> AppleScript for System Events."""
    mods = {"cmd": "command down", "command": "command down", "shift": "shift down", "opt": "option down",
            "option": "option down", "alt": "option down", "ctrl": "control down", "control": "control down"}
    codes = {"space": 49, "return": 36, "enter": 36, "tab": 48, "esc": 53, "escape": 53, "delete": 51,
             "left": 123, "right": 124, "down": 125, "up": 126, **{f"f{i}": c for i, c in
             zip(range(1, 13), [122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 103, 111])}}
    parts = [p.strip().lower() for p in combo.split("+") if p.strip()]
    key, using = parts[-1], [mods[p] for p in parts[:-1] if p in mods]
    u = f" using {{{', '.join(using)}}}" if using else ""
    if key in codes:
        return f'tell application "System Events" to key code {codes[key]}{u}'
    return f'tell application "System Events" to keystroke {json.dumps(key)}{u}'


def run(b):
    t, v = b["type"], b["value"]
    if t == "open":
        cmd = ["open", v] if re.match(r"^[a-z]+://", v) or v.startswith(("/", "~")) else ["open", "-a", v]
        cmd = [os.path.expanduser(c) for c in cmd]
    elif t == "shortcut":
        cmd = ["shortcuts", "run", v]
    elif t == "shell":
        cmd = ["/bin/zsh", "-lc", v]
    elif t == "applescript":
        cmd = ["osascript", "-e", v]
    else:
        cmd = ["osascript", "-e", keystroke_script(v)]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=b.get("timeout", 30))
    if p.returncode:
        log(f"run {b['id']}: exit {p.returncode}: {(p.stderr or p.stdout).strip()[:200]}")
    return p.returncode == 0


def move_button(bid, to):
    """Move button bid to index to in the config file (the shared one, through its symlink)."""
    if not ID_RE.match(bid) or not to.isdigit():
        return 400, "bad move"
    path = os.path.realpath(CONFIG)
    with ST.lock:
        with open(path) as f:
            cfg = json.load(f)
        ids = [b.get("id") for b in cfg.get("buttons", [])]
        if bid not in ids:
            return 404, "no such button"
        b = cfg["buttons"].pop(ids.index(bid))
        cfg["buttons"].insert(min(int(to), len(cfg["buttons"])), b)
        tmp = path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(cfg, f, indent=2, ensure_ascii=False)
            f.write("\n")
        os.replace(tmp, path)
    log(f"moved {bid} to {to}")
    return 200, "ok"  # the register loop sees the new file within 2 s and re-registers


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, code, text):
        body = (text + "\n").encode()
        self.send_response(code)
        self.send_header("content-type", "text/plain")
        self.send_header("content-length", str(len(body)))
        self.send_header("connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        q = urllib.parse.parse_qs(u.query)
        with ST.lock:
            cfg, key = ST.cfg, ST.key
        if not cfg or not key or not hmac.compare_digest(q.get("key", [""])[0], key):
            return self.reply(401, "unauthorized")
        if u.path == "/ping":
            return self.reply(200, "ok")
        if u.path == "/move":  # rearranging on the mirror: put button ID at position TO
            return self.reply(*move_button(q.get("id", [""])[0], q.get("to", [""])[0]))
        if u.path != "/run":
            return self.reply(404, "not found")
        bid = q.get("id", [""])[0]
        b = next((x for x in cfg["buttons"] if x["id"] == bid), None)
        if not b:
            return self.reply(404, "no such button")
        log(f"run {bid} ({b['type']}) from {self.client_address[0]}")
        result = {}

        def work():
            try:
                result["ok"] = run(b)
            except Exception as e:  # timeout, missing app...
                log(f"run {bid}: {e}")
                result["ok"] = False

        t = threading.Thread(target=work, daemon=True)
        t.start()
        t.join(3)  # long actions keep running; the tile shows "ran" once they started without error
        ok = result.get("ok", True)
        self.reply(200 if ok else 500, "ok" if ok else "failed")


def computer_name():
    try:
        return subprocess.run(["scutil", "--get", "ComputerName"], capture_output=True, text=True, timeout=5).stdout.strip() or socket.gethostname()
    except Exception:
        return socket.gethostname()


def is_host(cfg, name):
    want = str(cfg.get("host", "")).strip().lower()
    norm = lambda s: s.replace("\u2019", "'").lower()
    return not want or norm(want) == norm(name)


# ---- logos
LOGO_DIR = os.path.expanduser("~/Library/Application Support/du3210-launchpad/logos")
ICON_JS = """ObjC.import('AppKit');
function run(argv) {
  const img = $.NSWorkspace.sharedWorkspace.iconForFile(argv[0]);
  img.setSize($.NSMakeSize(256, 256));
  const rep = $.NSBitmapImageRep.imageRepWithData(img.TIFFRepresentation);
  rep.representationUsingTypeProperties($.NSBitmapImageFileTypePNG, $.NSDictionary.dictionary).writeToFileAtomically(argv[1], true);
}"""
APP_DIRS = ["/Applications", "/System/Applications", "/System/Applications/Utilities", os.path.expanduser("~/Applications"),
            "/Applications/Utilities", "/System/Library/CoreServices", "/System/Library/CoreServices/Applications"]
BROWSERS = {"google chrome", "safari", "firefox", "arc", "microsoft edge", "brave browser"}
UA = "Mozilla/5.0 (Macintosh) du3210-launchpad/1 (personal dashboard icon fetcher)"  # Wikimedia refuses bare browser UAs


def find_app(name):
    name = name if name.endswith(".app") else name + ".app"
    for d in APP_DIRS:
        if os.path.isdir(os.path.join(d, name)):
            return os.path.join(d, name)
    return None


def logo_source(b):
    """('file', path) or ('web', url) or None, from the button's "logo" or its action."""
    lg, t, v = b.get("logo"), b["type"], b["value"]
    if lg == "none":
        return None
    for x in ([lg] if lg else []) + ([v] if t == "open" else []):
        if re.match(r"^https?://", x):
            return ("web", x)
        p = os.path.expanduser(x)
        if x.startswith(("/", "~")) and os.path.exists(p):
            return ("file", p)
        if find_app(x):
            return ("file", find_app(x))
    if t in ("shell", "applescript"):
        # An app named in the command wins if this Mac has it, unless it is just the browser
        # that opens a URL ("open -a 'Google Chrome' https://..."): then the site's icon.
        url = re.search(r"https?://[^\s'\"]+", v)
        for m in re.finditer(r"""open -a (?:'([^']+)'|"([^"]+)"|(\S+))""" + r'|tell application "([^"]+)"', v):
            app = next(g for g in m.groups() if g)
            if app.lower() in BROWSERS and url:
                continue
            if find_app(app):
                return ("file", find_app(app))
        if url:
            return ("web", url.group(0))
    if t == "shortcut":
        return ("file", find_app("Shortcuts")) if find_app("Shortcuts") else None
    return None


class IconLinks(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.touch, self.icons = [], []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        rel, href = (a.get("rel") or "").lower(), a.get("href")
        if tag != "link" or not href:
            return
        if "apple-touch-icon" in rel:
            self.touch.append(href)
        elif "icon" in rel.split() and not href.endswith(".svg") and "svg" not in (a.get("type") or ""):
            self.icons.append(href)


def fetch(url, limit=2 << 20):
    req = urllib.request.Request(url, headers={"user-agent": UA})
    with urllib.request.urlopen(req, timeout=10) as r:
        return r.geturl(), r.headers.get("content-type", ""), r.read(limit)


def web_icon(url, out):
    """The site's apple-touch-icon, else its favicon, as a PNG at out. True on success."""
    host = urllib.parse.urlparse(url).hostname or ""
    pages = [url] + ([f"https://{'.'.join(host.split('.')[-2:])}"] if host.count(".") >= 2 else [])
    touch, icons = [], []  # every page's home-screen icons first (180 px), then favicons
    try:  # a direct link to an image is used as it is
        _, ctype, _ = fetch(url, 64)
        if ctype.startswith("image/"):
            touch.append(url)
            pages = []
    except Exception:
        pass
    for page in pages:
        try:
            final, ctype, body = fetch(page)
        except Exception:
            continue
        links = IconLinks()
        if "html" in ctype:
            links.feed(body.decode("utf-8", "replace"))
        base = urllib.parse.urljoin(final, "/")
        touch += [urllib.parse.urljoin(final, h) for h in links.touch] + [urllib.parse.urljoin(base, "apple-touch-icon.png")]
        icons += [urllib.parse.urljoin(final, h) for h in links.icons] + [urllib.parse.urljoin(base, "favicon.ico")]
    for href in dict.fromkeys(touch + icons):
        try:
            _, ct, data = fetch(href, 1 << 20)
        except Exception:
            continue
        if len(data) < 100 or ct.startswith("text/"):
            continue
        tmp = out + ".src"
        with open(tmp, "wb") as f:
            f.write(data)
        ok = subprocess.run(["sips", "-s", "format", "png", "-Z", "128", tmp, "--out", out], capture_output=True).returncode == 0
        os.unlink(tmp)
        if ok and os.path.getsize(out) > 100:
            return True
    return False


def file_icon(path, out):
    js = os.path.join(LOGO_DIR, "icon.js")
    if not os.path.exists(js):
        with open(js, "w") as f:
            f.write(ICON_JS)
    if subprocess.run(["osascript", "-l", "JavaScript", js, path, out], capture_output=True, timeout=20).returncode:
        return False
    return subprocess.run(["sips", "-Z", "128", out], capture_output=True).returncode == 0


LOGOS = {}  # button id -> {"src", "kind", "hash", "png"}


def update_logos(buttons):
    """Find each button's logo (cached by source in LOGO_DIR)."""
    os.makedirs(LOGO_DIR, exist_ok=True)
    for b in buttons:
        src = logo_source(b)
        if not src:
            LOGOS.pop(b["id"], None)
            continue
        key = hashlib.sha1(repr((src, bool(b.get("logo_pad")))).encode()).hexdigest()[:16]
        if LOGOS.get(b["id"], {}).get("src") == key:
            continue
        out = os.path.join(LOGO_DIR, key + ".png")
        if not os.path.exists(out):
            ok = (web_icon if src[0] == "web" else file_icon)(src[1], out)
            if not ok:
                log(f"logo {b['id']}: none found for {src[1]}")
                if os.path.exists(out):
                    os.unlink(out)
                LOGOS.pop(b["id"], None)
                continue
        with open(out, "rb") as f:
            png = f.read()
        kind = "pad" if b.get("logo_pad") else "web" if src[0] == "web" else "app" if src[1].endswith(".app") else "file"
        LOGOS[b["id"]] = {"src": key, "kind": kind, "hash": hashlib.sha1(png).hexdigest()[:12], "png": png}
        log(f"logo {b['id']}: {src[0]} {src[1]}")


def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))  # no packet is sent; picks the interface with the default route
        return s.getsockname()[0]
    finally:
        s.close()


def register_loop():
    last, name, standby = None, computer_name(), None
    while True:
        try:
            ST.load()
            with ST.lock:
                cfg, key = ST.cfg, ST.key
            if cfg and not is_host(cfg, name):
                if standby is not True:
                    log(f"standby: the pad runs on {cfg.get('host')!r}, this is {name!r}")
                standby, last = True, None
                cfg = None
            elif standby:
                log("this Mac runs the pad now")
                standby = False
            if cfg:
                update_logos(cfg["buttons"])
                body = {"name": cfg.get("name") or name, "ip": lan_ip(), "port": cfg.get("port", 8765),
                        "buttons": [{**{k: b.get(k, "") for k in ("id", "label", "icon", "color")},
                                     **({"logo": LOGOS[b["id"]]["hash"], "logo_kind": LOGOS[b["id"]]["kind"]} if b["id"] in LOGOS else {})}
                                    for b in cfg["buttons"]]}
                data = json.dumps(body).encode()
                req = urllib.request.Request(f"{cfg['worker'].rstrip('/')}/launch/register?key={urllib.parse.quote(key)}",
                                             data=data, headers={"content-type": "application/json", "user-agent": "du3210-launchpad/1"})
                reply = urllib.request.urlopen(req, timeout=15).read()
                try:
                    need = json.loads(reply).get("need", [])
                except ValueError:
                    need = []
                for bid in need:  # logos the Worker doesn't have yet
                    lg = LOGOS.get(bid)
                    if not lg:
                        continue
                    up = urllib.request.Request(f"{cfg['worker'].rstrip('/')}/launch/logo?id={bid}&h={lg['hash']}&kind={lg['kind']}&key={urllib.parse.quote(key)}",
                                                data=lg["png"], headers={"content-type": "image/png", "user-agent": "du3210-launchpad/1"})
                    urllib.request.urlopen(up, timeout=15).read()
                    log(f"uploaded logo {bid} ({len(lg['png'])} bytes)")
                if data != last:
                    log(f"registered {body['ip']}:{body['port']} with {len(body['buttons'])} buttons")
                    last = data
        except Exception as e:
            log("register:", e)
        for _ in range(60):  # pick up config edits within ~2 s
            time.sleep(2)
            try:
                if os.path.getmtime(CONFIG) != ST.mtime:
                    break
            except OSError:
                pass


def main():
    if not ST.load():
        sys.exit(f"no config at {CONFIG} (copy buttons.example.json there)")
    threading.Thread(target=register_loop, daemon=True).start()
    port = ST.cfg.get("port", 8765)
    log(f"listening on :{port}")
    ThreadingHTTPServer(("0.0.0.0", port), Handler).serve_forever()


if __name__ == "__main__":
    main()
