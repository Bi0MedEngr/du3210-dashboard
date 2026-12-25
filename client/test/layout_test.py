#!/usr/bin/env python3
"""A stand-in Worker for layout_test.c: /set?tag=T&x=X&ok=0|1 moves the buttons."""
import http.server, io, sys, urllib.parse as U
from PIL import Image
b = io.BytesIO(); Image.new("RGB", (1600, 600), (20, 30, 40)).save(b, "PNG"); PNG = b.getvalue()
S = {"tag": "one", "x": "100", "ok": "1", "layouts": 0}
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        u = U.urlparse(self.path); q = dict(U.parse_qsl(u.query)); code, body, h = 200, b"ok", {}
        if u.path == "/set": S.update(q)
        elif u.path == "/count": body = str(S["layouts"]).encode()
        elif u.path == "/layout.txt":
            S["layouts"] += 1; code = 200 if S["ok"] == "1" else 503
            body = f"{S['x']} 0 50 50 game:one games\n0 0 10 10 weather\n".encode(); h["x-layout"] = S["tag"]
        else:
            tag = f'"{q["page"]}"'; h = {"etag": tag, "x-layout": S["tag"]}; body = PNG
            if self.headers.get("If-None-Match") == tag: code, body = 304, b""
        self.send_response(code)
        for k, v in h.items(): self.send_header(k, v)
        if code != 304: self.send_header("Content-Length", str(len(body)))
        self.end_headers(); self.wfile.write(body)
http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
