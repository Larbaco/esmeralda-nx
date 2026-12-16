// Screenshots of the companion page from a running server (the game's, or
// tools/companion/mock-server.py), through headless Chrome's DevTools protocol.
// Node 22+ (global WebSocket and fetch), no packages. A regenerable part of
// tools/evidence/companion.sh.
//
//   node tools/companion/shots.mjs PORT OUT_DIR PREFIX JOB...
//   JOB = SIZE:TAB[:THEME]    SIZE phone (390x844) or tablet (820x1180); TAB party, battle,
//                             where, trainer or bag; THEME light (default) or dark
//   writes OUT_DIR/SIZE-PREFIX-TAB[-dark].png, the viewport as the phone shows it, 2x.
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [, , portArg, out, prefix, ...jobs] = process.argv;
if (!portArg || !out || !prefix || jobs.length === 0) {
  console.error('usage: shots.mjs PORT OUT_DIR PREFIX SIZE:TAB[:THEME]...');
  process.exit(2);
}
const SIZES = { phone: { w: 390, h: 844 }, tablet: { w: 820, h: 1180 } };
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

for (const job of jobs) {
  const [size, tab, theme = 'light'] = job.split(':');
  const { w, h } = SIZES[size];
  await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 2, mobile: size === 'phone' });
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: theme }] });
  await send('Page.navigate', { url: `http://127.0.0.1:${portArg}/?tab=${tab}&theme=${theme}` });
  await sleep(3000); // first paint, the icons, the stream's first event (a paused game holds /api/state up to 400 ms)
  const r = await send('Page.captureScreenshot', { format: 'png' });
  writeFileSync(join(out, `${size}-${prefix}-${tab}${theme === 'dark' ? '-dark' : ''}.png`), Buffer.from(r.data, 'base64'));
}
if (problems.length) { console.error('console problems:\n' + problems.join('\n')); process.exitCode = 1; }
ws.close();
chrome.kill();
await new Promise((r) => chrome.once('exit', r));
rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
process.exit(process.exitCode || 0);
