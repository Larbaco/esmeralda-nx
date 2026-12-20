// The companion page's layout check (docs/COMPANION.md, section 6.1): the page in headless Chrome at every screen
// shape the owner's devices and their cousins have, against tools/companion/mock-server.py, every tab, in the field
// and in a battle, English and Portuguese, and (v2) every screen of phone control and the Map tab: the PIN box, the touch menu for each
// question the console can ask (action, the partner's, move, target, wait, sent) and the map, against the mock game with --control (a
// session token is put in the page's storage for the screens of a phone that has paired). For each case it checks what a phone's
// owner sees go wrong:
//   hscroll    the page scrolls sideways, or a visible box sticks out of the screen
//   safe       text, a button or a picture inside a safe area (a camera cut-out, the status bar, the gesture bar)
//   clipped    text cut off by a box that hides its overflow (an ellipsis counts: the name is not whole)
//   overflow   text that spills out of its own box (a number too wide for its column)
//   target     a tappable thing smaller than 44 x 44 CSS px (WCAG 2.5.5), or a button of the touch menu (not Back) under 56 x 56
//   rail       content behind the tab bar or the side rail, or the bar itself off the screen
//   pixel      a game picture drawn at a non-integer number of device pixels per game pixel (it blurs or shimmers),
//              or the window frame's border
// Node 22+ (global WebSocket and fetch), no packages, one Chrome, a few mock servers.
//
//   node tools/companion/layout-check.mjs [options]
//     --only SUBSTR[,SUBSTR]   run the viewports whose name contains one of these (names: --list)
//     --states a,b             field-en battle-en field-pt battle-pt bag-en bag-pt, and the v2 screens (--list-states) (default: all)
//     --shots DIR              also write a PNG of every case (NAME.png, at the device's own pixel ratio)
//     --shot-only REGEX        only the cases whose name matches get a PNG
//     --art on|off             ?art=off asks for none of the game's pictures (default on: the mock's made-up ones)
//     --web DIR                serve this page instead of web/companion/ (a copy of an older one, say)
//     --web-rev REV            the same, from a git revision (the negative control: the page of 13d607f must fail)
//     --expect-fail            exit 0 only if some case fails (for the negative control); 1 if every case passes
//     --json FILE              every case's issues as JSON
//     --eval EXPR              print what EXPR gives in the page of each viewport and state (debugging)
//     --list                   print the viewports and exit
//     --list-states            print the states (fixture, tabs) and exit
//   Environment: CHROME (default google-chrome), TMPDIR.
//
// What the viewports are. Chrome on Android reports the layout viewport and the safe-area insets of the moment, so
// every phone case has a "shown" and a "hidden" browser toolbar. The sizes are CSS px; the insets are an assumption
// written here once (Chrome draws edge to edge from Android 15 with viewport-fit=cover):
//   hidden   the whole screen; status bar 24 at the top in portrait, the gesture bar 24 at the bottom
//   shown    the address bar (56) and the status bar (24) take the top: height - 80, bottom inset 24
//   landscape: the camera cut-out is a 32 px inset on the left, the gesture bar 24 at the bottom; shown: height - 80
// "text130" is Android's largest font-size step (Chrome's text scaling about 130%): every font size of the page is
// multiplied by 1.3 and the line heights are left as the stylesheet says.
import { spawn } from 'node:child_process';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '../..');
const TMP = process.env.TMPDIR || tmpdir();
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

