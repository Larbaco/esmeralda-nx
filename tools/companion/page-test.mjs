// Behaviour tests of the companion page in headless Chrome, against tools/companion/mock-server.py:
// the event stream, the polling fallback, a lost and a restarted game, a silent stream, the title
// screen's heartbeats, the Battle tab opening by itself, the HP bar's whole steps, the themes, reduced
// motion, Keep screen on, the idle dim, and no sideways scroll from 320 to 1024 px. Node 22+ (global
// WebSocket and fetch), no packages, one Chrome at a time.
//
//   node tools/companion/page-test.mjs SCENARIO...      (or "all"; the long ones, mute, title and dim, take a minute)
//   SCENARIO = sse nosse restart mute title auto hp theme reduce awake dim narrow art trail pair touch map
//   pair, touch and map (v2) run the mock with --control: the PIN box and its errors, the touch menus and what a command's answers
//   do, the Map tab (docs/COMPANION.md 11.9, 11.8.4). They watch the mock's /__log and, for the answers a mock cannot give on
//   demand, answer /api/do (or /api/region) themselves through the DevTools protocol.
//   awake needs LAN_IP=<an address of this machine>: Wake Lock only exists on secure origins, so the
//   video path is tested on a plain http address.
// Prints PASS or FAIL per check and exits 1 on a failure or a console error the scenario did not expect.
import { spawn } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '../..');
const FIXTURES = join(ROOT, 'tests/companion/fixtures');
const TMP = process.env.TMPDIR || tmpdir();
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let failed = false;
const check = (name, cond, extra = '') => { if (!cond) failed = true; console.log(`${cond ? 'PASS' : 'FAIL'} ${name}${extra ? '  ' + extra : ''}`); };

/* ---- one headless Chrome over the DevTools protocol ---- */
async function launch() {
  const profile = mkdtempSync(join(TMP, 'companion-page-test-'));
  const port = 9300 + Math.floor(Math.random() * 600);
  const chrome = spawn(process.env.CHROME || 'google-chrome', ['--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run',
    `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
  for (let i = 0; ; i++) {
    try { if ((await fetch(`http://127.0.0.1:${port}/json/version`)).ok) break; } catch { /* not up yet */ }
    if (i > 100) throw new Error('Chrome did not start');
    await sleep(100);
  }
  const info = await (await fetch(`http://127.0.0.1:${port}/json/new?about:blank`, { method: 'PUT' })).json();
  const ws = new WebSocket(info.webSocketDebuggerUrl);
  await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
  let n = 0;
  const pending = new Map(), problems = [], bad = [], warns = [], routes = [];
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
    } else if (msg.method === 'Network.responseReceived' && msg.params.response.status >= 400) {
      bad.push(`${msg.params.response.status} ${msg.params.response.url}`);
    } else if (msg.method === 'Runtime.consoleAPICalled' && msg.params.type === 'warning') {
      warns.push(msg.params.args.map((a) => a.value ?? a.description ?? '').join(' '));
    } else if (msg.method === 'Fetch.requestPaused') {
      // a request the scenario answers itself: route(urlRegex, (request) => undefined | 'fail' | { status, body, headers })
      const { requestId, request } = msg.params;
      const hit = routes.find((r) => r.re.test(request.url) && r.method === request.method);
      const out = hit ? hit.fn(request) : undefined;
      if (out === 'fail') send('Fetch.failRequest', { requestId, errorReason: 'Failed' });
      else if (out) send('Fetch.fulfillRequest', { requestId, responseCode: out.status, responseHeaders: [{ name: 'Content-Type', value: 'application/json' }, ...Object.entries(out.headers || {}).map(([name, value]) => ({ name, value }))], body: Buffer.from(out.body ?? '{}').toString('base64') });
      else send('Fetch.continueRequest', { requestId });
    }
  };
  const send = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
  for (const d of ['Page', 'Runtime', 'Log', 'Network']) await send(`${d}.enable`);
  return {
    problems, bad, warns,
    async route(re, fn, method = 'POST') {
      routes.push({ re, fn, method });
      await send('Fetch.enable', { patterns: [{ urlPattern: '*/api/*', requestStage: 'Request' }] });
    },
    unroute: () => { routes.length = 0; },
    send,
    mouse: async (x, y) => { // a click: press and release at (x, y), CSS px of the page
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 });
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
    },
    size: (w, h, mobile = true) => send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: 1, mobile }),
    media: (features) => send('Emulation.setEmulatedMedia', { features }),
    nav: (url) => send('Page.navigate', { url }),
    async ev(expr, gesture = false) {
      const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true, userGesture: gesture });
      if (r.exceptionDetails) throw new Error(JSON.stringify(r.exceptionDetails));
      return r.result.value;
    },
    async close() {
      ws.close();
      chrome.kill();
      await new Promise((r) => chrome.once('exit', r));
      rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
    },
  };
}

/* ---- the fake game ---- */
let mock = null, mockLog = '';
async function startMock(port, args) {
  mockLog = '';
  mock = spawn('python3', [join(ROOT, 'tools/companion/mock-server.py'), '--port', String(port), ...args], { stdio: ['ignore', 'ignore', 'pipe'] });
  mock.stderr.on('data', (d) => { mockLog += d; });
  await sleep(700);
}
async function stopMock() {
  if (!mock) return;
  mock.kill();
  await new Promise((r) => mock.once('exit', r));
  mock = null;
}
const streams = () => (mockLog.match(/GET \/api\/events/g) || []).length;

/* phone control: a mock with --control, and what the scenarios ask of it */
const TOKEN = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'; // a token of the shape the game makes (26 characters, A-Z and 2-7)
const mockGet = (port, path) => fetch(`http://127.0.0.1:${port}/${path}`).then((r) => r.text());
const mockLogOf = (port) => mockGet(port, '__log').then(JSON.parse);
const pick = async (port, name) => { await mockGet(port, `__select/${name}`); await sleep(500); }; // the console asks its next question
const countOf = (re) => (mockLog.match(re) || []).length;

/* a folder of snapshots made from the fixtures: [name, change(doc)] */
function variants(list) {
  const dir = mkdtempSync(join(TMP, 'companion-page-fx-'));
  list.forEach(([name, change], i) => {
    const doc = JSON.parse(readFileSync(join(FIXTURES, name), 'utf8'));
    doc.seq = 900 + i;
    if (change) change(doc);
    writeFileSync(join(dir, `${i}.json`), JSON.stringify(doc));
  });
  return dir;
}

const state = (c) => c.ev(`JSON.stringify({link: document.getElementById('link').textContent, gem: document.getElementById('gem').dataset.state,
  place: document.getElementById('place').textContent, tab: document.body.dataset.tab, banner: !document.getElementById('banner').hidden})`).then(JSON.parse);
const themeInfo = (c) => c.ev(`JSON.stringify({scheme: document.documentElement.dataset.scheme, theme: document.documentElement.dataset.theme,
  meta: document.querySelector('meta[name=theme-color]').content, ls: localStorage.getItem('companion-theme')})`).then(JSON.parse);

