// Behaviour tests of the companion page in headless Chrome, against tools/companion/mock-server.py:
// the event stream, the polling fallback, a lost and a restarted game, a silent stream, the title
// screen's heartbeats, the Battle tab opening by itself, the HP bar's whole steps, the themes, reduced
// motion, Keep screen on, the idle dim, and no sideways scroll from 320 to 1024 px. Node 22+ (global
// WebSocket and fetch), no packages, one Chrome at a time.
//
//   node tools/companion/page-test.mjs SCENARIO...      (or "all"; the long ones, mute, title and dim, take a minute)
//   SCENARIO = sse nosse restart mute title auto hp theme reduce awake dim narrow art trail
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
  const pending = new Map(), problems = [], bad = [];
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
    }
  };
  const send = (method, params = {}) => new Promise((res, rej) => { const id = ++n; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
  for (const d of ['Page', 'Runtime', 'Log', 'Network']) await send(`${d}.enable`);
  return {
    problems, bad,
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