/* ---- the screen shapes ---- */
const ins = (top, right, bottom, left) => ({ top, right, bottom, left });
const NONE = ins(0, 0, 0, 0);
function android(name, w, h, dpr, extra = {}) { // portrait and landscape, toolbars shown and hidden
  const out = [];
  for (const shown of [false, true]) {
    const tb = shown ? 80 : 0, tag = shown ? 'shown' : 'hidden';
    out.push({ name: `${name}-p-${tag}`, w, h: h - tb, dpr, insets: ins(shown ? 0 : 24, 0, 24, 0), ...extra });
    out.push({ name: `${name}-l-${tag}`, w: h, h: w - tb, dpr, insets: ins(0, 0, 24, 32), ...extra });
  }
  return out;
}
const VIEWPORTS = [
  ...android('s23-fhd', 384, 824, 2.8125),
  ...android('s23-wqhd', 412, 883, 3.5),
  { name: 's23-fhd-text130-p-shown', w: 384, h: 744, dpr: 2.8125, insets: ins(0, 0, 24, 0), text: 1.3 },
  { name: 's23-fhd-text130-l-shown', w: 824, h: 304, dpr: 2.8125, insets: ins(0, 0, 24, 32), text: 1.3 },
  { name: 's23-wqhd-text130-p-shown', w: 412, h: 803, dpr: 3.5, insets: ins(0, 0, 24, 0), text: 1.3 },
  { name: 'android-small-p', w: 360, h: 640, dpr: 3, insets: ins(24, 0, 24, 0) },
  { name: 'android-small-l', w: 640, h: 360, dpr: 3, insets: ins(0, 0, 24, 0) },
  { name: 'iphone-390-p', w: 390, h: 844, dpr: 3, insets: ins(47, 0, 34, 0) },
  { name: 'iphone-390-l', w: 844, h: 390, dpr: 3, insets: ins(0, 47, 21, 47) },
  { name: 'iphone-430-p', w: 430, h: 932, dpr: 3, insets: ins(59, 0, 34, 0) },
  { name: 'iphone-430-l', w: 932, h: 430, dpr: 3, insets: ins(0, 59, 21, 59) },
  { name: 'fold-cover-p', w: 344, h: 882, dpr: 2.625, insets: ins(24, 0, 24, 0) },
  { name: 'fold-cover-l', w: 882, h: 344, dpr: 2.625, insets: ins(0, 0, 24, 32) },
  { name: 'fold-inner-p', w: 904, h: 1104, dpr: 2, insets: ins(24, 0, 24, 0) },
  { name: 'fold-inner-l', w: 1104, h: 904, dpr: 2, insets: ins(0, 0, 24, 32) },
  { name: 'tablet-768-p', w: 768, h: 1024, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'tablet-768-l', w: 1024, h: 768, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'tablet-820-p', w: 820, h: 1180, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'tablet-820-l', w: 1180, h: 820, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'tablet-1024-p', w: 1024, h: 1366, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'tablet-1024-l', w: 1366, h: 1024, dpr: 2, insets: ins(24, 0, 20, 0) },
  { name: 'desktop-1440', w: 1440, h: 900, dpr: 1, insets: NONE, desktop: true },
];

/* ---- the fixtures: field and battle, English and Portuguese; the bag at its fullest ---- */
// control: the mock runs with --control (fixtures/control/); token: the page holds a session token, as a phone that paired does;
// wait: what must be on the page before it is audited; art: 'off' asks for none of the game's pictures (the Map's committed shots)
const CTL = (fixture, tabs, wait, extra = {}) => ({ fixture, tabs, wait, control: true, token: true, ...extra });
const STATES = {
  'field-en': { fixture: '03-field-ivs-en.json', tabs: ['party', 'battle', 'where', 'trainer', 'bag'] },
  'battle-en': { fixture: '05-double-trainer-en.json', tabs: ['battle', 'party'] },
  'field-pt': { fixture: '09-field-ptbr.json', tabs: ['party', 'battle', 'where', 'trainer', 'bag'] },
  'battle-pt': { fixture: '11-double-trainer-ptbr.json', tabs: ['battle', 'party'] },
  'bag-en': { fixture: '06-bag-full-en.json', tabs: ['bag'] },
  'bag-pt': { fixture: '12-bag-full-ptbr.json', tabs: ['bag'] },
  // phone control, not paired: the PIN box under the plates (and with no battle), the Play button in the header of the other tabs
  'pair-en': CTL('c4-action-en.json', ['battle', 'party', 'where'], '#pair:not([hidden])', { token: false }),
  'pairfield-en': CTL('c1-field-map-en.json', ['battle', 'trainer'], '#pair:not([hidden])', { token: false }),
  'pair-pt': CTL('c11-action-ptbr.json', ['battle', 'bag'], '#pair:not([hidden])', { token: false }),
  // paired: the touch menu for each question the console asks
  'action-en': CTL('c4-action-en.json', ['battle'], '#ctl .mbtn'),
  'partner-en': CTL('c9-partner-action-en.json', ['battle'], '#ctl .mbtn'),
  'move-en': CTL('c5-move-en.json', ['battle'], '#ctl .mbtn'),
  'movedbl-en': CTL('c10-move-double-en.json', ['battle'], '#ctl .mbtn'),
  'target-en': CTL('c8-target-double-en.json', ['battle'], '#ctl .mbtn'),
  'wait-en': CTL('c6-wait-en.json', ['battle'], '#ctl .wait'),
  'sent-en': CTL('c7-sent-en.json', ['battle'], '#ctl .mbtn'),
  'action-pt': CTL('c11-action-ptbr.json', ['battle'], '#ctl .mbtn'),
  'move-pt': CTL('c12-move-ptbr.json', ['battle'], '#ctl .mbtn'),
  'target-pt': CTL('c14-target-double-ptbr.json', ['battle'], '#ctl .mbtn'),
  // the Map tab (art off: the plain grid), and the Where tab with its Map link
  'map-en': CTL('c1-field-map-en.json', ['map', 'where'], '.where', { art: 'off' }),
  'map-pt': CTL('c13-field-map-ptbr.json', ['map', 'where'], '.where', { art: 'off' }),
  'frontier-en': CTL('c2-field-map-frontier-en.json', ['map'], '.where', { art: 'off' }),
};

