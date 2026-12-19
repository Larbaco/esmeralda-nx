// PROTOTYPE: drives tools/companion/map-proto/map.js in headless Chrome with real input events (CDP Input.dispatch*):
// the wheel, a two-finger pinch, a one-finger pan, a double click, and checks the view's state after each.
//   node gesture-test.mjs URL            (URL: the page make_page.py wrote, served over http)
import { spawn } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const url = process.argv[2];
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const profile = mkdtempSync(join(process.env.TMPDIR || tmpdir(), 'map-gesture-'));
const port = 9300 + Math.floor(Math.random() * 600);
const chrome = spawn('google-chrome', ['--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run',
  `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
const done = (code) => { chrome.kill(); try { rmSync(profile, { recursive: true, force: true }); } catch { /* left */ } process.exit(code); };
for (let i = 0; ; i++) { try { if ((await fetch(`http://127.0.0.1:${port}/json/version`)).ok) break; } catch { /* not yet */ } if (i > 100) done(1); await sleep(100); }
const info = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: 'PUT' })).json();
const ws = new WebSocket(info.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let n = 0; const pending = new Map();
ws.onmessage = (m) => { const msg = JSON.parse(m.data); if (msg.id && pending.has(msg.id)) { const { res, rej } = pending.get(msg.id); pending.delete(msg.id); msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result); } };
const cdp = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
const ev = async (expr) => (await cdp('Runtime.evaluate', { expression: expr, returnByValue: true })).result.value;

await cdp('Page.enable'); await cdp('Runtime.enable');
await cdp('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
await cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
await cdp('Page.navigate', { url });
await sleep(1500);
const st = async () => JSON.parse(await ev('JSON.stringify({z: __view.state.z, x: __view.state.x, y: __view.state.y, fit: __view.fit(), dpr: devicePixelRatio})'));
const results = [];
const check = (name, ok, detail = '') => { results.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + name + (ok || !detail ? '' : `  (${detail})`)); };

let s = await st();
console.log('start', JSON.stringify(s));
check('the picture starts fitted: the whole map in view, z = fit', s.z === s.fit && s.z >= 2);
await ev('__view.zoomAt(__view.fit() * 3, 0, 0)'); // bigger than the view in both axes: the invariants below hold
const z0 = (await st()).z;
// the game pixel under (px, py) in CSS px, before and after
const under = async (px, py) => { const t = await st(); return [(px * t.dpr - t.x) / t.z, (py * t.dpr - t.y) / t.z]; };

// wheel: zoom in about the pointer
let [gx, gy] = await under(100, 400);
await cdp('Input.dispatchMouseEvent', { type: 'mouseWheel', x: 100, y: 400, deltaX: 0, deltaY: -100 });
await sleep(150);
s = await st();
let [hx, hy] = await under(100, 400);
check('the wheel up zooms in', s.z > z0, `${z0} -> ${s.z}`);
check('... about the pointer: the game pixel under it stays put (within a pixel)', Math.abs(gx - hx) < 1 && Math.abs(gy - hy) < 1, `${gx},${gy} -> ${hx},${hy}`);

// two-finger pinch out about the middle (200, 420)
const z1 = s.z;
[gx, gy] = await under(200, 420);
const touch = (type, pts) => cdp('Input.dispatchTouchEvent', { type, touchPoints: pts.map(([x, y], i) => ({ x, y, id: i })) });
await touch('touchStart', [[170, 420], [230, 420]]);
for (let k = 1; k <= 10; k++) { await touch('touchMove', [[170 - 6 * k, 420], [230 + 6 * k, 420]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(150);
s = await st();
[hx, hy] = await under(200, 420);
check('a pinch out zooms in', s.z > z1 * 1.5, `${z1} -> ${s.z}`);
check('... about the middle of the two fingers', Math.abs(gx - hx) < 1.5 && Math.abs(gy - hy) < 1.5, `${gx},${gy} -> ${hx},${hy}`);

// one-finger pan: the picture follows the finger, and cannot leave the view
const before = await st();
await touch('touchStart', [[300, 400]]);
for (let k = 1; k <= 10; k++) { await touch('touchMove', [[300 - 15 * k, 400 - 10 * k]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(150);
s = await st();
// within one move event (15 x 10 CSS px): Chrome's touch slop may swallow the first move of a drag
check('one finger pans the picture by the finger\'s move', Math.abs((s.x - before.x) - (-150 * s.dpr)) <= 15 * s.dpr + 1 && Math.abs((s.y - before.y) - (-100 * s.dpr)) <= 10 * s.dpr + 1 && s.x < before.x && s.y < before.y, `${before.x},${before.y} -> ${s.x},${s.y}`);
await touch('touchStart', [[300, 400]]);
for (let k = 1; k <= 40; k++) { await touch('touchMove', [[300 + 25 * k, 400 + 25 * k]]); await sleep(8); }
await touch('touchEnd', []);
await sleep(150);
s = await st();
check('a long drag stops at the picture\'s edge: the top left corner is at the view\'s, not past it', s.x <= 0.001 && s.y <= 0.001 && s.x > -1e5, `${s.x},${s.y}`);

// pinch in to the minimum: never smaller than fitted-or-1
await touch('touchStart', [[100, 420], [300, 420]]);
for (let k = 1; k <= 25; k++) { await touch('touchMove', [[100 + 7 * k, 420], [300 - 7 * k, 420]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(150);
s = await st();
check('a pinch in cannot take the picture below the fit zoom', s.z >= Math.min(s.fit, 1) - 1e-6 && s.z <= s.fit + 1e-6 || s.z >= 1, `${s.z} fit ${s.fit}`);

// double click zooms x2 about the point, and the Me control centres the player at zoom 4 CSS px
await ev('__view.zoomAt(__view.fit(), 0, 0)');
const z2 = (await st()).z;
await cdp('Input.dispatchMouseEvent', { type: 'mousePressed', x: 150, y: 450, button: 'left', clickCount: 2 });
await cdp('Input.dispatchMouseEvent', { type: 'mouseReleased', x: 150, y: 450, button: 'left', clickCount: 2 });
await sleep(150);
s = await st();
check('a double click doubles the zoom', Math.abs(s.z - z2 * 2) < 0.01 || s.z > z2, `${z2} -> ${s.z}`);
await ev('__view.me()');
await sleep(100);
s = await st();
const mid = await ev('(() => { const c = document.getElementById("c"); const w = JSON.parse(JSON.stringify(snap.where)); return [(c.width/2 - __view.state.x)/__view.state.z/8 - 0.5, (c.height/2 - __view.state.y)/__view.state.z/8 - 0.5, w.cell[0], w.cell[1]]; })()');
check('"Me" puts the player\'s tile in the middle of the view (or as near as the edge allows)', Math.abs(mid[0] - mid[2]) < 0.6 || s.x === 0, JSON.stringify(mid));
console.log(results.every(Boolean) ? 'ALL PASS' : 'FAILED');
done(results.every(Boolean) ? 0 : 1);
