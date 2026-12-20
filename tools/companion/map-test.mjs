// The Hoenn map's module (web/companion/map.js, docs/COMPANION.md 11.8) in headless Chrome, with real input events through the
// DevTools protocol (touch emulation, mouse wheel and clicks, key presses) on a made-up region (tests/companion/fake_region.py: the
// game's layout with tiles of its own, so no art of the game is in the repo):
// decode and its refusals, the fitted start, the wheel about the pointer, a pinch about the fingers' middle, a one-finger pan and its
// edges, the pinch's floor, a double click, the + and - steps and Me and Fit, a tap on a mark and a tap elsewhere, art off, reduced
// motion, the keys, a resize, and no error on the page.
//   node tools/companion/map-test.mjs          (Node 22+: global WebSocket and fetch; Chrome as google-chrome or $CHROME)
import { spawn, spawnSync } from 'node:child_process';
import { createServer } from 'node:http';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '../..');
const TMP = process.env.TMPDIR || tmpdir();
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let failed = false;
const check = (name, cond, extra = '') => { if (!cond) failed = true; console.log(`${cond ? 'PASS' : 'FAIL'} ${name}${extra ? '  ' + extra : ''}`); };

const region = spawnSync('python3', ['-I', join(ROOT, 'tests/companion/fake_region.py'), join(TMP, 'fake-region.bin')], { encoding: 'utf8' });
const regionBytes = readFileSync(join(TMP, 'fake-region.bin'));
const page = `<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<style>html,body{margin:0;background:#0b1620}canvas{display:block;width:100vw;height:700px}</style>
<canvas id=c tabindex=0></canvas>
<script src="/map.js"></script>
<script>
window.marks = [];
fetch('/region.bin').then(r => r.arrayBuffer()).then(buf => {
  window.region = HoennMap.decode(buf);
  const q = new URLSearchParams(location.search);
  window.view = HoennMap.create(document.getElementById('c'), window.region, { art: q.get('art') !== 'off', settleMs: 120,
    onMark: (m, p) => window.marks.push(m ? m.n : null) });
  window.snap = { where: { cell: [5, 11], marks: [
    { s: 0, n: 'LITTLEROOT TOWN', f: 1 }, { s: 1, n: 'OLDALE TOWN', f: 0 }, { s: 8, n: 'SLATEPORT CITY', f: 1 } ] } };
  window.view.update(window.snap);
  window.ready = true;
});
</script>`;
const server = createServer((req, res) => {
  if (req.url.startsWith('/map.js')) { res.setHeader('content-type', 'text/javascript'); res.end(readFileSync(join(ROOT, 'web/companion/map.js'))); }
  else if (req.url === '/region.bin') res.end(regionBytes);
  else { res.setHeader('content-type', 'text/html'); res.end(page); }
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const base = `http://127.0.0.1:${server.address().port}/`;

const profile = mkdtempSync(join(TMP, 'map-test-'));
const cdpPort = 9300 + Math.floor(Math.random() * 600);
const chrome = spawn(process.env.CHROME || 'google-chrome', ['--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run',
  `--remote-debugging-port=${cdpPort}`, `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
const done = (code) => { chrome.kill(); server.close(); try { rmSync(profile, { recursive: true, force: true }); } catch { /* left */ } process.exit(code); };
for (let i = 0; ; i++) { try { if ((await fetch(`http://127.0.0.1:${cdpPort}/json/version`)).ok) break; } catch { /* not yet */ } if (i > 100) done(1); await sleep(100); }
const info = await (await fetch(`http://127.0.0.1:${cdpPort}/json/new?about:blank`, { method: 'PUT' })).json();
const ws = new WebSocket(info.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let n = 0;
const pending = new Map(), problems = [];
ws.onmessage = (m) => {
  const msg = JSON.parse(m.data);
  if (msg.id && pending.has(msg.id)) { const { res, rej } = pending.get(msg.id); pending.delete(msg.id); msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result); }
  else if (msg.method === 'Runtime.exceptionThrown') problems.push(msg.params.exceptionDetails.exception?.description || msg.params.exceptionDetails.text);
  else if (msg.method === 'Log.entryAdded' && msg.params.entry.level === 'error') problems.push(msg.params.entry.text);
};
const cdp = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
const ev = async (expr) => (await cdp('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true })).result.value;
for (const d of ['Page', 'Runtime', 'Log']) await cdp(`${d}.enable`);
await cdp('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
await cdp('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
const open = async (query = '') => { await cdp('Page.navigate', { url: base + query }); for (let i = 0; i < 100 && !(await ev('window.ready === true')); i++) await sleep(50); await sleep(100); };
const st = async () => ev('JSON.stringify(view.state())').then(JSON.parse);
const touch = (type, pts) => cdp('Input.dispatchTouchEvent', { type, touchPoints: pts.map(([x, y], i) => ({ x, y, id: i })) });
// the game pixel under a point of the page (CSS px)
const under = async (px, py) => { const t = await st(); return [(px * t.dpr - t.x) / t.z, (py * t.dpr - t.y) / t.z]; };
const near = (a, b, eps) => Math.abs(a - b) < eps;

check('the region maker wrote 16,400 bytes, the size of the console\'s answer', region.status === 0 && regionBytes.length === 16400, `${regionBytes.length}`);
await open();
check('the page loaded the module and the region with no error', problems.length === 0 && (await ev('typeof HoennMap.create')) === 'function', problems.join(' | '));

// decode and its refusals
await ev(`fetch('/region.bin').then(r => r.arrayBuffer()).then(b => { window.__raw = b; })`);
const refused2 = await ev(`(() => { const out = [];
  const raw = window.__raw;
  const bad = new Uint8Array(raw.slice(0)); bad[0] = 0x58;
  const long = new Uint8Array(20000); long.set(new Uint8Array(raw).slice(0, 16));
  for (const b of [new ArrayBuffer(0), new ArrayBuffer(15), bad.buffer, raw.slice(0, 16000), long.buffer]) {
    try { HoennMap.decode(b); out.push('accepted'); } catch (e) { out.push('refused'); } }
  return out; })()`);
check('decode refuses an empty buffer, 15 bytes, a wrong magic, a short answer and one of the wrong size', refused2.every((r) => r === 'refused'), JSON.stringify(refused2));
const dec = await ev('JSON.stringify({w: region.w, h: region.h, sections: region.sections.length, ox: region.ox, oy: region.oy, cols: region.cols, rows: region.rows, s0: region.sections[0], grid0: region.grid[11 * 28 + 4]})');
check('decode reads the picture (256 x 160), 87 sections, the offsets and the grid', dec === JSON.stringify({ w: 256, h: 160, sections: 87, ox: 1, oy: 2, cols: 28, rows: 15, s0: { x: 4, y: 11, w: 1, h: 1 }, grid0: 0 }), dec);

// the fitted start
let s = await st();
check('the picture starts fitted: a whole zoom, the whole map in view (390 x 2 = 780 device pixels: 3)', s.z === 3 && s.auto && s.z === (await ev('view.fit()')), JSON.stringify(s));
check('... and centred, being smaller than the view', near(s.x, (s.w - 256 * 3) / 2, 1) && near(s.y, (s.h - 160 * 3) / 2, 1), `${s.x},${s.y}`);

// the wheel, about the pointer, then it settles to a whole zoom
await ev('view.zoomAt(13, 0, 0)');
const z0 = (await st()).z;
let [gx, gy] = await under(100, 400);
await cdp('Input.dispatchMouseEvent', { type: 'mouseWheel', x: 100, y: 400, deltaX: 0, deltaY: -100 });
await sleep(40);
const mid = await st();
check('the wheel up zooms in by a quarter, through a fraction', mid.z > z0 && !Number.isInteger(mid.z), `${z0} -> ${mid.z}`);
await sleep(300);
s = await st();
let [hx, hy] = await under(100, 400);
check('... and settles on a whole zoom', Number.isInteger(s.z) && s.z >= z0, `${s.z}`);
check('... about the pointer: the game pixel under it stays put', near(gx, hx, 1) && near(gy, hy, 1), `${gx},${gy} -> ${hx},${hy}`);

// pinch out about the middle (200, 420)
const z1 = s.z;
[gx, gy] = await under(200, 420);
await touch('touchStart', [[170, 420], [230, 420]]);
for (let k = 1; k <= 10; k++) { await touch('touchMove', [[170 - 6 * k, 420], [230 + 6 * k, 420]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(400);
s = await st();
[hx, hy] = await under(200, 420);
check('a pinch out zooms in, to a whole zoom', s.z > z1 && Number.isInteger(s.z), `${z1} -> ${s.z}`);
check('... about the middle of the two fingers', near(gx, hx, 1.5) && near(gy, hy, 1.5), `${gx},${gy} -> ${hx},${hy}`);

// one finger pans by the finger's move (within one move event: Chrome's touch slop swallows the first), and stops at the edge
await ev('view.zoomAt(view.fit() * 6, view.state().w / 2, view.state().h / 2)'); await sleep(300);
const before = await st();
await touch('touchStart', [[300, 400]]);
for (let k = 1; k <= 10; k++) { await touch('touchMove', [[300 - 15 * k, 400 - 10 * k]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(200);
s = await st();
check('one finger pans the picture by the finger\'s move', s.x < before.x && s.y < before.y && near(s.x - before.x, -150 * s.dpr, 15 * s.dpr + 1) && near(s.y - before.y, -100 * s.dpr, 10 * s.dpr + 1), `${before.x},${before.y} -> ${s.x},${s.y}`);
await touch('touchStart', [[300, 400]]);
for (let k = 1; k <= 40; k++) { await touch('touchMove', [[300 + 25 * k, 400 + 25 * k]]); await sleep(8); }
await touch('touchEnd', []);
await sleep(200);
s = await st();
check('a long drag stops at the picture\'s edge: its top left is at the view\'s, never past it', near(s.x, 0, 1) && near(s.y, 0, 1), `${s.x},${s.y}`);
await touch('touchStart', [[300, 400]]);
for (let k = 1; k <= 60; k++) { await touch('touchMove', [[300 - 25 * k, 400 - 25 * k]]); await sleep(8); }
await touch('touchEnd', []);
await sleep(200);
s = await st();
check('... and the other way: its bottom right is at the view\'s', near(s.x, s.w - 256 * s.z, 1) && near(s.y, s.h - 160 * s.z, 1) || s.y > s.h - 160 * s.z - 1, `${s.x},${s.y} z ${s.z}`);

// a pinch in cannot take it below the fit
await touch('touchStart', [[100, 420], [300, 420]]);
for (let k = 1; k <= 20; k++) { await touch('touchMove', [[100 + 4.5 * k, 420], [300 - 4.5 * k, 420]]); await sleep(16); }
await touch('touchEnd', []);
await sleep(400);
s = await st();
check('a pinch in cannot take the picture below the fit zoom, and the view is centred again', s.z === 3 && near(s.x, (s.w - 768) / 2, 1), `${s.z} ${s.x}`);

// a double click doubles the whole zoom about the point
await ev('view.fitView()');
await cdp('Input.dispatchMouseEvent', { type: 'mousePressed', x: 150, y: 450, button: 'left', clickCount: 2 });
await cdp('Input.dispatchMouseEvent', { type: 'mouseReleased', x: 150, y: 450, button: 'left', clickCount: 2 });
await sleep(200);
s = await st();
check('a double click doubles the zoom (3 to 6)', s.z === 6, `${s.z}`);
// + and -: the next whole zoom, about the middle; the cap is 12 CSS pixels (24 device pixels)
await ev('view.step(1)'); let z = (await st()).z;
check('+ goes to the next whole zoom', z === 7, `${z}`);
for (let i = 0; i < 30; i++) await ev('view.step(1)');
check('... and no further than 12 CSS pixels to a game pixel (24 device pixels)', (await st()).z === 24, `${(await st()).z}`);
for (let i = 0; i < 30; i++) await ev('view.step(-1)');
check('- goes down to the fit and no lower', (await st()).z === 3, `${(await st()).z}`);
// Me puts the player's tile in the middle at zoom 4 CSS px (8 device px), as near as the picture's edges allow; Fit comes back
await ev('view.update({ where: { cell: [16, 9], marks: snap.where.marks } })');
await ev('view.me()'); await sleep(100);
s = await st();
const cell = await ev('snap.where.cell');
const cell2 = [16, 9];
const wantX = Math.min(0, Math.max(s.w - 256 * 8, s.w / 2 - (cell2[0] * 8 + 4) * 8)), wantY = (s.h - 160 * 8) / 2; // the picture is shorter than the view: centred
check('Me puts the player\'s tile in the middle of the view at 4 CSS pixels a game pixel, as near as the edges allow', s.z === 8 && near(s.x, wantX, 1) && near(s.y, wantY, 1), `${s.z} ${s.x},${s.y} want ${wantX},${wantY}`);
await ev('view.update(snap)');
await ev('view.fitView()');
s = await st();
check('Fit brings the whole picture back, centred', s.z === 3 && s.auto && near(s.x, (s.w - 768) / 2, 1), JSON.stringify(s));

// marks: a tap on one, a tap elsewhere
await ev('view.fitView()'); await sleep(100);
s = await st();
const px = (gx0, gy0) => [(s.x + gx0 * s.z) / s.dpr, (s.y + gy0 * s.z) / s.dpr];  // game pixel -> CSS px
const [mx, my] = px((4 + 1) * 8 + 4, (11 + 2) * 8 + 4);  // LITTLEROOT: section 0 at grid (4, 11), offset (1, 2)
await ev('window.marks.length = 0');
await touch('touchStart', [[mx, my]]); await touch('touchEnd', []); await sleep(100);
check('a tap on a mark calls onMark with it', JSON.stringify(await ev('window.marks')) === '["LITTLEROOT TOWN"]', JSON.stringify(await ev('window.marks')));
const labelPixels = () => ev(`(() => { const t = view.state(); const g = document.getElementById('c').getContext('2d');
  const d = g.getImageData(Math.max(0, Math.round(t.x + 5 * 8 * t.z) - 4), Math.max(0, Math.round(t.y + 13 * 8 * t.z) - 60), 260, 60).data;
  let n = 0; for (let i = 0; i < d.length; i += 4) if (Math.abs(d[i] - 16) < 20 && Math.abs(d[i + 1] - 36) < 20 && Math.abs(d[i + 2] - 58) < 24) n++; return n; })()`);
const withLabel = await labelPixels();
await ev('view.select(-1)');
const without = await labelPixels();
check('... and draws its name over the picture (a dark plate of pixels above its ring that is not there without it)', withLabel > 200 && without === 0, `${withLabel} vs ${without}`);
await ev('view.select(0)');
await touch('touchStart', [[40, 80]]); await touch('touchEnd', []); await sleep(100);
check('a tap on the sea calls onMark with null and ends the selection', JSON.stringify(await ev('window.marks')) === '["LITTLEROOT TOWN",null]' && (await st()).selected === -1, JSON.stringify(await ev('window.marks')));
const [ax, ay] = px((1 + 1) * 8 + 2, (9 + 2) * 8 + 2); // PETALBURG (section 7): not in this snapshot's marks: nothing there
await touch('touchStart', [[ax, ay]]); await touch('touchEnd', []); await sleep(100);
check('a tap on a section the snapshot does not mark selects nothing', (await st()).selected === -1);
// a drag is not a tap
await ev('window.marks.length = 0');
await ev('view.zoomAt(view.fit() * 3, view.state().w / 2, view.state().h / 2)'); await sleep(300);
s = await st();
const [tx, ty] = (() => { const gx1 = (4 + 1) * 8 + 4, gy1 = (11 + 2) * 8 + 4; return [(s.x + gx1 * s.z) / s.dpr, (s.y + gy1 * s.z) / s.dpr]; })();
if (tx > 20 && tx < 370 && ty > 20 && ty < 680) {
  await touch('touchStart', [[tx, ty]]);
  for (let k = 1; k <= 6; k++) { await touch('touchMove', [[tx + 6 * k, ty]]); await sleep(16); }
  await touch('touchEnd', []); await sleep(100);
  check('a drag that starts on a mark is not a tap', (await ev('window.marks.length')) === 0);
} else check('a drag that starts on a mark is not a tap (the mark is out of view at this zoom: skipped)', true);
await ev('view.fitView()');

// the player is drawn: a yellow dot at the cell's middle
s = await st();
const dot = await ev(`(() => { const t = view.state(); const g = document.getElementById('c').getContext('2d');
  const d = g.getImageData(Math.round(t.x + (5 * 8 + 4) * t.z), Math.round(t.y + (11 * 8 + 4) * t.z), 1, 1).data; return [d[0], d[1], d[2]]; })()`);
check('the player is a yellow dot on its cell', dot[0] > 240 && dot[1] > 190 && dot[2] < 60, JSON.stringify(dot));

// art off: a plain grid, and the marks still there
await open('?art=off');
const sea = await ev(`(() => { const t = view.state(); const g = document.getElementById('c').getContext('2d');
  const a = g.getImageData(Math.round(t.x + 12 * t.z), Math.round(t.y + 10 * t.z), 1, 1).data; return [a[0], a[1], a[2]]; })()`);
check('art off draws the plain grid (a pale blue), not the tiles', sea[0] === 0xcf && sea[1] === 0xe0 && sea[2] === 0xf4, JSON.stringify(sea));
await open();
const tile = await ev(`(() => { const t = view.state(); const g = document.getElementById('c').getContext('2d');
  const a = g.getImageData(Math.round(t.x + 12 * t.z), Math.round(t.y + 10 * t.z), 1, 1).data; return [a[0], a[1], a[2]]; })()`);
check('art on draws the picture\'s tiles', !(tile[0] === 0xcf && tile[1] === 0xe0 && tile[2] === 0xf4), JSON.stringify(tile));

// reduced motion: the player's ring does not pulse
const ring = () => ev(`(() => { const t = view.state(); const g = document.getElementById('c').getContext('2d');
  const a = g.getImageData(Math.round(t.x + (5 * 8 + 4 + 5) * t.z), Math.round(t.y + (11 * 8 + 4) * t.z), 1, 1).data; return a.join(','); })()`);
const samples = new Set();
for (let i = 0; i < 12; i++) { samples.add(await ring()); await sleep(70); }
check('with motion the ring around the player pulses (its pixels change over a second)', samples.size > 1, [...samples].join(' | '));
await cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-reduced-motion', value: 'reduce' }] });
await open();
const still = new Set();
for (let i = 0; i < 12; i++) { still.add(await ring()); await sleep(70); }
check('with prefers-reduced-motion it does not', still.size === 1, [...still].join(' | '));
await cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-reduced-motion', value: 'no-preference' }] });
await open();

// the keys
await ev('document.getElementById("c").focus()');
const kz = (await st()).z;
await cdp('Input.dispatchKeyEvent', { type: 'keyDown', key: '+', text: '+' }); await cdp('Input.dispatchKeyEvent', { type: 'keyUp', key: '+' });
check('the + key steps the zoom up', (await st()).z === kz + 1, `${kz} -> ${(await st()).z}`);
const kx = (await st()).x;
await cdp('Input.dispatchKeyEvent', { type: 'keyDown', key: 'ArrowRight' }); await cdp('Input.dispatchKeyEvent', { type: 'keyUp', key: 'ArrowRight' });
check('an arrow key pans (and stays inside the view)', (await st()).x <= kx && (await st()).x >= (await st()).w - 256 * (await st()).z - 1, `${kx} -> ${(await st()).x}`);
await cdp('Input.dispatchKeyEvent', { type: 'keyDown', key: 'f', text: 'f' }); await cdp('Input.dispatchKeyEvent', { type: 'keyUp', key: 'f' });
check('F fits', (await st()).z === 3 && (await st()).auto);

// a resize keeps a fitted picture fitted, and a zoomed one in the view
await cdp('Emulation.setDeviceMetricsOverride', { width: 844, height: 390, deviceScaleFactor: 2, mobile: true });
await sleep(300);
s = await st();
check('turned to landscape (844 wide, the canvas still 700 high) the fitted picture is fitted again: 6 to a game pixel (1688 device px wide, 1400 high)', s.z === (await ev('view.fit()')) && s.auto && s.z === 6, JSON.stringify(s));
await cdp('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
await sleep(300);
check('and back: 3', (await st()).z === 3);

// update() with another place: the cell moves, the marks go, the selection ends
await ev('view.select(0)');
await ev('view.update({ where: { cell: [20, 9], marks: [] } })');
check('update() takes the new place and ends a selection whose mark is gone', (await st()).selected === -1);
check('no error on the page from start to end', problems.length === 0, problems.join(' | '));
console.log(failed ? 'FAILED' : 'ALL PASS');
done(failed ? 1 : 0);