/* ---- command line ---- */
const argv = process.argv.slice(2);
const opt = { only: [], states: Object.keys(STATES), shots: '', shotOnly: null, art: 'on', web: '', webRev: '', expectFail: false, json: '', list: false, listStates: false, eval: '' };
for (let i = 0; i < argv.length; i++) {
  const a = argv[i], next = () => argv[++i];
  if (a === '--only') opt.only = next().split(',');
  else if (a === '--states') opt.states = next().split(',');
  else if (a === '--shots') opt.shots = next();
  else if (a === '--shot-only') opt.shotOnly = new RegExp(next());
  else if (a === '--art') opt.art = next();
  else if (a === '--web') opt.web = next();
  else if (a === '--web-rev') opt.webRev = next();
  else if (a === '--expect-fail') opt.expectFail = true;
  else if (a === '--json') opt.json = next();
  else if (a === '--list') opt.list = true;
  else if (a === '--list-states') opt.listStates = true;
  else if (a === '--eval') opt.eval = next();
  else { console.error(`unknown option ${a}`); process.exit(2); }
}
if (opt.list) { for (const v of VIEWPORTS) console.log(`${v.name}\t${v.w}x${v.h}@${v.dpr}\tinsets ${JSON.stringify(v.insets)}${v.text ? `\ttext x${v.text}` : ''}`); process.exit(0); }
if (opt.listStates) { for (const [k, v] of Object.entries(STATES)) console.log(`${k}\t${v.control ? 'control/' : ''}${v.fixture}\t${v.tabs.join(',')}${v.token === false ? '\tnot paired' : ''}${v.art ? `\tart ${v.art}` : ''}`); process.exit(0); }
const wanted = VIEWPORTS.filter((v) => !opt.only.length || opt.only.some((o) => v.name.includes(o)));
for (const s of opt.states) if (!STATES[s]) { console.error(`unknown state ${s}`); process.exit(2); }

/* ---- the page under test ---- */
const work = mkdtempSync(join(TMP, 'companion-layout-'));
let webDir = opt.web ? resolve(process.cwd(), opt.web) : join(ROOT, 'web/companion');
if (opt.webRev) {
  webDir = join(work, 'web');
  mkdirSync(webDir, { recursive: true });
  execFileSync('sh', ['-c', `git -C "${ROOT}" archive ${opt.webRev} web/companion | tar -x -C "${work}" && mv "${work}/web/companion" "${webDir}.tmp" && rm -rf "${webDir}" && mv "${webDir}.tmp" "${webDir}"`]);
}

/* ---- mock games, one per fixture ---- */
const mocks = new Map();
const BASE = 18900 + Math.floor(Math.random() * 30) * 30;
async function startMocks() {
  const byFixture = new Map(); // a mock serves one snapshot: the states that share it share the mock
  for (const s of opt.states) {
    const st = STATES[s], key = `${st.control ? 'control/' : ''}${st.fixture}`;
    if (!byFixture.has(key)) {
      const port = BASE + byFixture.size;
      const p = spawn('python3', ['-I', join(ROOT, 'tools/companion/mock-server.py'), '--port', String(port), '--fixture', st.fixture, '--web', webDir, '--max-clients', '0', ...(st.control ? ['--control'] : [])],
        { stdio: ['ignore', 'ignore', 'ignore'] });
      byFixture.set(key, { port, p });
    }
    mocks.set(s, byFixture.get(key));
  }
  for (const { port } of mocks.values()) {
    for (let t = 0; ; t++) {
      try { if ((await fetch(`http://127.0.0.1:${port}/api/health`)).ok) break; } catch { /* not up yet */ }
      if (t > 100) throw new Error('a mock game did not start');
      await sleep(100);
    }
  }
}

