"""A real browser against the companion server (tests/companion/e2e.py, browser-nx.py): the page must come up styled and live.

Added after the first console test of v1 (2026-12-19): Chrome on a phone rendered the page's text with no style and nothing
live, because the browser's follow-up connections (the stylesheet, the script) never reached the server. A curl-like client
asks for one thing and never sees it; a browser opens a document, then several connections at once.
"""
import json
import pathlib
import shutil
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[2]


def available():
    return shutil.which("node") is not None and shutil.which("google-chrome") is not None


def browse(name, url, out_dir, seconds=9, extra=()):
    """Loads url in headless Chrome (a phone's size and user agent); returns tools/companion/browser-check.mjs's report or None."""
    out_dir = pathlib.Path(out_dir)
    r = subprocess.run(["node", str(ROOT / "tools/companion/browser-check.mjs"), url, "--seconds", str(seconds), "--shot",
                        str(out_dir / f"browser-{name}.png"), *extra], capture_output=True, text=True, timeout=180)
    try:
        report = json.loads(r.stdout)
    except ValueError:
        return {"error": (r.stdout + r.stderr)[:300]}
    (out_dir / f"browser-{name}.json").write_text(json.dumps(report, indent=1))
    return report


def judge(check, name, rep, scene_live=True):
    """check(name, ok, detail) for what a phone needs: the document whole, its stylesheet and script asked for and answered, the
    page's script run, and (scene_live) the page showing the game."""
    if rep is None or "error" in rep:
        check(f"{name}: the browser ran", False, str(rep))
        return
    by = {q["url"].split("?")[0]: q for q in rep["requests"]}
    ok = lambda q: q.get("status") == 200 and q.get("finished") and not q.get("failed")  # noqa: E731
    check(f"{name}: the document arrived whole", ok(by.get("/", {})), str(by.get("/")))
    check(f"{name}: the stylesheet was asked for, answered 200 and finished", ok(by.get("/app.css", {})), str(by.get("/app.css")))
    check(f"{name}: the script was asked for, answered 200 and finished", ok(by.get("/app.js", {})), str(by.get("/app.js")))
    check(f"{name}: the first paint's data was asked for and answered (/api/state or /api/events)",
          any(q["url"].startswith(("/api/state", "/api/events")) and q.get("status") == 200 for q in rep["requests"]))
    pg = rep["page"]
    check(f"{name}: the stylesheet applies and the script ran", pg.get("scriptRan") and pg.get("sheets", 0) >= 1 and (pg.get("sheetRules") or [0])[0] > 20, json.dumps(pg)[:300])
    if scene_live:
        check(f"{name}: the page shows the game, live", bool(pg.get("place")) and pg.get("place") != "Companion" and pg.get("link") == "Live", json.dumps(pg)[:300])
    bad = [q for q in rep["requests"] if q.get("failed")]
    check(f"{name}: no request failed and the console has no error", not bad and not rep["consoleErrors"], json.dumps(bad + rep["consoleErrors"])[:400])
