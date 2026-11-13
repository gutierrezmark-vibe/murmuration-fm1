#!/usr/bin/env python3
"""Local web server for the FM-1 emulator (Joakim Eriksson's fm1-emu, prebuilt site in site/).

Standard library only; runs on macOS's built-in /usr/bin/python3 (3.9).

    python3 serve.py [--port 8642] [--open]

What it does on top of a plain static server:
  * listens on 127.0.0.1 only (nothing else on the network can reach it);
  * serves site/ at /, with the right types (.wasm, .js) and no caching (we rebuild often);
  * serves my-firmware/ at /my-firmware/ (our own .fwsc packages, input scripts, flash files);
  * adds every .fwsc in my-firmware/ to the top of the page's firmware list (firmwares.json),
    under an id that includes the file's fingerprint, e.g. "my-murmur-1a2b3c4d". The page keeps a
    package's bytes by id, so a rebuilt file gets a new id and is never played from a stale copy;
  * serves the project's ui/ at /ui/ and research/generative-lab/ at /research/generative-lab/, so the
    Murmuration page runs at /ui/mockup/index.html with its "Real firmware" toggle (same origin as the emulator);
  * /?fw=my-murmur (no fingerprint) redirects to the newest build of my-firmware/murmur.fwsc, so
    one bookmark always plays the latest build. Other parameters (&script=, &mhz=, &embed=1) are kept.
"""
import argparse
import hashlib
import http.server
import json
import os
import re
import sys
import threading
import time
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
SITE = os.path.join(HERE, "site")
MINE = os.path.join(HERE, "my-firmware")
MINE_URL = "/my-firmware/"
ROOT = os.path.dirname(HERE)
# Extra folders of the project, served at the same paths they have on disk, so the browser version of
# Murmuration (ui/mockup/index.html) and the engine it loads by relative path (../../research/generative-lab/)
# both work from this server. Same origin as the emulator, so the page can show it in an iframe.
MOUNTS = [
    ("/ui/", os.path.join(ROOT, "ui")),
    ("/research/generative-lab/", os.path.join(ROOT, "research", "generative-lab")),
    (MINE_URL, MINE),
]

TYPES = {
    ".wasm": "application/wasm",
    ".js": "text/javascript; charset=utf-8",
    ".mjs": "text/javascript; charset=utf-8",
    ".json": "application/json; charset=utf-8",
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".fwsc": "application/octet-stream",
    ".txt": "text/plain; charset=utf-8",
    ".png": "image/png",
    ".pdf": "application/pdf",
    ".svg": "image/svg+xml",
}


def slug(name):
    return re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") or "fw"


def my_packages():
    """[(base id, full id, file name, sha256)] for each .fwsc in my-firmware/, newest first."""
    out = []
    if not os.path.isdir(MINE):
        return out
    files = [f for f in os.listdir(MINE) if f.lower().endswith(".fwsc")]
    files.sort(key=lambda f: os.path.getmtime(os.path.join(MINE, f)), reverse=True)
    for f in files:
        with open(os.path.join(MINE, f), "rb") as fh:
            digest = hashlib.sha256(fh.read()).hexdigest()
        base = "my-" + slug(f[:-5])
        out.append((base, base + "-" + digest[:8], f, digest))
    return out


def catalog_bytes():
    with open(os.path.join(SITE, "firmwares.json"), "rb") as fh:
        cat = json.load(fh)
    mine = []
    for base, full, f, digest in my_packages():
        mtime = os.path.getmtime(os.path.join(MINE, f))
        stamp = time.strftime("%Y-%m-%d %H:%M", time.localtime(mtime))
        mine.append({
            "id": full,
            "name": "* " + f[:-5],
            "version": "(build " + digest[:8] + ")",
            "author": "our own build",
            "license": "ours",
            "about": "Our own build from my-firmware/" + f + ", saved " + stamp + ".",
            "repo": MINE_URL,
            "package": MINE_URL + urllib.parse.quote(f),
        })
    cat["firmwares"] = mine + cat["firmwares"]
    return json.dumps(cat).encode("utf-8")


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **TYPES)

    def __init__(self, *a, **kw):
        super().__init__(*a, directory=SITE, **kw)

    def log_message(self, fmt, *args):  # quieter: only errors
        if args and str(args[1])[:1] in "45":
            sys.stderr.write("%s\n" % (fmt % args))

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def translate_path(self, path):
        p = urllib.parse.urlsplit(path).path
        for url, folder in MOUNTS:
            if p.startswith(url):
                rel = urllib.parse.unquote(p[len(url):])
                base = os.path.realpath(folder)
                full = os.path.realpath(os.path.join(base, rel))
                if full == base or full.startswith(base + os.sep):   # never step outside the folder
                    if os.path.isdir(full) and os.path.isfile(os.path.join(full, "index.html")):
                        return os.path.join(full, "index.html")
                    return full
                return os.path.join(SITE, "__nope__")
        return super().translate_path(path)

    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        if u.path in ("/", "/index.html"):
            q = urllib.parse.parse_qsl(u.query, keep_blank_values=True)
            fw = dict(q).get("fw", "")
            for base, full, _f, _d in my_packages():
                if fw == base:
                    q = [(k, full if k == "fw" else v) for k, v in q]
                    self.send_response(302)
                    self.send_header("Location", "/?" + urllib.parse.urlencode(q))
                    self.end_headers()
                    return
        if u.path == "/firmwares.json":
            body = catalog_bytes()
            self.send_response(200)
            self.send_header("Content-Type", TYPES[".json"])
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if u.path == "/my-firmware/list.json":
            body = json.dumps([{"id": base, "build": full, "file": f, "sha256": d}
                               for base, full, f, d in my_packages()]).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", TYPES[".json"])
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", type=int, default=8642)
    ap.add_argument("--open", default=None, help="open this path in Safari once running, e.g. '/?fw=felucca'")
    args = ap.parse_args()
    os.makedirs(MINE, exist_ok=True)
    server = None
    for port in range(args.port, args.port + 20):
        try:
            server = http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
            break
        except OSError:
            continue
    if server is None:
        sys.exit("No free port between %d and %d" % (args.port, args.port + 19))
    url = "http://127.0.0.1:%d" % server.server_address[1]
    print("FM-1 emulator running at " + url, flush=True)
    print("Own firmware folder: " + MINE, flush=True)
    print("Murmuration browser version: " + url + "/ui/mockup/index.html", flush=True)
    if args.open is not None:
        target = url + args.open
        threading.Timer(0.5, lambda: os.system("open -a Safari '%s'" % target.replace("'", ""))).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