/* ---- Chrome over the DevTools protocol ---- */
const profile = mkdtempSync(join(TMP, 'companion-layout-chrome-'));
const debugPort = 9300 + Math.floor(Math.random() * 600);
const chrome = spawn(process.env.CHROME || 'google-chrome', ['--headless=new', '--disable-gpu', '--no-sandbox', '--hide-scrollbars', '--no-first-run',
  '--no-default-browser-check', '--mute-audio', `--remote-debugging-port=${debugPort}`, `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
let cleaned = false;
async function cleanup() {
  if (cleaned) return;
  cleaned = true;
  chrome.kill();
  for (const { p } of mocks.values()) p.kill();
  await new Promise((r) => (chrome.exitCode !== null ? r() : chrome.once('exit', r)));
  rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
  rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
}
process.on('exit', () => { chrome.kill(); for (const { p } of mocks.values()) p.kill(); });
for (const sig of ['SIGINT', 'SIGTERM']) process.on(sig, () => { cleanup().then(() => process.exit(130)); });

for (let i = 0; ; i++) {
  try { if ((await fetch(`http://127.0.0.1:${debugPort}/json/version`)).ok) break; } catch { /* not up yet */ }
  if (i > 100) { console.error('Chrome did not start'); await cleanup(); process.exit(1); }
  await sleep(100);
}
const info = await (await fetch(`http://127.0.0.1:${debugPort}/json/new?about:blank`, { method: 'PUT' })).json();
const ws = new WebSocket(info.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let msgId = 0;
const pending = new Map();
const consoleProblems = [];
ws.onmessage = (m) => {
  const msg = JSON.parse(m.data);
  if (msg.id && pending.has(msg.id)) {
    const { res, rej } = pending.get(msg.id);
    pending.delete(msg.id);
    msg.error ? rej(new Error(JSON.stringify(msg.error))) : res(msg.result);
  } else if (msg.method === 'Runtime.exceptionThrown') {
    consoleProblems.push(msg.params.exceptionDetails.exception?.description || msg.params.exceptionDetails.text);
  }
};
const send = (method, params = {}) => new Promise((res, rej) => { const id = ++msgId; pending.set(id, { res, rej }); ws.send(JSON.stringify({ id, method, params })); });
const evaluate = async (expression) => {
  const r = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
  if (r.exceptionDetails) throw new Error(JSON.stringify(r.exceptionDetails).slice(0, 600));
  return r.result.value;
};
for (const d of ['Page', 'Runtime']) await send(`${d}.enable`);

/* ---- what runs in the page ---- */
// Android's text size: every font size of the page times f. Both ways a sheet sets one: font-size, and the font
// shorthand; and the --fs-* tokens a stylesheet may keep its type scale in.
const SCALE_TEXT = `((f) => {
  const walk = (rules) => { for (const r of rules) {
    if (r.cssRules && !r.style) walk(r.cssRules);
    if (!r.style) continue;
    // a size that is a --fs-* token is scaled once, below, where the token is: not twice
    const fs = r.style.getPropertyValue('font-size');
    if (fs && fs.indexOf('--fs-') < 0) r.style.setProperty('font-size', 'calc(' + f + ' * ' + fs + ')');
    const ft = r.style.getPropertyValue('font');
    if (ft && ft.indexOf('--fs-') < 0) { const m = /^(.*?)(\\b\\d*\\.?\\d+px)(\\s*\\/.*|\\s+.*)$/.exec(ft); if (m) r.style.setProperty('font', m[1] + 'calc(' + f + ' * ' + m[2] + ')' + m[3]); }
  } };
  for (const sh of document.styleSheets) { try { walk(sh.cssRules); } catch (e) { /* a cross-origin sheet */ } }
  const root = document.documentElement, cs = getComputedStyle(root);
  const names = new Set();
  const grab = (rules) => { for (const r of rules) { if (r.cssRules && !r.style) grab(r.cssRules); if (r.style) for (const n of r.style) if (n.indexOf('--fs') === 0) names.add(n); } };
  for (const sh of document.styleSheets) { try { grab(sh.cssRules); } catch (e) { /* skip */ } }
  names.forEach((n) => { const v = cs.getPropertyValue(n).trim(); if (v) root.style.setProperty(n, 'calc(' + f + ' * ' + v + ')'); });
})`;

const AUDIT = `((dpr) => {
  const vw = innerWidth, vh = innerHeight, issues = [];
  const css = (e) => getComputedStyle(e);
  const probe = document.createElement('div');
  probe.style.cssText = 'position:fixed;visibility:hidden;left:0;top:0;padding:env(safe-area-inset-top) env(safe-area-inset-right) env(safe-area-inset-bottom) env(safe-area-inset-left)';
  document.body.appendChild(probe);
  const pc = css(probe), safe = { top: parseFloat(pc.paddingTop), right: parseFloat(pc.paddingRight), bottom: parseFloat(pc.paddingBottom), left: parseFloat(pc.paddingLeft) };
  probe.remove();
  const desc = (e) => { let s = e.tagName.toLowerCase(); if (e.id) s += '#' + e.id; else if (e.className && typeof e.className === 'string') s += '.' + e.className.trim().split(/\\s+/).join('.'); return s; };
  const where = (e) => { const p = []; for (let a = e; a && a !== document.body && p.length < 3; a = a.parentElement) p.unshift(desc(a)); return p.join(' > '); };
  const vis = (e) => { if (!e.checkVisibility({ visibilityProperty: true, opacityProperty: true })) return false; const r = e.getBoundingClientRect(); return r.width > 1 && r.height > 1; };
  const add = (kind, el, detail) => issues.push({ kind, el: where(el), detail });
  const inFixed = (e) => { for (let a = e; a && a !== document.documentElement; a = a.parentElement) { const p = css(a).position; if (p === 'fixed') return true; } return false; };
  const clips = (a) => { const c = css(a); return ['hidden', 'clip', 'auto', 'scroll'].includes(c.overflowX) || ['hidden', 'clip', 'auto', 'scroll'].includes(c.overflowY); };
  const clipper = (e) => { for (let a = e.parentElement; a && a !== document.body && a !== document.documentElement; a = a.parentElement) if (clips(a)) return a; return null; };
  const sr = (e) => e.closest('.vh, .sprite, .keepawake');

  // 1. sideways scroll and boxes out of the screen
  const de = document.documentElement;
  if (de.scrollWidth > vw + 1) issues.push({ kind: 'hscroll', el: 'html', detail: 'the page is ' + de.scrollWidth + ' wide on a ' + vw + ' screen' });
  const nodes = Array.from(document.body.querySelectorAll('*')).filter((e) => !(e instanceof SVGElement && e.tagName.toLowerCase() !== 'svg') && vis(e) && !sr(e));
  for (const e of nodes) {
    const r = e.getBoundingClientRect();
    if (r.right > vw + 1 || r.left < -1) {
      const c = clipper(e);
      if (c) { const cr = c.getBoundingClientRect(); if (cr.right <= vw + 1 && cr.left >= -1) continue; }
      add('hscroll', e, 'box ' + Math.round(r.left) + '..' + Math.round(r.right) + ' on a ' + vw + ' screen');
    }
  }

  // 2. text: cut off, or in a safe area
  const texts = [], ink_cx = document.createElement('canvas').getContext('2d');
  const tw = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  for (let n = tw.nextNode(); n; n = tw.nextNode()) {
    if (!n.nodeValue.trim()) continue;
    const p = n.parentElement;
    if (!p || p.closest('script, style, noscript, svg') || !vis(p) || sr(p)) continue;
    const rg = document.createRange();
    rg.selectNodeContents(n);
    const rs = Array.from(rg.getClientRects()).filter((r) => r.width > 0 && r.height > 0);
    if (!rs.length) continue;
    const u = { left: Math.min(...rs.map((r) => r.left)), right: Math.max(...rs.map((r) => r.right)), top: Math.min(...rs.map((r) => r.top)), bottom: Math.max(...rs.map((r) => r.bottom)) };
    // the ink, not the font's content area: a line box of 16 px around 14 px Nunito is fine until a "y" is cut
    const st = css(p), line = rs.length === 1 || rs.every((r) => Math.abs(r.top - rs[0].top) < 1);
    let ink = { top: u.top, bottom: u.bottom };
    if (line) {
      ink_cx.font = st.fontStyle + ' ' + st.fontWeight + ' ' + st.fontSize + ' ' + st.fontFamily;
      const m = ink_cx.measureText(n.nodeValue.trim());
      if (m.fontBoundingBoxAscent) ink = { top: u.top + m.fontBoundingBoxAscent - m.actualBoundingBoxAscent, bottom: u.top + m.fontBoundingBoxAscent + m.actualBoundingBoxDescent };
    }
    texts.push({ el: p, u, ink, text: n.nodeValue.trim().slice(0, 40) });
  }
  for (const t of texts) {
    let cut = null;
    for (let a = t.el; a && a !== document.body && a !== document.documentElement && !cut; a = a.parentElement) {
      if (!clips(a)) continue;
      const c = css(a), ar = a.getBoundingClientRect();
      const L = ar.left + a.clientLeft, R = L + a.clientWidth, T = ar.top + a.clientTop, B = T + a.clientHeight;
      const x = ['hidden', 'clip'].includes(c.overflowX) && (t.u.right > R + 1 || t.u.left < L - 1);
      const y = ['hidden', 'clip'].includes(c.overflowY) && (t.ink.bottom > B + 0.5 || t.ink.top < T - 0.5);
      if (x || y) cut = a;
    }
    if (cut) add('clipped', t.el, JSON.stringify(t.text) + ' is cut by ' + desc(cut));
    else if (t.u.right > vw + 1 || t.u.left < -1) add('hscroll', t.el, JSON.stringify(t.text) + ' runs off the screen');
    else {
      // text that spills out of its own box (a nowrap number in a column too narrow for it) is not cut, but it is wrong
      let b = t.el;
      while (b.parentElement && css(b).display === 'inline') b = b.parentElement;
      const br = b.getBoundingClientRect();
      if (t.u.right > br.right + 1 || t.u.left < br.left - 1) add('overflow', t.el, JSON.stringify(t.text) + ' spills ' + Math.round(Math.max(t.u.right - br.right, br.left - t.u.left)) + ' px out of ' + desc(b));
    }
  }

  // 3. targets
  const TARGET = 'button, a[href], summary, [role="tab"], [role="button"], input, select, textarea';
  const targets = Array.from(document.body.querySelectorAll(TARGET)).filter((e) => vis(e) && !sr(e));
  for (const e of targets) {
    const r = e.getBoundingClientRect();
    if (r.width < 43.5 || r.height < 43.5) add('target', e, Math.round(r.width) + ' x ' + Math.round(r.height) + ' CSS px');
    else if (e.matches('.mbtn:not(.back)') && (r.width < 55.5 || r.height < 55.5)) add('target', e, 'a button of the touch menu is ' + Math.round(r.width) + ' x ' + Math.round(r.height) + ' CSS px, 56 x 56 or more');
  }

  // 4. safe areas: what a person reads or taps stays out of the insets (a background may go under them)
  const things = texts.map((t) => ({ el: t.el, r: t.u })).concat(targets.map((e) => ({ el: e, r: e.getBoundingClientRect() })),
    // a canvas is judged by what shows of it: an icon's two frames sit side by side and its window hides the second
    Array.from(document.body.querySelectorAll('canvas')).filter((e) => vis(e) && !sr(e)).map((e) => {
      const r = e.getBoundingClientRect();
      let L = r.left, R = r.right, T = r.top, B = r.bottom;
      for (let a = e.parentElement; a && a !== document.body; a = a.parentElement) {
        if (!clips(a)) continue;
        const c = a.getBoundingClientRect();
        L = Math.max(L, c.left); R = Math.min(R, c.right); T = Math.max(T, c.top); B = Math.min(B, c.bottom);
      }
      return { el: e, r: { left: L, right: R, top: T, bottom: B, width: R - L, height: B - T } };
    }));
  const fixedThing = (th) => inFixed(th.el);
  for (const th of things) {
    const r = th.r;
    if (safe.left > 0 && r.left < safe.left - 1 && r.right > 0) add('safe', th.el, 'left ' + Math.round(r.left) + ' is inside the ' + safe.left + ' px inset');
    if (safe.right > 0 && r.right > vw - safe.right + 1 && r.left < vw) add('safe', th.el, 'right ' + Math.round(r.right) + ' is inside the ' + safe.right + ' px inset');
    if (safe.top > 0 && r.top < safe.top - 1 && fixedThing(th)) add('safe', th.el, 'top ' + Math.round(r.top) + ' is inside the ' + safe.top + ' px inset');
    if (safe.bottom > 0 && r.bottom > vh - safe.bottom + 1 && fixedThing(th)) add('safe', th.el, 'bottom ' + Math.round(r.bottom) + ' is inside the ' + safe.bottom + ' px inset');
    if (fixedThing(th) && (r.bottom > vh + 1 || r.top < -1)) add('rail', th.el, 'a fixed thing is off the screen (' + Math.round(r.top) + '..' + Math.round(r.bottom) + ' on a ' + vh + ' px screen): it cannot be reached');
  }

  // 5. the tab bar: on the screen, and nothing behind it
  const rail = document.getElementById('rail');
  const rr = rail && vis(rail) ? rail.getBoundingClientRect() : null;
  if (rr) {
    if (rr.left < -1 || rr.right > vw + 1 || rr.top < -1 || rr.bottom > vh + 1) add('rail', rail, 'the tab bar is at ' + Math.round(rr.left) + ',' + Math.round(rr.top) + ' to ' + Math.round(rr.right) + ',' + Math.round(rr.bottom) + ' on a ' + vw + ' x ' + vh + ' screen');
    const side = rr.height > rr.width;
    const flow = things.filter((th) => !fixedThing(th));
    for (const th of flow) {
      const r = th.r, ox = Math.min(r.right, rr.right) - Math.max(r.left, rr.left), oy = Math.min(r.bottom, rr.bottom) - Math.max(r.top, rr.top);
      if (ox > 1 && oy > 1 && side && r.top < vh && r.bottom > 0) add('rail', th.el, 'under the side rail');
    }
  }
  return { issues, safe, vw, vh, scrollH: de.scrollHeight, rail: rr ? [Math.round(rr.left), Math.round(rr.top), Math.round(rr.right), Math.round(rr.bottom)] : null, flowBottom: 0 };
})`;

// the page scrolled to its end: the last thing must clear the bar and the gesture area
const AUDIT_END = `(() => {
  const vw = innerWidth, vh = innerHeight, issues = [];
  const css = (e) => getComputedStyle(e);
  const probe = document.createElement('div');
  probe.style.cssText = 'position:fixed;visibility:hidden;left:0;top:0;padding:env(safe-area-inset-bottom) 0 0 0';
  document.body.appendChild(probe);
  const bottomInset = parseFloat(css(probe).paddingTop);
  probe.remove();
  const desc = (e) => { let s = e.tagName.toLowerCase(); if (e.id) s += '#' + e.id; else if (e.className && typeof e.className === 'string') s += '.' + e.className.trim().split(/\\s+/).join('.'); return s; };
  const inFixed = (e) => { for (let a = e; a && a !== document.documentElement; a = a.parentElement) if (css(a).position === 'fixed') return true; return false; };
  const vis = (e) => e.checkVisibility({ visibilityProperty: true, opacityProperty: true }) && e.getBoundingClientRect().width > 1;
  const inScroller = (e) => { for (let a = e.parentElement; a && a !== document.body && a !== document.documentElement; a = a.parentElement) { const o = css(a).overflowY; if ((o === 'auto' || o === 'scroll') && a.scrollHeight > a.clientHeight + 1) return true; } return false; };
  scrollTo(0, document.documentElement.scrollHeight);
  const rail = document.getElementById('rail');
  const rr = rail && vis(rail) ? rail.getBoundingClientRect() : null;
  let limit = vh - bottomInset;
  if (rr && rr.width > rr.height) limit = Math.min(limit, rr.top);
  let last = null, lastB = 0;
  const tw = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  for (let n = tw.nextNode(); n; n = tw.nextNode()) {
    if (!n.nodeValue.trim()) continue;
    const p = n.parentElement;
    if (!p || p.closest('script, style, noscript, svg, .vh') || !vis(p) || inFixed(p) || inScroller(p)) continue;
    const rg = document.createRange(); rg.selectNodeContents(n);
    for (const r of rg.getClientRects()) if (r.width > 0 && r.bottom > lastB) { lastB = r.bottom; last = p; }
  }
  for (const e of document.body.querySelectorAll('button, a[href], summary, canvas')) {
    if (!vis(e) || inFixed(e) || inScroller(e) || e.closest('.vh, .sprite, .keepawake')) continue;
    const b = e.getBoundingClientRect().bottom;
    if (b > lastB) { lastB = b; last = e; }
  }
  if (last && lastB > limit + 1) issues.push({ kind: 'rail', el: desc(last), detail: 'the end of the page (' + Math.round(lastB) + ') is behind the tab bar or the gesture area (' + Math.round(limit) + ')' });
  scrollTo(0, 0);
  return issues;
})()`;

// the game's pictures at a whole number of device pixels per game pixel
const PIXELS = `(async (dpr) => {
  const issues = [], seen = new Set();
  const vis = (e) => e.checkVisibility({ visibilityProperty: true, opacityProperty: true }) && e.getBoundingClientRect().width > 0;
  const whole = (v) => Math.abs(v - Math.round(v)) < 0.03 && v >= 1;
  for (const c of document.querySelectorAll('canvas.icon, canvas.pic')) {
    if (!vis(c) || c.classList.contains('ph')) continue;
    const s = c.getBoundingClientRect().width * dpr / c.width, key = c.className + s.toFixed(2);
    if (!whole(s) && !seen.has(key)) { seen.add(key); issues.push({ kind: 'pixel', el: c.className, detail: s.toFixed(3) + ' device pixels per game pixel (' + (c.getBoundingClientRect().width).toFixed(2) + ' CSS px, dpr ' + dpr + ')' }); }
  }
  if (document.documentElement.classList.contains('has-frame')) {
    // the emulation snaps a border to whole CSS px, a console's Chrome to whole device pixels, so look at what the
    // stylesheet asks for: the width the frame's rule uses, laid out on a probe
    const sheet = await (await fetch('/app.css')).text();
    const m = /has-frame[^{]*\{[^}]*?border:\s*([^;]*?);/.exec(sheet), width = m ? m[1] : '';
    const probe = document.createElement('div'), w = (width.match(/(var\([^)]*\)|[\d.]+px)/) || [''])[0];
    probe.style.cssText = 'position:fixed;visibility:hidden;height:1px;width:' + (w || '0px');
    document.body.appendChild(probe);
    const b = probe.getBoundingClientRect().width, s = b * dpr / 8;
    probe.remove();
    if (!whole(s)) issues.push({ kind: 'pixel', el: 'the window frame', detail: s.toFixed(3) + ' device pixels per game pixel (border ' + b.toFixed(2) + ' CSS px, dpr ' + dpr + ')' });
  }
  return issues;
})`;

/* ---- the run ---- */
const UA = 'Mozilla/5.0 (Linux; Android 16; SM-S918B) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Mobile Safari/537.36';
const UA_DESKTOP = 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Safari/537.36';
const results = [];
let cases = 0;
if (opt.shots) mkdirSync(opt.shots, { recursive: true });
await startMocks();
const t0 = Date.now();

for (const vp of wanted) {
  await send('Emulation.setDeviceMetricsOverride', {
    width: vp.w, height: vp.h, deviceScaleFactor: vp.dpr, mobile: !vp.desktop,
    screenWidth: vp.w, screenHeight: vp.h, screenOrientation: { type: vp.w > vp.h ? 'landscapePrimary' : 'portraitPrimary', angle: vp.w > vp.h ? 90 : 0 },
  });
  await send('Emulation.setSafeAreaInsetsOverride', { insets: vp.insets });
  await send('Emulation.setTouchEmulationEnabled', vp.desktop ? { enabled: false } : { enabled: true, maxTouchPoints: 5 });
  await send('Emulation.setUserAgentOverride', { userAgent: vp.desktop ? UA_DESKTOP : UA });
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: 'light' }, { name: 'prefers-reduced-motion', value: 'reduce' }] });
  for (const st of opt.states) {
    const { port } = mocks.get(st), S = STATES[st], artOff = opt.art === 'off' || S.art === 'off';
    // the storage of a phone that has paired holds a token (the mock does not look at it on a GET); one that has not holds none
    const tokenSrc = S.token ? `try { localStorage.setItem('companion.tok', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'); localStorage.setItem('companion.n', '0'); } catch (e) { /* no storage */ }`
      : `try { localStorage.removeItem('companion.tok'); } catch (e) { /* no storage */ }`;
    const { identifier } = await send('Page.addScriptToEvaluateOnNewDocument', { source: tokenSrc });
    await send('Page.navigate', { url: `http://127.0.0.1:${port}/?theme=day${artOff ? '&art=off' : ''}` });
    let ready = false;
    for (let i = 0; i < 80 && !ready; i++) {
      await sleep(100);
      try { ready = await evaluate(`!!document.body && !document.body.classList.contains('nodata') && document.fonts.status === 'loaded' && !!document.querySelector('.mon, .plate, .tcard, .where')${S.wait ? ` && !!document.querySelector(${JSON.stringify(S.wait)})` : ''}`); } catch { /* still loading */ }
    }
    await send('Page.removeScriptToEvaluateOnNewDocument', { identifier });
    if (!ready) { results.push({ name: `${vp.name}/${st}`, issues: [{ kind: 'load', el: 'page', detail: 'the page did not paint the game' }] }); continue; }
    await sleep(artOff ? 300 : 900); // the pictures
    if (vp.text) { await evaluate(`${SCALE_TEXT}(${vp.text})`); await evaluate(`window.dispatchEvent(new Event('resize'))`); await sleep(250); await evaluate(`window.dispatchEvent(new Event('resize'))`); await sleep(150); }
    if (opt.eval) console.log(`${vp.name}/${st}: ${JSON.stringify(await evaluate(opt.eval))}`);
    for (const tab of STATES[st].tabs) {
      const name = `${vp.name}/${st}/${tab}`;
      cases++;
      await evaluate(`(() => { document.getElementById('t-${tab}').click(); window.scrollTo(0, 0); })()`);
      await sleep(tab === 'map' ? 700 : 280); // the map's picture is fetched when its tab first opens
      if (tab === 'party') await evaluate(`(() => { const s = document.querySelector('details.mon:not(.egg) > summary'); if (s && !s.parentElement.open) s.click(); })()`), await sleep(300);
      let issues = [];
      try {
        const a = await evaluate(`${AUDIT}(${vp.dpr})`);
        issues = a.issues.concat(await evaluate(`${PIXELS}(${vp.dpr})`));
        issues = issues.concat(await evaluate(AUDIT_END));
        await sleep(60);
      } catch (e) { issues.push({ kind: 'load', el: 'audit', detail: String(e.message || e).slice(0, 200) }); }
      if (opt.shots && (!opt.shotOnly || opt.shotOnly.test(name))) {
        await evaluate('window.scrollTo(0, 0)');
        const r = await send('Page.captureScreenshot', { format: 'png' });
        const file = join(opt.shots, `${name.replace(/\//g, '--')}.png`);
        writeFileSync(file, Buffer.from(r.data, 'base64'));
      }
      results.push({ name, issues });
    }
  }
}