/* ---- scenarios; each returns the console errors it expects ---- */
const SCENARIOS = {
  async sse(c, port) {
    await startMock(port, ['--interval', '1']); // every fixture in turn
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(7000);
    check('sse: the page paints the game', (await state(c)).link !== '');
    check('sse: no 4xx or 5xx for the page, the fonts and the icons while the game serves only four clients at once', c.bad.length === 0, c.bad.join(' | '));
    check('sse: one event stream', streams() === 1, `streams=${streams()}`);
  },
  async nosse(c, port) {
    await startMock(port, ['--fixture', '02-field-en.json', '--no-sse']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(11000);
    const s = await state(c);
    check('nosse: the page polls and shows the game', s.place === 'ROUTE 104' && s.link === 'Live', JSON.stringify(s));
    check('nosse: /api/state is polled', (mockLog.match(/GET \/api\/state/g) || []).length >= 5);
    return /503/; // the refused streams
  },
  async restart(c, port) {
    const url = `http://127.0.0.1:${port}/?theme=day`;
    await startMock(port, ['--fixture', '02-field-en.json']);
    await c.nav(url); await sleep(3000);
    let s = await state(c);
    check('restart: live first', s.link === 'Live' && s.gem === 'live', JSON.stringify(s));
    await stopMock(); await sleep(3500);
    s = await state(c);
    check('restart: a lost game shows reconnecting with the age', /Reconnecting/.test(s.link) && /last update \d+ s ago/.test(s.link) && s.gem === 'wait', JSON.stringify(s));
    await sleep(6000);
    s = await state(c);
    check('restart: after three failures it says the game is not reachable', /not reachable/.test(s.link) && s.banner && s.gem === 'none', JSON.stringify(s));
    await startMock(port, ['--fixture', '02-field-en.json']); await sleep(6000);
    s = await state(c);
    check('restart: live again, and back on the event stream', s.link === 'Live' && s.gem === 'live' && !s.banner && streams() === 1, JSON.stringify(s));
    return /ERR_CONNECTION_REFUSED/;
  },
  async mute(c, port) {
    await startMock(port, ['--fixture', '02-field-en.json', '--mute-first', '4']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(3000);
    check('mute: live', (await state(c)).link === 'Live');
    await sleep(28000); // 27 s of silence: past the 20 s stale mark, before the 35 s dead mark
    const s = await state(c);
    check('mute: a silent stream shows reconnecting with the age', /Reconnecting/.test(s.link) && s.gem === 'wait', JSON.stringify(s));
    check('mute: not rebuilt yet', streams() === 1);
    await sleep(11000);
    check('mute: rebuilt after 35 s without a heartbeat, and live', (await state(c)).link === 'Live' && streams() === 2, `streams=${streams()}`);
  },
  async title(c, port) {
    await startMock(port, ['--fixture', '01-title-en.json']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(3000);
    let s = await state(c);
    check('title: red gem and the words', s.gem === 'none' && s.link === 'No game running', JSON.stringify(s));
    await sleep(50000);
    s = await state(c);
    check('title: the same stream after 53 s of heartbeats only', streams() === 1 && s.gem === 'none', `streams=${streams()}`);
  },
  async auto(c, port) {
    const dir = variants([['02-field-en.json'], ['04-wild-en.json'], ['02-field-en.json']]);
    await startMock(port, ['--fixtures', dir, '--interval', '5']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(2000);
    check('auto: starts on the party', (await state(c)).tab === 'party');
    await sleep(5000);
    check('auto: the Battle tab opens by itself', (await state(c)).tab === 'battle');
    await sleep(5000);
    check('auto: and the page goes back after the battle', (await state(c)).tab === 'party');
    rmSync(dir, { recursive: true, force: true });
  },
  async hp(c, port) {
    const dir = variants([34, 5, 34].map((hp) => ['02-field-en.json', (d) => { d.party[0].hp = hp; }]));
    await startMock(port, ['--fixtures', dir, '--interval', '4']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(2500);
    const seen = [];
    for (const t0 = Date.now(); Date.now() - t0 < 9000; await sleep(25)) {
      seen.push(await c.ev(`(() => { const f = document.querySelector('.mon .fill'); return f.style.getPropertyValue('--n') + ':' + f.className.replace('fill ', ''); })()`));
    }
    const runs = seen.filter((v, i) => v !== seen[i - 1]);
    const steps = runs.map((v) => +v.split(':')[0]);
    check('hp: 34/36 draws 45 of 48 steps, 5/36 draws 6', steps[0] === 45 && steps.includes(6), runs.join(' '));
    check('hp: the bar moves a few whole steps per frame, not at once', steps.slice(0, 10).every((n, i, a) => i === 0 || n < a[i - 1]) && steps.length > 20);
    const colour = (v) => { const [n, k] = v.split(':'); return k === (n > 24 ? 'g' : n > 9 ? 'y' : n > 0 ? 'r' : 'e'); };
    check('hp: the colour follows the thresholds, 24 and 9, on every step of the way', runs.some((v) => v.endsWith(':y')) && runs.some((v) => v.endsWith(':r')) && runs.every(colour), runs.join(' '));
    rmSync(dir, { recursive: true, force: true });
  },
  async theme(c, port) {
    await startMock(port, ['--fixture', '02-field-en.json']);
    await c.media([{ name: 'prefers-color-scheme', value: 'dark' }]);
    await c.nav(`http://127.0.0.1:${port}/`); await sleep(2500);
    let t = await themeInfo(c);
    check('theme: Auto on a dark system is night', t.scheme === 'night' && t.theme === 'auto', JSON.stringify(t));
    const seq = [];
    for (let i = 0; i < 4; i++) { await c.ev(`document.getElementById('theme').click()`); await sleep(150); seq.push((await themeInfo(c)).theme); }
    check('theme: the switch cycles day, night, sun, auto', seq.join() === 'day,night,sun,auto', seq.join());
    await c.media([{ name: 'prefers-color-scheme', value: 'light' }]); await sleep(300);
    check('theme: Auto follows the system when it changes', (await themeInfo(c)).scheme === 'day');
    await c.nav(`http://127.0.0.1:${port}/`); await sleep(1500);
    await c.ev(`document.getElementById('theme').click(); document.getElementById('theme').click()`); // day, night
    await c.nav(`http://127.0.0.1:${port}/`); await sleep(1500);
    check('theme: the choice is remembered', (await themeInfo(c)).scheme === 'night');
    await c.nav(`http://127.0.0.1:${port}/?theme=light`); await sleep(1500);
    check('theme: ?theme=light means day', (await themeInfo(c)).scheme === 'day');
    await c.nav(`http://127.0.0.1:${port}/?theme=sun`); await sleep(1500);
    t = await themeInfo(c);
    check('theme: ?theme=sun, and the browser bar colour follows', t.scheme === 'sun' && t.meta === '#fff', JSON.stringify(t));
  },
  async reduce(c, port) {
    await startMock(port, ['--fixture', '02-field-en.json']);
    const anim = () => c.ev(`JSON.stringify({icon: getComputedStyle(document.querySelector('.icon')).animationName, gem: getComputedStyle(document.getElementById('gem')).animationName,
      more: getComputedStyle(document.querySelector('.more')).animationName, hp: getComputedStyle(document.documentElement).getPropertyValue('--t-hp').trim()})`).then(JSON.parse);
    await c.media([{ name: 'prefers-reduced-motion', value: 'reduce' }]);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(3000);
    let a = await anim();
    check('reduce: no icon loop, gem breathing or arrow bob, durations 0', a.icon === 'none' && a.gem === 'none' && a.more === 'none' && a.hp === '0ms', JSON.stringify(a));
    await c.media([{ name: 'prefers-reduced-motion', value: 'no-preference' }]); await sleep(300);
    a = await anim();
    check('reduce: with motion on, the icon flips, the gem breathes and the arrow bobs', a.icon === 'flip' && a.gem === 'breathe' && a.more === 'bob', JSON.stringify(a));
  },
  async awake(c, port) {
    const lan = process.env.LAN_IP;
    if (!lan) { check('awake: needs LAN_IP', false); return; }
    await startMock(port, ['--fixture', '02-field-en.json', '--bind', '0.0.0.0']);
    await c.nav(`http://${lan}:${port}/?theme=day`); await sleep(2500);
    check('awake: the origin is not a secure context (no Wake Lock)', (await c.ev('window.isSecureContext')) === false);
    await c.ev(`document.getElementById('awake').click()`, true); await sleep(1500);
    const v = JSON.parse(await c.ev(`JSON.stringify({on: document.getElementById('awake').getAttribute('aria-pressed'), paused: document.querySelector('video') && document.querySelector('video').paused})`));
    check('awake: the muted video plays after a tap', v.on === 'true' && v.paused === false, JSON.stringify(v));
    await c.ev(`document.getElementById('awake').click()`, true); await sleep(500);
    check('awake: a second tap stops it', (await c.ev(`document.getElementById('awake').getAttribute('aria-pressed')`)) === 'false');
  },
  async dim(c, port) {
    await startMock(port, ['--fixture', '02-field-en.json']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day`); await sleep(3000);
    const dim = () => c.ev(`document.body.classList.contains('dim')`);
    check('dim: bright at first', !(await dim()));
    await sleep(62000);
    check('dim: dims after 60 s with nothing new (the play time ticking does not count)', await dim());
    await c.ev(`dispatchEvent(new Event('pointerdown'))`); await sleep(100);
    check('dim: a touch brightens it', !(await dim()));
  },
  /* v1.1: the game's window frame, front pictures, item icons, trainer picture, hexagons, stat stages and the Area strip,
     against the mock game's made-up pictures; and ?art=off, which asks the game for no picture at all */
  async art(c, port) {
    const requests = (re) => (mockLog.match(re) || []).length;
    const opaque = (sel) => c.ev(`(() => { const k = document.querySelector(${JSON.stringify(sel)}); if (!k) return -1;
      const d = k.getContext('2d').getImageData(0, 0, k.width, k.height).data; let n = 0; for (let i = 3; i < d.length; i += 4) if (d[i]) n++; return n; })()`);
    await startMock(port, ['--fixture', '04-wild-en.json']);
    await c.size(390, 844);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=battle`); await sleep(4000);
    const root = await c.ev(`JSON.stringify({has: document.documentElement.classList.contains('has-frame'),
      frame: getComputedStyle(document.documentElement).getPropertyValue('--game-frame').trim().slice(0, 10)})`).then(JSON.parse);
    check('art: the window frame is an image the page built (a blob: URL) and the panels use it', root.has && root.frame === 'url("blob:', JSON.stringify(root));
    check('art: the frame is asked for once, by the number the snapshot gives (04-wild-en.json: /api/frame/0)', requests(/GET \/api\/frame\/0 /g) === 1, mockLog.split('\n').filter((l) => /frame/.test(l)).join('|'));
    check('art: the foe and your Pokémon have a front picture with pixels', (await opaque('.pic.front')) > 300, String(await opaque('.pic.front')));
    check('art: front pictures are asked for, one per Pokémon', requests(/GET \/api\/front\//g) >= 2);
    const chips = await c.ev(`document.querySelectorAll('.stages .chip').length`);
    check('art: stat stage chips for the foe (3) and for yours (3)', chips === 6, String(chips));
    check('art: no 4xx or 5xx, no console error (the CSP lets the blob frame through)', c.bad.length === 0, c.bad.join(' | '));
    await c.size(820, 1180, false);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=party`); await sleep(3500);
    await stopMock();
    await startMock(port, ['--fixture', '03-field-ivs-en.json']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=party`); await sleep(4000);
    const radars = await c.ev(`document.querySelectorAll('#p-detail svg.radar').length`);
    check('art: the stat hexagon (IVs, EVs) and the contest graph are in the detail pane', radars === 2, String(radars));
    check('art: the held item has its icon', (await c.ev(`document.querySelectorAll('.chip.item canvas.pic.item').length`)) >= 1);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=trainer`); await sleep(2500);
    check('art: the trainer card has its picture and its tier (stars)', (await opaque('.tcard canvas.pic.trainer')) > 300
      && (await c.ev(`document.querySelector('.tcard').dataset.stars`)) !== undefined);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=bag`); await sleep(2500);
    check('art: the bag rows have item icons', (await c.ev(`document.querySelectorAll('.items canvas.pic.item').length`)) >= 3);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=where`); await sleep(2500);
    check('art: the Area strip lists the species the snapshot names, and nothing else', (await c.ev(`document.querySelectorAll('.amon').length`)) === 5);
    // ?art=off: not one picture of the game is asked for
    const before = requests(/GET \/api\/(icon|frame|front|item|trainer)\//g);
    for (const t of ['party', 'trainer', 'bag', 'where']) { await c.nav(`http://127.0.0.1:${port}/?theme=day&art=off&tab=${t}`); await sleep(2500); }
    await c.nav(`http://127.0.0.1:${port}/?theme=day&art=off&tab=party`); await sleep(2500);
    check('art=off: no picture is asked for, the frame layer is off, placeholders stand in', requests(/GET \/api\/(icon|frame|front|item|trainer)\//g) === before
      && (await c.ev(`!document.documentElement.classList.contains('has-frame') && document.querySelectorAll('canvas.ph').length > 0`)));
  },
  async trail(c, port) {
    const maps = ['ROUTE 101', 'OLDALE TOWN', 'ROUTE 102', 'ROUTE 102', 'PETALBURG CITY'];
    const dir = variants(maps.map((m) => ['02-field-en.json', (d) => { d.where.map = m; }]));
    await startMock(port, ['--fixtures', dir, '--interval', '1.2']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=where`); await sleep(9000);
    const t = await c.ev(`JSON.stringify([...document.querySelectorAll('.trail li:not(.sep)')].map((li) => li.textContent))`).then(JSON.parse);
    check('trail: at most six places, none twice in a row (ROUTE 102 came twice in a row and is one), in the order they came',
      t.length >= 3 && t.length <= 6 && t.every((x, i) => x !== t[i - 1]) && /OLDALE TOWN,ROUTE 102,PETALBURG CITY/.test(t.join()) && !/ROUTE 102,ROUTE 102/.test(t.join()), t.join());
    check('trail: the newest is marked', (await c.ev(`document.querySelector('.trail li.here').textContent`)) === t[t.length - 1]);
    rmSync(dir, { recursive: true, force: true });
  },
  /* v2: pairing (docs/COMPANION.md 11.6.2, 11.9) */
  async pair(c, port) {
    const ui = () => c.ev(`JSON.stringify({show: !document.getElementById('pair').hidden, err: document.getElementById('pair-e').hidden ? '' : document.getElementById('pair-e').textContent,
      go: document.getElementById('pair-go').disabled, goText: document.getElementById('pair-go').textContent, tok: localStorage.getItem('companion.tok'), n: localStorage.getItem('companion.n'),
      ctl: !document.getElementById('ctl').hidden, play: !document.getElementById('play').hidden, playText: document.getElementById('play').textContent,
      forget: !document.getElementById('forget').hidden, tab: document.body.dataset.tab, focus: document.activeElement && document.activeElement.id})`).then(JSON.parse);
    const type = async (pin) => {
      await c.ev(`(() => { const i = document.getElementById('pin'); i.value = ''; i.focus(); })()`);
      await c.send('Input.insertText', { text: pin });
      await c.ev(`document.getElementById('pair-go').click()`);
      await sleep(400);
    };
    const open = async (query = 'tab=battle') => { await c.nav(`http://127.0.0.1:${port}/?theme=day&${query}`); await sleep(2200); };

    // control off (no ctl in the snapshot, POST is 405): no box, no button, no menu
    await startMock(port, ['--fixture', '02-field-en.json']);
    await open();
    let u = await ui();
    check('pair: control off, the page shows no panel, no Play button, no Forget button and no menu', !u.show && !u.play && !u.forget && !u.ctl, JSON.stringify(u));
    await stopMock();

    await startMock(port, ['--control', '--select', '--lock-seconds', '4']);
    await open();
    u = await ui();
    check('pair: control on and not paired, the Battle tab has the PIN box and no menu, even outside a battle', u.show && !u.ctl && !u.play, JSON.stringify(u));
    const input = await c.ev(`(() => { const i = document.getElementById('pin'); return JSON.stringify({mode: i.inputMode, ac: i.autocomplete, max: i.maxLength, h: i.getBoundingClientRect().height, label: i.labels[0] && i.labels[0].textContent}); })()`).then(JSON.parse);
    check('pair: the box is numeric, one-time-code, 6 digits, 44 px or more, and labelled', input.mode === 'numeric' && input.ac === 'one-time-code' && input.max === 6 && input.h >= 44 && /6-digit PIN/.test(input.label), JSON.stringify(input));
    await pick(port, 'c4');
    check('pair: in a battle the panel is under the plates', await c.ev(`(() => { const p = document.getElementById('pair'), plate = document.querySelectorAll('#p-battle .plate'); return plate.length === 2
      && !!(plate[1].compareDocumentPosition(p) & Node.DOCUMENT_POSITION_FOLLOWING) && p.getBoundingClientRect().top > plate[1].getBoundingClientRect().top; })()`));

    await c.ev(`document.getElementById('t-party').click()`); await sleep(300);
    u = await ui();
    check('pair: from another tab a Play button in the header leads to the box', u.play && u.playText === 'Play' && (await c.ev(`document.getElementById('play').getAttribute('aria-label')`)) === 'Play from the phone'
      && (await c.ev(`document.getElementById('play').getBoundingClientRect().height`)) >= 44);
    await c.ev(`document.getElementById('play').click()`); await sleep(400);
    u = await ui();
    check('pair: the button opens the Battle tab with the cursor in the box (and is not needed there)', u.tab === 'battle' && u.focus === 'pin' && !u.play, JSON.stringify(u));

    // errors in English: wrong PIN with the tries left, the format, the lockout with its countdown
    await type('12345');
    u = await ui();
    check('pair: five digits are refused on the page, nothing is sent', u.err === 'The PIN has 6 digits.' && (await mockLogOf(port)).length === 0, JSON.stringify(u));
    const left = [];
    for (let i = 0; i < 4; i++) { await type('000000'); left.push((await ui()).err); }
    check('pair: a wrong PIN says how many tries are left, down to one', left.join('|') === 'Wrong PIN, 4 tries left.|Wrong PIN, 3 tries left.|Wrong PIN, 2 tries left.|Wrong PIN, 1 try left.', left.join('|'));
    await type('000000');
    u = await ui();
    const first = +/in (\d+) s/.exec(u.err)?.[1];
    check('pair: the fifth wrong PIN locks the address and the button waits', /^Locked, try again in \d+ s\.$/.test(u.err) && u.go && first >= 3, JSON.stringify(u));
    await sleep(1700);
    const second = +/in (\d+) s/.exec((await ui()).err)?.[1];
    check('pair: the lockout counts down by itself', second < first, `${first} -> ${second}`);
    await sleep(3000);
    u = await ui();
    check('pair: when the lockout ends the message goes and the button is back', u.err === '' && !u.go, JSON.stringify(u));

    // the answers the mock does not give on demand
    await c.route(/\/api\/pair$/, () => ({ status: 403, body: '{"v":2,"e":"off"}' }));
    await type('111111');
    check('pair: 403 says control was turned off and what to do', (await ui()).err === 'Control was turned off after too many wrong PINs: turn it on again on the console.', (await ui()).err);
    c.unroute(); await c.route(/\/api\/pair$/, () => 'fail');
    await type('111111');
    check('pair: no network says no answer from the console', (await ui()).err === 'No answer from the console.', (await ui()).err);
    c.unroute(); await c.route(/\/api\/pair$/, () => ({ status: 500, body: 'oops' }));
    await type('111111');
    check('pair: anything else says so, with the code', (await ui()).err === 'Something went wrong (500).', (await ui()).err);
    c.unroute(); await c.route(/\/api\/pair$/, () => ({ status: 429, body: '{"v":2,"e":"locked"}', headers: { 'Retry-After': '3' } }));
    await type('111111');
    u = await ui();
    check('pair: 429 with only Retry-After counts down from the header', /^Locked, try again in [23] s\.$/.test(u.err) && u.go, JSON.stringify(u));
    c.unroute();
    await sleep(3200);

    // pairing: the box goes, the token is kept, a reload keeps it, Forget this phone ends it
    await type('482916');
    u = await ui();
    check('pair: the right PIN pairs: the box goes away, the token and its count are kept, Forget appears', !u.show && /^[A-Z2-7]{26}$/.test(u.tok) && u.n === '0' && u.forget, JSON.stringify(u));
    check('pair: the token is in no URL, cookie or title, only in the storage', !(await c.ev(`location.href + document.cookie + document.title`)).includes(u.tok));
    const tok = u.tok;
    await open();
    u = await ui();
    check('pair: a reload keeps the token and the box stays away', u.tok === tok && !u.show && u.forget, JSON.stringify(u));
    await c.ev(`document.getElementById('forget').click()`); await sleep(500);
    u = await ui();
    check('pair: Forget this phone forgets the token, tells the console and shows the box again', u.tok === null && u.show && !u.forget && (await mockLogOf(port)).some((e) => e.unpair === 'ok'), JSON.stringify(u));

    // Portuguese: the page's language is the snapshot's
    await pick(port, 'c11');
    await type('000000');
    u = await ui();
    check('pair: in Portuguese the texts are Portuguese', u.err === 'PIN errado, restam 4 tentativas.' && u.goText === 'Parear', JSON.stringify(u));
    await c.ev(`document.getElementById('t-party').click()`); await sleep(300);
    check('pair: ... and so is the header button', (await ui()).playText === 'Jogar');
    await pick(port, 'c4');

    // a token the console does not know: the first command answers 401 and the box comes back
    await c.ev(`localStorage.setItem('companion.tok', ${JSON.stringify(TOKEN)}); localStorage.setItem('companion.n', '0')`);
    await open();
    u = await ui();
    check('pair: a token in the storage shows the menu, not the box', !u.show && u.ctl && u.tok === TOKEN, JSON.stringify(u));
    await c.ev(`document.querySelector('#ctl .mbtn').click()`, true); await sleep(500);
    u = await ui();
    check('pair: a 401 forgets the token and shows the box again, saying why', u.show && u.tok === null && !u.ctl && /signed out/.test(u.err), JSON.stringify(u));
    await stopMock();

    // control turned off while the page is open: the box, the menu and the token go
    const dir = variants([['control/c4-action-en.json'], ['02-field-en.json']]);
    await startMock(port, ['--control', '--fixtures', dir, '--interval', '3']);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=battle`);
    await c.ev(`localStorage.setItem('companion.tok', ${JSON.stringify(TOKEN)})`);
    await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=battle`); await sleep(1500);
    u = await ui();
    check('pair: with control on and a token, the menu is up', u.ctl && !u.show && u.tok === TOKEN, JSON.stringify(u));
    await sleep(3000);
    u = await ui();
    check('pair: when the snapshot loses ctl the panel and the menu disappear and the token is dropped', !u.show && !u.ctl && !u.forget && !u.play && u.tok === null, JSON.stringify(u));
    rmSync(dir, { recursive: true, force: true });
    return /401|403|429|500|Failed to load resource/;
  },
  /* v2: the touch menus (docs/COMPANION.md 11.9) and what each answer of /api/do does to the page */
  async touch(c, port) {
    const base = `http://127.0.0.1:${port}/`;
    const q = (n) => 30 + n;
    const dir = variants([
      ['control/c4-action-en.json'], ['control/c9-partner-action-en.json'], ['control/c5-move-en.json'],
      ['control/c5-move-en.json', (d) => { d.ctl.q = 20; d.ctl.mv = 3; d.battle.you[0].moves[1].pp = 0; }],
      ['control/c8-target-double-en.json'], ['control/c6-wait-en.json'], ['control/c7-sent-en.json'], ['control/c10-move-double-en.json'],
      ['control/c11-action-ptbr.json'], ['control/c12-move-ptbr.json'], ['control/c14-target-double-ptbr.json'],
      ...[0, 1, 2, 3, 4, 5, 6, 7, 8].map((i) => ['control/c4-action-en.json', (d) => { d.ctl.q = q(i); }]), // 11 to 19: a question of its own for each answer
    ]);
    const FRESH = (i) => 11 + i;
    const menu = () => c.ev(`JSON.stringify({
      hidden: document.getElementById('ctl').hidden, ask: (document.querySelector('#ctl .ask') || {}).textContent || '',
      wait: (document.querySelector('#ctl .wait') || {}).textContent || '', spin: !!document.querySelector('#ctl .spin'),
      line: (document.querySelector('#ctl .sent') || {}).textContent || '', say: document.getElementById('say').textContent.replace(/\\u200b/g, ''),
      focus: [...document.querySelectorAll('#ctl .mbtn')].indexOf(document.activeElement), n: localStorage.getItem('companion.n'),
      asking: [...document.querySelectorAll('#p-battle .plate.ask')].map((p) => p.querySelector('.nick').textContent),
      btns: [...document.querySelectorAll('#ctl .mbtn')].map((b) => { const r = b.getBoundingClientRect();
        return { text: b.innerText.replace(/\\n/g, ' | '), label: b.getAttribute('aria-label'), cls: b.className, dis: b.disabled, w: Math.round(r.width), h: Math.round(r.height),
          chips: b.querySelectorAll('.chip').length, pp: (b.querySelector('.pp') || {}).textContent, effs: b.querySelectorAll('.eff').length, bars: b.querySelectorAll('.bar').length }; })
    })`).then(JSON.parse);
    const press = (i) => c.ev(`document.querySelectorAll('#ctl .mbtn')[${i}].click()`, true);
    const cmds = async () => (await mockLogOf(port)).filter((e) => e.a);
    const sends = async () => (await mockLogOf(port)).filter((e) => e.n); // with the dup answers, which the mock logs with no action
    const words = (m) => m.btns.map((b) => b.text.split(' | ')[0]);
    const open = async () => { await c.nav(`${base}?theme=day&tab=battle`); await sleep(2000); };
    const pairHere = async () => {
      await open();
      const t = (await (await fetch(`${base}api/pair`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: '{"pin":"482916"}' })).json()).tok;
      await c.ev(`localStorage.setItem('companion.tok', ${JSON.stringify(t)}); localStorage.setItem('companion.n', '0')`);
      await open();
    };

    await startMock(port, ['--control', '--select', '--fixtures', dir, '--ping', '1']);
    await pairHere();

    // the action menu
    let m = await menu();
    check('touch: action: FIGHT, BAG, POKéMON, RUN, in the order of the game\'s 2 x 2 menu, and no Back (ctl.back is false)', words(m).join() === 'FIGHT,BAG,POKéMON,RUN' && m.btns.length === 4, JSON.stringify(words(m)));
    check('touch: each button is 56 x 56 CSS px or more, FIGHT is the largest and primary', m.btns.every((b) => b.w >= 56 && b.h >= 56) && m.btns.slice(1).every((b) => m.btns[0].w * m.btns[0].h > b.w * b.h) && /fight/.test(m.btns[0].cls), JSON.stringify(m.btns.map((b) => [b.w, b.h])));
    check('touch: BAG and POKéMON say they open on the console, RUN and FIGHT do not', m.btns.map((b) => /\(on the console\)/.test(b.text)).join() === 'false,true,true,false' && m.btns[1].label === 'BAG (on the console)', JSON.stringify(m.btns.map((b) => b.text)));
    check('touch: the prompt names the Pokémon and its plate is outlined', m.ask === 'What should Kira do?' && m.asking.join() === 'Kira', JSON.stringify([m.ask, m.asking]));
    check('touch: focus is on the first button and the live region says whose turn it is', m.focus === 0 && m.say === 'Your turn: FIGHT, BAG, POKéMON, RUN', JSON.stringify([m.focus, m.say]));

    // one command per question, however fast the taps come (n = 1, q = the snapshot's)
    await c.ev(`(() => { const all = () => document.querySelectorAll('#ctl .mbtn'); all()[0].click(); all()[0].click(); all()[1].click(); all()[0].click(); })()`, true);
    await sleep(500);
    let log = await cmds();
    m = await menu();
    check('touch: four fast taps on two buttons send ONE command, with n = 1 and the q of the question', log.length === 1 && log[0].n === 1 && log[0].q === 5 && log[0].a === 'fight' && log[0].r === 'ok', JSON.stringify(log));
    check('touch: every button goes to "sent" (disabled) and the page says so', m.btns.every((b) => b.dis) && m.line === 'Sent…' && m.n === '1', JSON.stringify([m.line, m.n]));
    await press(2); await sleep(200);
    check('touch: a button of a question that was answered does nothing, even on a late tap', (await cmds()).length === 1);

    // the next question: the buttons come back, focus moves to the first
    await pick(port, 2);
    m = await menu();
    check('touch: move: the four moves in the game\'s order, then Back (ctl.back)', words(m).join().startsWith('GROWL') && m.btns.length === 5 && /Back/.test(m.btns[4].text) && m.btns[4].h >= 44, JSON.stringify(m.btns.map((b) => b.text)));
    check('touch: ... each with its type chip, its PP and the effectiveness icon; the buttons are enabled and focus is on the first',
      m.btns.slice(0, 4).every((b) => b.chips === 1 && /^PP \d+\/\d+$/.test(b.pp) && b.effs >= 1 && !b.dis && b.w >= 56 && b.h >= 56) && m.focus === 0 && m.say === 'Pick a move: GROWL, CONFUSION, DOUBLE TEAM, TELEPORT', JSON.stringify([m.say, m.focus]));
    check('touch: ... and an aria-label that says the move, its type and its PP', m.btns[0].label === 'GROWL, NORMAL type, PP 40 of 40', m.btns[0].label);
    await press(2); await sleep(400);
    log = await cmds();
    check('touch: the third move sends {n: 2, q: 6, a: move, m: 2}', log.length === 2 && log[1].n === 2 && log[1].q === 6 && log[1].a === 'move' && log[1].m === 2 && log[1].r === 'ok', JSON.stringify(log[1]));

    await pick(port, 3);
    m = await menu();
    check('touch: a slot at or past ctl.mv is not drawn (3 moves and Back)', m.btns.length === 4 && words(m).slice(0, 3).join() === 'GROWL,CONFUSION,DOUBLE TEAM', JSON.stringify(words(m)));
    check('touch: a move with 0 PP is dimmed, not disabled', /dry/.test(m.btns[1].cls) && !m.btns[1].dis && m.btns[1].pp === 'PP 0/25', JSON.stringify(m.btns[1]));
    await press(3); await sleep(400);
    log = await cmds();
    check('touch: Back sends {a: back}', log.length === 3 && log[2].a === 'back' && log[2].r === 'ok' && log[2].n === 3, JSON.stringify(log[2]));

    await pick(port, 4);
    m = await menu();
    check('touch: target: one button per ctl.tg entry in the game\'s cursor order: foe, partner, foe', m.btns.length === 4 && /GASTLY/.test(m.btns[0].text) && /TREECKO/.test(m.btns[1].text) && /GEODUDE/.test(m.btns[2].text), JSON.stringify(m.btns.map((b) => b.text)));
    check('touch: ... each drawn like a plate: name, level, side and an HP bar; the prompt asks which one; Back', m.ask === 'Which one?' && m.btns.slice(0, 3).every((b) => b.bars === 1 && /Lv\./.test(b.text) && b.h >= 56) && /Foe/.test(m.btns[0].text) && /Partner/.test(m.btns[1].text) && /Back/.test(m.btns[3].text), JSON.stringify(m.btns.map((b) => b.text)));
    await press(1); await sleep(400);
    log = await cmds();
    check('touch: the second button sends the battler of the second ctl.tg entry: {a: target, t: 2}', log.length === 4 && log[3].a === 'target' && log[3].t === 2 && log[3].r === 'ok', JSON.stringify(log[3]));

    await pick(port, 7);
    m = await menu();
    check('touch: a double battle: the move menu asks for a move, outlines the asking Pokémon and shows the effectiveness', m.ask === 'Pick a move' && m.asking.join() === 'Kira' && m.btns[0].effs >= 1, JSON.stringify([m.ask, m.asking]));

    // the wait and the sent states
    await pick(port, 5);
    m = await menu();
    check('touch: in a battle with no question the page says to continue on the console, with a spinner and no buttons', m.wait === 'The battle is going: continue on the console' && m.spin && m.btns.length === 0, JSON.stringify(m));
    await c.media([{ name: 'prefers-reduced-motion', value: 'reduce' }]); await sleep(200);
    const spin = (await c.ev(`getComputedStyle(document.querySelector('#ctl .spin')).animationName`));
    await c.media([{ name: 'prefers-reduced-motion', value: 'no-preference' }]); await sleep(200);
    check('touch: the spinner turns, and is still with prefers-reduced-motion', spin === 'none' && (await c.ev(`getComputedStyle(document.querySelector('#ctl .spin')).animationName`)) === 'spin', spin);
    await pick(port, 6);
    m = await menu();
    check('touch: a command the console is pressing (ctl.last.r = run) disables every button, whoever sent it', m.btns.length === 4 && m.btns.every((b) => b.dis) && m.line === 'Sent…', JSON.stringify(m.btns.map((b) => b.dis)));

    // RUN needs a second tap within 3 s
    const before = (await cmds()).length;
    await pick(port, FRESH(0));
    await press(3); await sleep(300);
    m = await menu();
    check('touch: RUN asks for a second tap, says so, and sends nothing yet', (await cmds()).length === before && m.btns[3].text === 'Tap again to run' && /armed/.test(m.btns[3].cls) && m.say === 'Tap again to run', JSON.stringify([m.btns[3].text, m.say]));
    await sleep(3200);
    m = await menu();
    check('touch: after 3 s the arming is off and RUN reads RUN again', m.btns[3].text === 'RUN' && (await cmds()).length === before, m.btns[3].text);
    await press(3); await sleep(200); await press(3); await sleep(400);
    log = await cmds();
    check('touch: two taps within 3 s send {a: run}', log.length === before + 1 && log[before].a === 'run' && log[before].q === q(0), JSON.stringify(log[before]));
    const nAfterRun = log[before].n;

    // what each answer does
    const doBody = [];
    const answer = (status, body) => { c.unroute(); doBody.length = 0; return c.route(/\/api\/do$/, (r) => { doBody.push(JSON.parse(r.postData)); return { status, body }; }); };
    const states0 = countOf(/GET \/api\/state/g);
    await pick(port, FRESH(1)); await answer(200, `{"v":2,"n":${nAfterRun + 1},"r":"stale"}`);
    await press(0); await sleep(700);
    m = await menu();
    check('touch: stale: the page refreshes from /api/state, silently, and the buttons are back', countOf(/GET \/api\/state/g) > states0 && m.btns.every((b) => !b.dis) && m.line === '', JSON.stringify([m.line, m.btns.map((b) => b.dis)]));
    await pick(port, FRESH(2)); await answer(200, `{"v":2,"n":${nAfterRun + 2},"r":"bad"}`);
    c.warns.length = 0;
    await press(0); await sleep(250);
    m = await menu();
    const flashed = m.btns[0].cls;
    await sleep(900);
    m = await menu();
    check('touch: bad: the button flashes, the page logs to the console, and the buttons come back', /bad/.test(flashed) && c.warns.some((w) => /refused/.test(w)) && m.btns.every((b) => !b.dis && !/bad/.test(b.cls)), JSON.stringify([flashed, c.warns]));
    await pick(port, FRESH(3)); await answer(200, `{"v":2,"n":${nAfterRun + 3},"r":"busy"}`);
    await press(0); await sleep(700);
    m = await menu();
    check('touch: busy: the buttons stay in "sent" until the console ends what it is pressing', m.btns.every((b) => b.dis), JSON.stringify(m.btns.map((b) => b.dis)));
    await pick(port, FRESH(3)); await sleep(300);
    m = await menu();
    check('touch: ... and come back with a snapshot whose ctl.last has ended (done)', m.btns.every((b) => !b.dis), JSON.stringify(m.btns.map((b) => b.dis)));
    await pick(port, FRESH(4)); await answer(429, '{"v":2,"e":"rate"}');
    await press(0); await sleep(500);
    m = await menu();
    check('touch: 429 rate: a short "slow down", and the buttons are back', m.line === 'Slow down' && m.btns.every((b) => !b.dis), JSON.stringify([m.line, m.btns.map((b) => b.dis)]));
    await sleep(3000);
    check('touch: ... the note goes by itself', (await menu()).line === '');

    // 503 busy: once more after 300 ms, the same n
    c.unroute(); doBody.length = 0; let seen503 = 0;
    await pick(port, FRESH(5));
    await c.route(/\/api\/do$/, (r) => { doBody.push(JSON.parse(r.postData)); return ++seen503 === 1 ? { status: 503, body: '{"e":"busy"}' } : undefined; });
    await press(0); await sleep(900);
    log = await cmds();
    check('touch: 503 busy: tried again once after 300 ms with the same n, and the second reached the console', doBody.length === 2 && doBody[0].n === doBody[1].n && log[log.length - 1].n === doBody[0].n && log[log.length - 1].r === 'ok', JSON.stringify(doBody));

    // no answer (the network, then the console's own "timeout"): the same n goes again when the stream is live again
    c.unroute(); doBody.length = 0; let seenNet = 0;
    await pick(port, FRESH(6));
    await c.route(/\/api\/do$/, (r) => { doBody.push(JSON.parse(r.postData)); return ++seenNet === 1 ? 'fail' : undefined; });
    await press(0); await sleep(250);
    m = await menu();
    check('touch: a command lost to the network shows "no answer", the buttons stay in "sent"', m.line === 'No answer from the console, trying again…' && m.btns.every((b) => b.dis), JSON.stringify(m.line));
    await sleep(2500);
    log = await cmds();
    check('touch: ... and goes again, once, with the SAME n, at the next event of the stream, and the console applies it once', doBody.length === 2 && doBody[0].n === doBody[1].n && log.filter((e) => e.n === doBody[0].n).length === 1 && log[log.length - 1].r === 'ok', JSON.stringify(doBody));
    c.unroute(); doBody.length = 0; let seenTo = 0;
    await pick(port, FRESH(7));
    await c.route(/\/api\/do$/, (r) => { doBody.push(JSON.parse(r.postData)); return ++seenTo === 1 ? { status: 200, body: `{"v":2,"n":${doBody[0].n},"r":"timeout"}` } : undefined; });
    await press(0); await sleep(2800);
    check('touch: a "timeout" answer is the same: the same n again when the stream is live', doBody.length === 2 && doBody[0].n === doBody[1].n, JSON.stringify(doBody));
    c.unroute();

    // dup for a command never sent before: the count was lost (another tab, cleared storage): jump ahead and send once more
    const nNow = +(await menu()).n;
    await c.ev(`localStorage.setItem('companion.n', '0')`);
    await open();
    await pick(port, FRESH(8));
    await press(0); await sleep(700);
    log = await sends();
    const tail = log.slice(-2);
    check('touch: dup on a first try jumps n ahead and sends again once: the console sees n = 1 (dup), then a higher n (ok)', tail[0].n === 1 && tail[0].r === 'dup' && tail[1].n > nNow && tail[1].r === 'ok' && (await menu()).n === String(tail[1].n), JSON.stringify(tail));
    // the count is kept across a reload
    await open();
    await pick(port, 1);
    const n1 = +(await menu()).n;
    await press(0); await sleep(500);
    log = await cmds();
    check('touch: n is kept in the storage: after a reload the next command is the next number', log[log.length - 1].n === n1 + 1, JSON.stringify(log[log.length - 1]));

    // the partner's menu: Back is there, and the prompt names the partner
    await pick(port, 1);
    m = await menu();
    check('touch: the partner\'s action menu has Back, names TREECKO and outlines its plate (b = 2)', m.btns.length === 5 && /Back/.test(m.btns[4].text) && m.ask === 'What should TREECKO do?' && m.asking.join() === 'TREECKO', JSON.stringify([m.ask, m.asking, m.btns.length]));

    // Portuguese: the battle menu's own words, from the snapshot's language
    await pick(port, 8);
    m = await menu();
    check('touch: PT action: LUTAR, BOLSA, POKéMON, FUGIR, with "(no console)" and the live region in Portuguese', words(m).join() === 'LUTAR,BOLSA,POKéMON,FUGIR' && /\(no console\)/.test(m.btns[1].text) && /\(no console\)/.test(m.btns[2].text)
      && m.say === 'Sua vez: LUTAR, BOLSA, POKéMON, FUGIR' && m.ask === 'O que Kira deve fazer?', JSON.stringify([words(m), m.say, m.ask]));
    await press(3); await sleep(200);
    check('touch: PT: RUN asks again in Portuguese', (await menu()).btns[3].text === 'Toque de novo para fugir');
    await pick(port, 9);
    m = await menu();
    check('touch: PT move: Voltar, "tipo" in the label', /Voltar/.test(m.btns[4].text) && /tipo/.test(m.btns[0].label) && m.ask === 'Escolha um golpe', JSON.stringify([m.btns[4].text, m.btns[0].label]));
    await pick(port, 10);
    m = await menu();
    check('touch: PT target: Qual deles?, Oponente and Parceiro', m.ask === 'Qual deles?' && /Oponente/.test(m.btns[0].text) && /Parceiro/.test(m.btns[1].text), JSON.stringify(m.btns.map((b) => b.text)));
    await stopMock();

    // the console moves on by itself (--advance): the answer's next question draws, enabled, with focus
    await startMock(port, ['--control', '--select', '--advance', '--fixtures', dir]);
    await pairHere();
    await press(0); await sleep(900);
    m = await menu();
    check('touch: after the console moves on, the next question draws with enabled buttons and focus on the first', m.ask === 'What should TREECKO do?' && m.btns.every((b) => !b.dis) && m.focus === 0 && m.line === '', JSON.stringify([m.ask, m.focus, m.line]));
    rmSync(dir, { recursive: true, force: true });
    return /404|Failed to load resource/;
  },
  /* v2: the Map tab (docs/COMPANION.md 11.8.4) around map.js, against the mock's made-up /api/region (the module has its own test) */
  async map(c, port) {
    const base = `http://127.0.0.1:${port}/`;
    const dir = variants([['control/c1-field-map-en.json'], ['control/c3-field-nomap-ctl-en.json'], ['control/c13-field-map-ptbr.json']]);
    await c.send('Page.addScriptToEvaluateOnNewDocument', { source: 'window.__raf = 0; const r = window.requestAnimationFrame; window.requestAnimationFrame = (f) => { window.__raf++; return r.call(window, f); };' });
    const tabs = () => c.ev(`JSON.stringify({tab: document.body.dataset.tab, map: !document.getElementById('t-map').hidden, link: !!document.querySelector('#p-where .maplink')})`).then(JSON.parse);
    const dots = (art = true) => c.ev(`(() => { const cv = document.getElementById('map'), d = cv.getContext('2d').getImageData(0, 0, cv.width, cv.height).data; let n = 0, sx = 0, sy = 0, plain = 0;
      for (let i = 0; i < d.length; i += 4) { const p = i / 4;
        if (d[i] === 255 && d[i + 1] >= 205 && d[i + 1] <= 219 && d[i + 2] === 0) { n++; sx += p % cv.width; sy += Math.floor(p / cv.width); }
        if (d[i] === 207 && d[i + 1] === 224 && d[i + 2] === 244) plain++; }
      return JSON.stringify({ n, cx: n ? sx / n : -1, cy: n ? sy / n : -1, w: cv.width, h: cv.height, plain: plain / (cv.width * cv.height) }); })()`).then(JSON.parse);
    const open = async (query = 'tab=party') => { await c.nav(`${base}?theme=day&${query}`); await sleep(2000); };
    const chip = () => c.ev(`(() => { const k = document.getElementById('m-chip'); return k.hidden ? '' : k.textContent; })()`);
    const art = () => countOf(/GET \/api\/(icon|frame|front|item|trainer)\//g);

    // no PokéNav, no tab: a snapshot with no where.cell, with control on and with it off
    await startMock(port, ['--fixture', '02-field-en.json']);
    await open('tab=map');
    let t = await tabs();
    check('map: with no where.cell there is no Map tab, the Where tab has no link, and ?tab=map falls back to Where', !t.map && !t.link && t.tab === 'where', JSON.stringify(t));
    await stopMock();

    await startMock(port, ['--control', '--select', '--fixtures', dir]);
    await pick(port, 1);
    await open();
    t = await tabs();
    check('map: with phone control on and still no where.cell: no Map tab either', !t.map && !t.link, JSON.stringify(t));
    await pick(port, 0); await sleep(300);
    t = await tabs();
    check('map: with where.cell (the PokéNav is the player\'s) the sixth tab is there, and so is the Where tab\'s "Map" link', t.map && t.link, JSON.stringify(t));
    check('map: the six tabs are real tabs, in the order party, battle, where, map, trainer, bag', (await c.ev(`[...document.querySelectorAll('#rail .tab')].filter((b) => !b.hidden).map((b) => b.dataset.tab).join()`)) === 'party,battle,where,map,trainer,bag');
    check('map: nothing is asked of /api/region before the tab is opened', countOf(/GET \/api\/region/g) === 0);

    await c.ev(`document.getElementById('t-map').click()`); await sleep(1200);
    check('map: opening the tab fetches /api/region once and draws the picture and the player\'s dot', countOf(/GET \/api\/region/g) === 1 && (await dots()).n > 4, `${countOf(/GET \/api\/region/g)} ${JSON.stringify(await dots())}`);
    await c.ev(`document.getElementById('t-party').click()`); await sleep(200);
    await pick(port, 0);
    await c.ev(`document.getElementById('t-map').click()`); await sleep(400);
    await pick(port, 2); await pick(port, 0);
    check('map: coming back to the tab and a new snapshot do not fetch it again', countOf(/GET \/api\/region/g) === 1, String(countOf(/GET \/api\/region/g)));
    check('map: the canvas is labelled and the legend says player, can fly here and not visited, in words', await c.ev(`(() => { const t = [...document.querySelectorAll('.maplg li')].map((l) => l.textContent).join('|');
      return document.getElementById('map').getAttribute('aria-label') === 'Map of Hoenn' && t === 'You|Can fly here|Not visited' && document.querySelectorAll('.maplg .sw').length === 3; })()`));

    // the buttons
    const bars = await c.ev(`JSON.stringify([...document.querySelectorAll('.mapbar button')].map((b) => { const r = b.getBoundingClientRect(); return [b.getAttribute('aria-label'), b.textContent, Math.round(r.width), Math.round(r.height)]; }))`).then(JSON.parse);
    check('map: + - Fit Me are four real buttons of 44 x 44 or more, labelled', bars.length === 4 && bars.every((b) => b[0] && b[2] >= 44 && b[3] >= 44) && bars.map((b) => b[1]).join() === '+,−,Fit,Me' && bars[0][0] === 'Zoom in', JSON.stringify(bars));
    await c.media([{ name: 'prefers-reduced-motion', value: 'reduce' }]); await sleep(200); // the pulse is still, so two pictures can be compared
    const sum = () => c.ev(`(() => { const cv = document.getElementById('map'), d = cv.getContext('2d').getImageData(0, 0, cv.width, cv.height).data; let h = 0; for (let i = 0; i < d.length; i += 4) h = (h * 31 + d[i] + 3 * d[i + 1] + 5 * d[i + 2]) | 0; return h; })()`);
    await c.ev(`document.getElementById('m-fit').click()`); await sleep(150); // a redraw with the still pulse
    const d0 = await dots(), h0 = await sum();
    await c.ev(`document.getElementById('m-in').click()`); await sleep(150);
    const h1 = await sum();
    await c.ev(`document.getElementById('m-out').click()`); await sleep(150);
    check('map: + zooms in (the picture changes) and - zooms out to the same picture', h1 !== h0 && (await sum()) === h0);
    await c.ev(`document.getElementById('m-me').click()`); await sleep(150);
    const d3 = await dots();
    check('map: Me zooms in on the player: the dot is big and in view', d3.n > d0.n * 10 && d3.cx > 0 && d3.cx < d3.w && d3.cy > 0 && d3.cy < d3.h, `${d0.n} -> ${JSON.stringify(d3)}`);
    await c.ev(`document.getElementById('m-fit').click()`); await sleep(150);
    check('map: Fit shows the whole map again, as it was', (await sum()) === h0);
    await c.media([{ name: 'prefers-reduced-motion', value: 'no-preference' }]); await sleep(200);

    // a tap on a mark opens the chip; a tap on the sea closes it
    const geo = await c.ev(`(async () => { const r = HoennMap.decode(await (await fetch('/api/region')).arrayBuffer()), cv = document.getElementById('map'), b = cv.getBoundingClientRect(), dpr = devicePixelRatio;
      const z = HoennMap.fitZoom(cv.width, cv.height, r.w, r.h), x0 = (cv.width - r.w * z) / 2, y0 = (cv.height - r.h * z) / 2;
      const at = (s) => { const q = r.sections[s]; return [b.left + (x0 + ((q.x + r.ox) * 8 + q.w * 4) * z) / dpr, b.top + (y0 + ((q.y + r.oy) * 8 + q.h * 4) * z) / dpr]; };
      return JSON.stringify({ oldale: at(1), lavaridge: at(3), sea: [b.left + 4, b.top + 4] }); })()`).then(JSON.parse);
    await c.mouse(...geo.oldale); await sleep(250);
    check('map: a tap on a town you can fly to opens its chip: the name and "can fly here"', (await chip()) === 'OLDALE TOWN: can fly here' && (await c.ev(`document.getElementById('m-chip').className`)) === 'mapchip fly', await chip());
    await c.mouse(...geo.lavaridge); await sleep(250);
    check('map: a tap on one not visited says so', (await chip()) === 'LAVARIDGE TOWN: not visited' && (await c.ev(`document.getElementById('m-chip').className`)) === 'mapchip no', await chip());
    await c.mouse(...geo.sea); await sleep(250);
    check('map: a tap elsewhere closes the chip', (await chip()) === '');

    // switching tabs stops the animation
    const r0 = await c.ev('window.__raf'); await sleep(500); const r1 = await c.ev('window.__raf');
    await c.ev(`document.getElementById('t-party').click()`); await sleep(300);
    const r2 = await c.ev('window.__raf'); await sleep(700); const r3 = await c.ev('window.__raf');
    check('map: the player\'s pulse draws while the tab shows and stops when another tab does', r1 - r0 >= 5 && r3 === r2, `${r0} ${r1} ${r2} ${r3}`);
    await c.ev(`document.getElementById('t-map').click()`); await sleep(500);
    check('map: ... and starts again when it comes back', (await c.ev('window.__raf')) - r3 >= 5);

    // the Where tab's link
    await c.ev(`document.getElementById('t-where').click()`); await sleep(300);
    await c.ev(`document.querySelector('#p-where .maplink').click()`); await sleep(300);
    check('map: the Where tab\'s Map link opens the Map tab', (await tabs()).tab === 'map');

    // Portuguese
    await pick(port, 2);
    const pt = await c.ev(`JSON.stringify({ bars: [...document.querySelectorAll('.mapbar button')].map((b) => b.getAttribute('aria-label') + '/' + b.textContent), lg: [...document.querySelectorAll('.maplg li')].map((l) => l.textContent), tab: document.getElementById('t-map').lastChild.textContent, aria: document.getElementById('map').getAttribute('aria-label') })`).then(JSON.parse);
    check('map: in Portuguese the buttons, the legend and the tab are Portuguese', pt.bars.join() === 'Aproximar/+,Afastar/−,Mostrar o mapa inteiro/Tudo,Centralizar em mim/Eu' && pt.lg.join() === 'Você,Pode voar até aqui,Não visitado' && pt.tab === 'Mapa' && pt.aria === 'Mapa de Hoenn', JSON.stringify(pt));
    await c.mouse(...geo.oldale); await sleep(250);
    check('map: ... and so is the chip', (await chip()) === 'VILA OLDALE: pode voar até aqui', await chip());
    await pick(port, 0);

    // ?art=off: the plain grid, and none of the game's pictures asked for
    const before = art();
    await open('tab=map&art=off'); await sleep(800);
    let g = await dots();
    check('map: ?art=off draws the plain grid, with the player and no picture, and asks the game for no picture', g.plain > 0.2 && g.n > 4 && art() === before, `${g.plain.toFixed(2)} dots ${g.n} art ${art() - before}`);
    await open('tab=map'); await sleep(800);
    g = await dots();
    check('map: without it the picture is drawn (not the plain grid)', g.plain < 0.01 && g.n > 4, g.plain.toFixed(3));

    // the tablet: the map takes the right pane, the place's card and the trail the left
    await c.size(820, 1180, false);
    await open('tab=map'); await sleep(600);
    const pane = await c.ev(`(() => { const r = (id) => { const e = document.getElementById(id), b = e.getBoundingClientRect(); return { shown: getComputedStyle(e).display !== 'none', l: Math.round(b.left), r: Math.round(b.right), w: Math.round(b.width) }; };
      return JSON.stringify({ where: r('p-where'), map: r('p-map'), party: r('p-party'), link: getComputedStyle(document.querySelector('.maplink') || document.body).display }); })()`).then(JSON.parse);
    check('map: on a tablet the map is the right pane and the place\'s card the left one, in place of the party', pane.where.shown && pane.map.shown && !pane.party.shown && pane.where.r <= pane.map.l && pane.map.w > 300 && pane.link === 'none', JSON.stringify(pane));
    await c.size(390, 844);
    await stopMock();

    // a console whose tables are not filled: 404, said in a line, no crash
    await startMock(port, ['--control', '--select', '--fixtures', dir]);
    await c.route(/\/api\/region$/, () => ({ status: 404, body: 'not found' }), 'GET');
    await open();
    await c.ev(`document.getElementById('t-map').click()`); await sleep(1000);
    const gone = await c.ev(`JSON.stringify({ note: document.getElementById('m-note').hidden ? '' : document.getElementById('m-note').textContent, box: document.getElementById('mapbox').hidden })`).then(JSON.parse);
    check('map: a 404 from /api/region says the map is not available, in a line', gone.note === 'The map is not available on this console yet.' && gone.box, JSON.stringify(gone));
    rmSync(dir, { recursive: true, force: true });
    return /404|Failed to load resource|not a region map|short picture/;
  },
  async narrow(c, port) {
    await startMock(port, ['--interval', '1']);
    let bad = 0;
    for (const w of [320, 360, 390, 768, 1024]) {
      await c.size(w, 700, w < 768);
      for (const t of ['party', 'battle', 'where', 'trainer', 'bag']) {
        await c.nav(`http://127.0.0.1:${port}/?theme=day&tab=${t}`); await sleep(2200);
        const over = await c.ev('document.documentElement.scrollWidth - innerWidth');
        if (over > 0) { bad++; check(`narrow: ${w} px, ${t}`, false, `${over} px too wide`); }
      }
    }
    check('narrow: no tab is wider than its screen from 320 to 1024 px', bad === 0);
  },
};

const wanted = process.argv.slice(2).flatMap((a) => (a === 'all' ? Object.keys(SCENARIOS) : [a]));
if (!wanted.length || wanted.some((w) => !SCENARIOS[w])) {
  console.error(`usage: page-test.mjs ${Object.keys(SCENARIOS).join('|')}|all ...`);
  process.exit(2);
}

for (const name of wanted) {
  console.log(`== ${name}`);
  const c = await launch();
  await c.size(390, 844);
  let expected = null;
  try {
    expected = await SCENARIOS[name](c, 8900 + Math.floor(Math.random() * 90));
  } finally {
    const unexpected = c.problems.filter((p) => !(expected && expected.test(p)));
    if (unexpected.length) { failed = true; console.log('FAIL console errors:\n' + unexpected.join('\n')); }
    await c.close();
    await stopMock();
  }
}
process.exit(failed ? 1 : 0);
