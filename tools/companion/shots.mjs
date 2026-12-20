// Screenshots of the companion page from a running server (the game's, or
// tools/companion/mock-server.py), through headless Chrome's DevTools protocol.
// Node 22+ (global WebSocket and fetch), no packages. A regenerable part of
// tools/evidence/companion.sh.
//
//   node tools/companion/shots.mjs PORT OUT_DIR PREFIX JOB...
//   JOB = SIZE:TAB[:THEME[:SYSTEM[:MOTION]]]
//         SIZE    phone (390x844), tablet (820x1180), land (844x390, a phone on its side), tall (820x2400, to see a whole
//                 pane), s23 (the Galaxy S23 Ultra's Chrome at its default display size, 384x744 CSS px at a pixel ratio
//                 of 2.8125 with the toolbar shown, a gesture bar of 24 px) or s23l (the same on its side, 824x304, a camera
//                 cut-out of 32 px at the left: the tightest screen the page has to fit)
//         TAB     party, battle, where, map, trainer or bag; party-open is the party with the first card open
//         THEME   day, night, sun or auto (the page's own switch; light and dark mean day and night);
//                 none given: no ?theme= in the URL, the page's Auto
//         SYSTEM  light (default) or dark: what the browser reports as prefers-color-scheme (it decides Auto)
//         MOTION  reduce: prefers-reduced-motion
//   SHOTS_TOKEN=1 puts a session token in the page's storage first, as a phone that has paired has: the touch menu then shows
//   instead of the PIN box (v2; the mock game with --control does not look at the token on a GET)
//   SHOTS_SCROLL=SELECTOR scrolls the first element that matches it to the foot of the screen before the picture (the touch menu and the
//   PIN box are below the plates: SHOTS_SCROLL='#ctl:not([hidden]), #pair:not([hidden])')
//   SHOTS_QUERY=art=off adds that to every URL: the page asks for none of the game's pictures and draws its own
//   placeholders (the committed evidence is made that way; docs/COMPANION.md section 6)
//   writes OUT_DIR/SIZE-PREFIX-TAB[-THEME][-dark][-reduce].png (-dark only when SYSTEM is dark and the
//   theme is auto), the viewport as the phone shows it, 2x (the s23 sizes at the S23's own 2.8125x).
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [, , portArg, out, prefix, ...jobs] = process.argv;
if (!portArg || !out || !prefix || jobs.length === 0) {
  console.error('usage: shots.mjs PORT OUT_DIR PREFIX SIZE:TAB[:THEME[:SYSTEM[:MOTION]]]...');
  process.exit(2);
}
const SIZES = {
  phone: { w: 390, h: 844 }, tablet: { w: 820, h: 1180 }, land: { w: 844, h: 390 }, tall: { w: 820, h: 2400 },
  s23: { w: 384, h: 744, dpr: 2.8125, insets: { top: 0, right: 0, bottom: 24, left: 0 } },
  s23l: { w: 824, h: 304, dpr: 2.8125, insets: { top: 0, right: 0, bottom: 24, left: 32 } },
};
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
mkdirSync(out, { recursive: true });

const profile = mkdtempSync(join(process.env.TMPDIR || tmpdir(), 'companion-shots-'));
const debugPort = 9300 + Math.floor(Math.random() * 600);
const chrome = spawn(process.env.CHROME || 'google-chrome', [
  '--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run', '--no-default-browser-check',
  `--remote-debugging-port=${debugPort}`, `--user-data-dir=${profile}`, 'about:blank',
], { stdio: 'ignore' });
process.on('exit', () => chrome.kill());

for (let i = 0; ; i++) {
  try { if ((await fetch(`http://127.0.0.1:${debugPort}/json/version`)).ok) break; } catch { /* not up yet */ }
  if (i > 100) { console.error('Chrome did not start'); process.exit(1); }
  await sleep(100);
}
const info = await (await fetch(`http://127.0.0.1:${debugPort}/json/new?about:blank`, { method: 'PUT' })).json();
const ws = new WebSocket(info.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let n = 0;
const pending = new Map();
const problems = [];
ws.onmessage = (m) => {
  const msg = JSON.parse(m.data);
  if (msg.id && pending.has(msg.id)) {
    const { res, rej } = pending.get(msg.id);
    pending.delete(msg.id);
    msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result);
  } else if (msg.method === 'Runtime.exceptionThrown') {
    problems.push(msg.params.exceptionDetails.exception?.description || msg.params.exceptionDetails.text);
  } else if (msg.method === 'Log.entryAdded' && msg.params.entry.level === 'error') {
    problems.push(`${msg.params.entry.text} ${msg.params.entry.url || ''}`);
  }
};
const send = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
for (const d of ['Page', 'Runtime', 'Log']) await send(`${d}.enable`);

if (process.env.SHOTS_TOKEN) {
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { localStorage.setItem('companion.tok', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'); localStorage.setItem('companion.n', '0'); } catch (e) { /* no storage */ }` });
}
for (const job of jobs) {
  const [size, tabJob, theme = '', system = 'light', motion = ''] = job.split(':');
  const open = tabJob.endsWith('-open'), tab = tabJob.replace(/-open$/, '');
  const { w, h, dpr = 2, insets = { top: 0, right: 0, bottom: 0, left: 0 } } = SIZES[size];
  await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: dpr, mobile: size !== 'tablet' });
  await send('Emulation.setSafeAreaInsetsOverride', { insets });
  await send('Emulation.setEmulatedMedia', { features: [
    { name: 'prefers-color-scheme', value: system },
    { name: 'prefers-reduced-motion', value: motion === 'reduce' ? 'reduce' : 'no-preference' }] });
  await send('Page.navigate', { url: `http://127.0.0.1:${portArg}/?tab=${tab}${theme ? `&theme=${theme}` : ''}${process.env.SHOTS_QUERY ? `&${process.env.SHOTS_QUERY}` : ''}` });
  await sleep(3000); // first paint, the icons, the stream's first event (a paused game holds /api/state up to 400 ms)
  if (open) {
    await send('Runtime.evaluate', { expression: `(() => { const s = document.querySelector('details.mon:not(.egg) > summary'); if (s && !s.parentElement.open) s.click(); })()` });
    await sleep(500);
  }
  if (process.env.SHOTS_SCROLL) {
    await send('Runtime.evaluate', { expression: `(() => { const e = document.querySelector(${JSON.stringify(process.env.SHOTS_SCROLL)}); if (e) e.scrollIntoView({ block: 'end' }); })()` });
    await sleep(300);
  }
  // a page that is wider than the screen is a bug the picture can hide (a phone zooms out or scrolls sideways)
  const wide = await send('Runtime.evaluate', { expression: 'document.documentElement.scrollWidth - innerWidth', returnByValue: true });
  if (wide.result.value > 0) problems.push(`${job}: ${wide.result.value} px wider than the screen`);
  const r = await send('Page.captureScreenshot', { format: 'png' });
  const tag = (theme ? `-${theme}` : '') + (system === 'dark' && (!theme || theme === 'auto') ? '-dark' : '') + (motion === 'reduce' ? '-reduce' : '');
  writeFileSync(join(out, `${size}-${prefix}-${tabJob}${tag}.png`), Buffer.from(r.data, 'base64'));
}
if (problems.length) { console.error('console problems:\n' + problems.join('\n')); process.exitCode = 1; }
ws.close();
chrome.kill();
await new Promise((r) => chrome.once('exit', r));
rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
process.exit(process.exitCode || 0);