/* ---- the report ---- */
const failing = results.filter((r) => r.issues.length);
const byKind = {};
for (const r of results) for (const i of r.issues) byKind[i.kind] = (byKind[i.kind] || 0) + 1;
const seenMsg = new Set();
for (const r of failing) {
  const lines = [];
  for (const i of r.issues) {
    const k = `${i.kind}|${i.el}|${i.detail}`;
    if (lines.length < 6 && !seenMsg.has(`${r.name.split('/')[0]}|${k}`)) { seenMsg.add(`${r.name.split('/')[0]}|${k}`); lines.push(`    ${i.kind.padEnd(8)} ${i.el}: ${i.detail}`); }
  }
  if (lines.length) console.log(`FAIL ${r.name} (${r.issues.length})\n${lines.join('\n')}`);
}
console.log(`layout: ${cases} cases on ${wanted.length} viewports in ${Math.round((Date.now() - t0) / 1000)} s, ${failing.length} cases with a problem` +
  (Object.keys(byKind).length ? ` (${Object.entries(byKind).map(([k, n]) => `${k} ${n}`).join(', ')})` : ''));
if (consoleProblems.length) console.log(`console errors:\n${consoleProblems.slice(0, 5).join('\n')}`);
if (opt.json) writeFileSync(opt.json, JSON.stringify(results, null, 1));
await cleanup();
const bad = failing.length > 0 || consoleProblems.length > 0;
if (opt.expectFail) { console.log(bad ? 'PASS the check fails on this page, as it must' : 'FAIL the check passed on a page it must fail'); process.exit(bad ? 0 : 1); }
console.log(bad ? 'FAIL layout' : 'PASS layout');
process.exit(bad ? 1 : 0);
