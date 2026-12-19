// What a real browser makes of the companion page, from a running server (the game's, in the host build or in the NRO under
// Ryujinx, or tools/companion/mock-server.py). Headless Chrome over the DevTools protocol, a phone's size and user agent. Node 22+.
//
//   node tools/companion/browser-check.mjs URL [--seconds N] [--shot FILE] [--desktop]
//
// Loads URL, waits N seconds (default 8) and prints one JSON object: every request the browser made (url, status, mime, size,
// or why it failed), the console's errors, and what the page shows (its link line, its gem, whether the stylesheet and the
// script ran). Exit status 0 when the page came up (the script ran and a snapshot was painted), 1 when not.
import { spawn } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const args = process.argv.slice(2);
const url = args.find((a) => /^https?:/.test(a));
const opt = (name, d) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : d; };
if (!url) { console.error('usage: browser-check.mjs URL [--seconds N] [--shot FILE] [--desktop]'); process.exit(2); }
const seconds = +opt('--seconds', 8);
const shot = opt('--shot', '');
const desktop = args.includes('--desktop');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

const profile = mkdtempSync(join(process.env.TMPDIR || tmpdir(), 'companion-browser-'));
const debugPort = 9300 + Math.floor(Math.random() * 600);
const chrome = spawn(process.env.CHROME || 'google-chrome', [
  '--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run', '--no-default-browser-check',
  `--remote-debugging-port=${debugPort}`, `--user-data-dir=${profile}`, 'about:blank',
], { stdio: 'ignore' });
const done = (code) => { chrome.kill(); try { rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }); } catch { /* left for the cleanup */ } process.exit(code); };
for (let i = 0; ; i++) {
  try { if ((await fetch(`http://127.0.0.1:${debugPort}/json/version`)).ok) break; } catch { /* not up yet */ }
  if (i > 100) { console.error('Chrome did not start'); done(1); }
  await sleep(100);
}
const info = await (await fetch(`http://127.0.0.1:${debugPort}/json/new?about:blank`, { method: 'PUT' })).json();
const ws = new WebSocket(info.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let n = 0;
const pending = new Map();
const reqs = new Map();
const errors = [];
ws.onmessage = (m) => {
  const msg = JSON.parse(m.data);
  if (msg.id && pending.has(msg.id)) {
    const { res, rej } = pending.get(msg.id);
    pending.delete(msg.id);
    msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result);
    return;
  }
  const p = msg.params || {};
  switch (msg.method) {
    case 'Network.requestWillBeSent': reqs.set(p.requestId, { url: p.request.url, t: p.timestamp, type: p.type }); break;
    case 'Network.responseReceived': Object.assign(reqs.get(p.requestId) || {}, { status: p.response.status, mime: p.response.mimeType, proto: p.response.protocol,
      headers: p.response.headers && { length: p.response.headers['Content-Length'] || p.response.headers['content-length'] } }); break;
    case 'Network.loadingFinished': Object.assign(reqs.get(p.requestId) || {}, { finished: true, bytes: p.encodedDataLength }); break;
    case 'Network.loadingFailed': Object.assign(reqs.get(p.requestId) || {}, { failed: p.errorText, canceled: p.canceled }); break;
    case 'Runtime.exceptionThrown': errors.push(p.exceptionDetails.exception?.description || p.exceptionDetails.text); break;
    case 'Log.entryAdded': if (p.entry.level === 'error') errors.push(`${p.entry.text} ${p.entry.url || ''}`); break;
    default: break;
  }
};
const send = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
for (const d of ['Page', 'Runtime', 'Log', 'Network']) await send(`${d}.enable`);
await send('Network.setCacheDisabled', { cacheDisabled: true });
if (!desktop) {
  await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 2, mobile: true });
  await send('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.0.0 Mobile Safari/537.36' });
}
const t0 = Date.now();
let navError = null;
try { const r = await send('Page.navigate', { url }); navError = r.errorText || null; } catch (e) { navError = String(e); }
await sleep(seconds * 1000);
const page = await send('Runtime.evaluate', {
  returnByValue: true,
  expression: `JSON.stringify({ title: document.title, ready: document.readyState, scheme: document.documentElement.dataset.scheme || null,
    link: (document.getElementById('link') || {}).textContent || null, gem: (document.getElementById('gem') || {}).dataset ? document.getElementById('gem').dataset.state : null,
    place: (document.getElementById('place') || {}).textContent || null, sheets: document.styleSheets.length,
    sheetRules: [...document.styleSheets].map((s) => { try { return s.cssRules.length; } catch (e) { return -1; } }),
    scriptRan: !!document.documentElement.dataset.scheme, bodyText: document.body ? document.body.innerText.slice(0, 160) : null })`,
}).then((r) => JSON.parse(r.result.value || '{}'), () => ({}));
if (shot) { const r = await send('Page.captureScreenshot', { format: 'png' }); writeFileSync(shot, Buffer.from(r.data, 'base64')); }
const list = [...reqs.values()].map((r) => ({ url: r.url.replace(/^https?:\/\/[^/]+/, ''), type: r.type, status: r.status ?? null, mime: r.mime ?? null, bytes: r.bytes ?? null,
  length: r.headers?.length ?? null, failed: r.failed ?? null, finished: !!r.finished }));
const report = { url: url.replace(/\d+\.\d+\.\d+\.\d+/, 'a.b.c.d'), seconds, navError, elapsedMs: Date.now() - t0, requests: list, consoleErrors: errors, page };
console.log(JSON.stringify(report, null, 1));
done(page.scriptRan && page.link ? 0 : 1);
