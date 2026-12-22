// Headless Chrome over the DevTools protocol, for the page tools (shots, browser-check, page-test, layout-check,
// map-test). Node 22+ (global WebSocket and fetch), no packages.
import { spawn } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// Starts Chrome ($CHROME or google-chrome) on a throwaway profile and opens one tab. onEvent(message) gets every protocol
// event; send(method, params) answers with the result. close() stops Chrome and removes the profile.
export async function launchChrome(label, onEvent = () => {}, extraArgs = []) {
  const profile = mkdtempSync(join(process.env.TMPDIR || tmpdir(), `companion-${label}-`));
  const port = 9300 + Math.floor(Math.random() * 600);
  const chrome = spawn(process.env.CHROME || 'google-chrome', ['--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run', '--no-default-browser-check',
    ...extraArgs, `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
  const exited = new Promise((r) => { chrome.once('exit', r); chrome.once('error', r); }); // error: it could not be started
  const kill = () => chrome.kill();
  process.on('exit', kill);
  const close = async () => {
    kill();
    await exited;
    process.off('exit', kill);
    rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
  };
  let ws;
  try {
    for (let i = 0; ; i++) {
      if (!chrome.pid || chrome.exitCode !== null || chrome.signalCode) throw new Error('Chrome did not start');
      try { if ((await fetch(`http://127.0.0.1:${port}/json/version`)).ok) break; } catch { /* not up yet */ }
      if (i > 100) throw new Error('Chrome did not start');
      await sleep(100);
    }
    const info = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: 'PUT' })).json();
    ws = new WebSocket(info.webSocketDebuggerUrl);
    await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
  } catch (e) { await close(); throw e; }
  let n = 0;
  const pending = new Map();
  ws.onmessage = (m) => {
    const msg = JSON.parse(m.data);
    if (msg.id && pending.has(msg.id)) {
      const { res, rej } = pending.get(msg.id);
      pending.delete(msg.id);
      msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result);
    } else onEvent(msg);
  };
  const send = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
  return { send, close: async () => { ws.close(); await close(); } };
}
