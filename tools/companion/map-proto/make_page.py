#!/usr/bin/env python3
"""PROTOTYPE: a self-contained page (the game's art inside: PRIVATE, never committed) made from a running server, to look at the
map's JavaScript in a real browser. usage: make_page.py PORT OUT_DIR"""
import base64
import http.client
import pathlib
import sys

port, out = int(sys.argv[1]), pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)


def get(path):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
    c.request("GET", path)
    b = c.getresponse().read()
    c.close()
    return b


region, snap = get("/api/region"), get("/api/state")
js = (pathlib.Path(__file__).parent / "map.js").read_text()
html = f"""<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>Hoenn</title><style>html,body{{margin:0;height:100%;background:#0b1620}}canvas{{width:100%;height:100%;display:block}}
#bar{{position:fixed;left:8px;top:8px;font:13px system-ui;color:#fff;background:#0009;padding:4px 8px;border-radius:8px}}</style>
<canvas id=c></canvas><div id=bar></div>
<script>{js}</script>
<script>
const region = decodeRegion(Uint8Array.from(atob("{base64.b64encode(region).decode()}"), c => c.charCodeAt(0)).buffer);
const snap = {snap.decode()};
const q = new URLSearchParams(location.search);
const view = mapView(document.getElementById('c'), region, snap);
document.getElementById('bar').textContent = ((snap.where||{{}}).map || '') + '  zoom ' + 'x';
setTimeout(() => {{
  if (q.get('me')) view.focus(snap.where.cell[0], snap.where.cell[1], +q.get('z') * (devicePixelRatio || 1));
  document.getElementById('bar').textContent = (snap.where.map || '') + '  ' + (view.state.z / (devicePixelRatio || 1)).toFixed(1) + 'x (CSS px per game px)';
}}, 400);
window.__view = view;
</script>"""
(out / "index.html").write_text(html)
print("wrote", out / "index.html", len(html), "bytes")
