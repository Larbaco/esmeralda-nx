/* The companion page (docs/COMPANION.md). Plain JS, ES2017, no libraries, no
   external requests. It paints the snapshot the game serves (section 4.1) and
   nothing else: every game name (species, move, item, type, map, ability,
   nature) comes from the snapshot as is; the page's own words are in STR.
   The page holds no game art and no game text list. Names from the snapshot
   are only ever put in with textContent. */
(function () {
  'use strict';

  const SUPPORTED_V = 1;
  const TABS = ['party', 'battle', 'where', 'trainer', 'bag'];
  const POCKETS = ['items', 'balls', 'tms', 'berries', 'key'];
  const STAT_KEYS = ['atk', 'def', 'spa', 'spd', 'spe'];
  const IVEV_KEYS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
  const EFF_SYMBOL = { 0: '=', 1: '▲', 2: '▼', 3: '✕', 4: '◆' };

  /* ---- every word of the page's own, English and Brazilian Portuguese ---- */
  const STR = {
    en: {
      title: 'Companion',
      tabs: { party: 'Party', battle: 'Battle', where: 'Where', trainer: 'Trainer', bag: 'Bag' },
      net: {
        connecting: 'Connecting to the game…',
        retry: 'Connection lost. Reconnecting…',
        down: 'Game not reachable. Check that it is running and that this device is on the same Wi-Fi.',
        ok: 'Connected'
      },
      waiting: 'Waiting for the game…',
      noGame: 'No game running',
      noGameHint: 'Start or continue a game and it will show up here.',
      update: 'Update the page',
      updateHint: 'The game sends a newer data format than this page understands. Reload the page to get the new one.',
      lv: 'Lv.', hp: 'HP', egg: 'Egg', fainted: 'Fainted', male: 'Male', female: 'Female',
      status: { SLP: 'Asleep', PSN: 'Poisoned', PAR: 'Paralyzed', BRN: 'Burned', FRZ: 'Frozen' },
      item: 'Item', ability: 'Ability', nature: 'Nature', moves: 'Moves', pp: 'PP',
      stats: 'Stats', ivs: 'IVs', evs: 'EVs',
      stat: { atk: 'Attack', def: 'Defense', spa: 'Sp. Atk', spd: 'Sp. Def', spe: 'Speed' },
      statShort: { hp: 'HP', atk: 'Atk', def: 'Def', spa: 'SpA', spd: 'SpD', spe: 'Spe' },
      party: { empty: 'No Pokémon in the party yet.', none: 'No party data yet.' },
      battle: {
        wild: 'Wild battle', trainer: 'Trainer battle', safari: 'Safari Zone', other: 'Battle',
        double: 'Double battle', foe: 'Foe', you: 'Your Pokémon',
        foeWait: 'Waiting for the foe to appear…', none: 'Not in a battle.'
      },
      eff: { 0: 'Neutral', 1: 'Super effective', 2: 'Not very effective', 3: 'No effect', 4: 'Status move' },
      where: { here: 'You are in', unknown: 'Unknown place' },
      trainer: {
        none: 'No trainer data yet.', id: 'ID', money: 'Money', badges: 'Badges', play: 'Play time',
        dex: 'Pokédex', seen: 'Seen', owned: 'Owned', badge: 'Badge', earned: 'earned', notEarned: 'not earned'
      },
      bag: {
        pockets: { items: 'Items', balls: 'Poké Balls', tms: 'TMs & HMs', berries: 'Berries', key: 'Key Items' },
        empty: 'Nothing here.', none: 'No bag data yet.',
        truncated: 'The bag is too big to send live, so it is left out.'
      },
      theme: { label: 'Theme', auto: 'Auto', light: 'Light', dark: 'Dark' }
    },
    'pt-BR': {
      title: 'Segunda tela',
      tabs: { party: 'Equipe', battle: 'Batalha', where: 'Local', trainer: 'Treinador', bag: 'Mochila' },
      net: {
        connecting: 'Conectando ao jogo…',
        retry: 'Conexão perdida. Reconectando…',
        down: 'Jogo inacessível. Confira se ele está aberto e se este aparelho está na mesma rede Wi-Fi.',
        ok: 'Conectado'
      },
      waiting: 'Aguardando o jogo…',
      noGame: 'Nenhum jogo em andamento',
      noGameHint: 'Inicie ou continue um jogo e ele aparece aqui.',
      update: 'Atualize a página',
      updateHint: 'O jogo envia um formato de dados mais novo do que esta página entende. Recarregue a página para obter a nova.',
      lv: 'Nv.', hp: 'HP', egg: 'Ovo', fainted: 'Desmaiado', male: 'Macho', female: 'Fêmea',
      status: { SLP: 'Dormindo', PSN: 'Envenenado', PAR: 'Paralisado', BRN: 'Queimado', FRZ: 'Congelado' },
      item: 'Item', ability: 'Habilidade', nature: 'Natureza', moves: 'Golpes', pp: 'PP',
      stats: 'Atributos', ivs: 'IVs', evs: 'EVs',
      stat: { atk: 'Ataque', def: 'Defesa', spa: 'At. Esp.', spd: 'Def. Esp.', spe: 'Velocid.' },
      statShort: { hp: 'HP', atk: 'Atq', def: 'Def', spa: 'AtE', spd: 'DfE', spe: 'Vel' },
      party: { empty: 'Nenhum Pokémon na equipe ainda.', none: 'Sem dados da equipe ainda.' },
      battle: {
        wild: 'Batalha selvagem', trainer: 'Batalha contra treinador', safari: 'Zona Safari', other: 'Batalha',
        double: 'Batalha dupla', foe: 'Oponente', you: 'Seus Pokémon',
        foeWait: 'Aguardando o oponente aparecer…', none: 'Fora de batalha.'
      },
      eff: { 0: 'Neutro', 1: 'Super eficaz', 2: 'Pouco eficaz', 3: 'Sem efeito', 4: 'Golpe de status' },
      where: { here: 'Você está em', unknown: 'Local desconhecido' },
      trainer: {
        none: 'Sem dados do treinador ainda.', id: 'ID', money: 'Dinheiro', badges: 'Insígnias',
        play: 'Tempo de jogo', dex: 'Pokédex', seen: 'Vistos', owned: 'Capturados', badge: 'Insígnia',
        earned: 'conquistada', notEarned: 'não conquistada'
      },
      bag: {
        pockets: { items: 'Itens', balls: 'Poké Bolas', tms: 'MTs e MOs', berries: 'Frutas', key: 'Itens-chave' },
        empty: 'Nada aqui.', none: 'Sem dados da mochila ainda.',
        truncated: 'A mochila é grande demais para ser enviada ao vivo, então ficou de fora.'
      },
      theme: { label: 'Tema', auto: 'Auto', light: 'Claro', dark: 'Escuro' }
    }
  };

  /* ---- small helpers ---- */
  const $ = (id) => document.getElementById(id);
  const isObj = (x) => x !== null && typeof x === 'object' && !Array.isArray(x);
  const list = (x) => (Array.isArray(x) ? x : []);
  const int = (x, d) => (typeof x === 'number' && isFinite(x) ? Math.trunc(x) : d);
  const text = (x) => (typeof x === 'string' ? x : typeof x === 'number' ? String(x) : '');
  const clamp = (n, lo, hi) => Math.max(lo, Math.min(hi, n));
  const safe = (fn) => { try { fn(); } catch (e) { if (window.console) console.error(e); } };

  function put(el, kids) {
    if (kids == null || kids === false) return;
    if (Array.isArray(kids)) { kids.forEach((k) => put(el, k)); return; }
    el.appendChild(typeof kids === 'object' ? kids : document.createTextNode(String(kids)));
  }
  function h(tag, cls, kids) {
    const el = document.createElement(tag);
    if (cls) el.className = cls;
    put(el, kids);
    return el;
  }
  function clear(el) { while (el.firstChild) el.removeChild(el.firstChild); }

  /* ---- state ---- */
  const params = new URLSearchParams(location.search);
  const ui = {
    snap: null, lang: /^pt/i.test(navigator.language || '') ? 'pt-BR' : 'en',
    tab: 'party', prevTab: 'party', auto: false, explicitTab: false,
    pocket: 'items', theme: 'auto', frame: 0,
    open: new Set(), sigs: {}, stores: { party: new Map(), foe: new Map(), you: new Map() },
    versionBad: false
  };
  const net = { fails: 0, live: false, es: null, timer: null, gen: 0, hiddenAt: 0 };
  const panels = {};
  const lang = () => STR[ui.lang];

  // A GET that gives up after 4 s (a game that hangs must not stall the page) and is never cached.
  function fetchBody(url, kind) {
    const ctl = window.AbortController ? new AbortController() : null;
    const timer = setTimeout(() => { if (ctl) ctl.abort(); }, 4000);
    return fetch(url, { cache: 'no-store', signal: ctl ? ctl.signal : undefined })
      .then((r) => { if (!r.ok) throw new Error('http ' + r.status); return r[kind](); })
      .then((v) => { clearTimeout(timer); return v; }, (e) => { clearTimeout(timer); throw e; });
  }

  /* ---- icons: 32 B palette + two 4bpp 32x32 frames, drawn on a canvas, kept in memory only ---- */
  const iconData = new Map(); // id -> [ImageData, ImageData]
  const iconLoading = new Map(); // id -> Promise
  const iconFailed = new Map(); // id -> time of the last failure
  let scratch = null;
  let iconChain = Promise.resolve();

  function decodeIcon(buf) {
    if (buf.byteLength < 1056) throw new Error('short icon');
    const b = new Uint8Array(buf);
    const pal = [];
    for (let i = 0; i < 16; i++) {
      const c = b[2 * i] | (b[2 * i + 1] << 8);
      const r = c & 31, g = (c >> 5) & 31, bl = (c >> 10) & 31;
      pal.push([(r << 3) | (r >> 2), (g << 3) | (g >> 2), (bl << 3) | (bl >> 2)]);
    }
    scratch = scratch || document.createElement('canvas').getContext('2d');
    const frames = [];
    for (let f = 0; f < 2; f++) {
      const img = scratch.createImageData(32, 32);
      const base = 32 + 512 * f;
      for (let ty = 0; ty < 4; ty++) {
        for (let tx = 0; tx < 4; tx++) {
          for (let y = 0; y < 8; y++) {
            for (let x = 0; x < 8; x++) {
              const byte = b[base + (ty * 4 + tx) * 32 + y * 4 + (x >> 1)];
              const ix = x & 1 ? byte >> 4 : byte & 15;
              if (ix === 0) continue; // transparent
              const p = ((ty * 8 + y) * 32 + tx * 8 + x) * 4;
              img.data[p] = pal[ix][0]; img.data[p + 1] = pal[ix][1]; img.data[p + 2] = pal[ix][2]; img.data[p + 3] = 255;
            }
          }
        }
      }
      frames.push(img);
    }
    return frames;
  }

  function loadIcon(id) {
    if (iconData.has(id)) return Promise.resolve(iconData.get(id));
    if (iconLoading.has(id)) return iconLoading.get(id);
    if (Date.now() - (iconFailed.get(id) || 0) < 15000) return Promise.resolve(null);
    // one at a time: the game serves four clients at once and the event stream is one of them
    const p = iconChain
      .then(() => fetchBody('/api/icon/' + id, 'arrayBuffer'))
      .then((buf) => { const fr = decodeIcon(buf); iconData.set(id, fr); iconLoading.delete(id); return fr; })
      .catch(() => { iconLoading.delete(id); iconFailed.set(id, Date.now()); return null; });
    iconLoading.set(id, p);
    iconChain = p;
    return p;
  }

  function drawIcon(canvas) {
    const fr = iconData.get(+canvas.dataset.icon);
    if (fr) { canvas.classList.remove('broken'); canvas.getContext('2d').putImageData(fr[ui.frame], 0, 0); }
  }
  function fillIcon(canvas) {
    const id = +canvas.dataset.icon;
    if (id < 0) { canvas.classList.add('broken'); return; }
    loadIcon(id).then((fr) => { if (fr) drawIcon(canvas); else canvas.classList.add('broken'); });
  }
  function icon(id) {
    const c = document.createElement('canvas');
    c.width = 32; c.height = 32; c.className = 'icon';
    c.setAttribute('aria-hidden', 'true');
    c.dataset.icon = int(id, -1);
    if (iconData.has(+c.dataset.icon)) drawIcon(c); else fillIcon(c);
    return h('div', 'ico', c);
  }

  let ticks = 0;
  setInterval(() => {
    if (document.hidden) return;
    ticks++;
    const still = window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches;
    if (!still) ui.frame ^= 1;
    document.querySelectorAll('.panel:not([hidden]) canvas.icon').forEach((c) => {
      if (c.classList.contains('broken')) { if (ticks % 10 === 0) fillIcon(c); } else if (!still) drawIcon(c);
    });
  }, 500);

  /* ---- pieces ---- */
  function typeChip(id, types) {
    const i = int(id, -1);
    return h('span', 'chip t' + (i >= 0 && i <= 17 ? i : 9), typeof types[i] === 'string' ? types[i] : '?');
  }
  function statusChip(code, L) {
    const c = text(code);
    if (!c) return null;
    return h('span', 'chip st st-' + c.replace(/[^A-Z]/g, ''), L.status[c] || c);
  }
  function faintChip(L) { return h('span', 'chip st st-fnt', L.fainted); }
  function genderEl(g, L) {
    if (g !== 'M' && g !== 'F') return null;
    const el = h('span', 'gen ' + (g === 'M' ? 'gen-m' : 'gen-f'), g === 'M' ? '♂' : '♀');
    el.setAttribute('role', 'img');
    el.setAttribute('aria-label', g === 'M' ? L.male : L.female);
    return el;
  }
  // The game's own bar: HP scaled to 48 steps (never 0 while alive); green above 24, yellow above 9.
  function barColor(steps) { return steps > 24 ? 'g' : steps > 9 ? 'y' : 'r'; }
  function hpLine(L, steps, numbers) {
    const fill = h('i', 'fill ' + barColor(steps));
    fill.style.width = clamp(steps, 0, 48) / 48 * 100 + '%';
    const track = h('span', 'track', fill);
    track.setAttribute('role', 'img');
    track.setAttribute('aria-label', L.hp);
    return h('div', 'hp', [h('span', 'lab', L.hp), track, numbers ? h('span', 'num', numbers) : null]);
  }
  const hpText = (m) => (typeof m.hp === 'number' && typeof m.max === 'number' ? int(m.hp, 0) + '/' + int(m.max, 0) : null);
  function scaled(hp, max) { return hp <= 0 || max <= 0 ? 0 : Math.max(1, Math.floor(hp * 48 / max)); }

  function effMarks(eff, foes, L) {
    if (!Array.isArray(eff)) return null;
    const codes = eff.map((raw) => int(raw, -1));
    const known = codes.filter((c) => c in EFF_SYMBOL);
    if (!known.length) return null;
    const same = known.every((c) => c === known[0]);
    const wrap = h('div', 'effs');
    (same ? [known[0]] : codes).forEach((c, i) => {
      if (!(c in EFF_SYMBOL)) return;
      const sym = h('span', '', EFF_SYMBOL[c]);
      sym.setAttribute('aria-hidden', 'true');
      // different answers for two foes: name the foe; the same answer is said once
      const who = !same && foes.length > 1 && foes[i] ? h('small', '', '· ' + text(foes[i].name)) : null;
      wrap.appendChild(h('span', 'eff eff-' + c, [sym, L.eff[c], who]));
    });
    return wrap;
  }

  function moveRow(m, types, L, foes) {
    const pp = int(m.pp, -1), max = int(m.max, -1);
    const cls = pp === 0 ? ' zero' : pp > 0 && max > 0 && pp * 4 <= max ? ' low' : '';
    const li = h('li', 'move', [
      typeChip(m.t, types), h('span', 'mname', text(m.n)),
      pp < 0 ? null : h('span', 'pp' + cls, L.pp + ' ' + pp + (max > 0 ? '/' + max : ''))
    ]);
    const effs = effMarks(m.eff, foes, L);
    if (effs) li.appendChild(effs);
    return li;
  }

  function nameLines(m, L, withChevron) {
    const name = text(m.name), nick = text(m.nick) || name;
    return [
      h('div', 'l1', [
        h('span', 'nick', nick), genderEl(m.gender, L), typeof m.lv === 'number' ? h('span', 'lv', L.lv + ' ' + int(m.lv, 0)) : null,
        withChevron ? h('span', 'chev', '▾') : null
      ]),
      name && name !== nick ? h('div', 'l2', name) : null
    ];
  }

  /* ---- party ---- */
  function ivEvTable(m, L) {
    const rows = [['ivs', L.ivs], ['evs', L.evs]].filter((r) => isObj(m[r[0]]));
    if (!rows.length) return null;
    const head = h('tr', '', [h('th', '', '')].concat(IVEV_KEYS.map((k) => h('th', '', L.statShort[k]))));
    const body = rows.map((r) => h('tr', '', [h('td', '', r[1])].concat(
      IVEV_KEYS.map((k) => h('td', '', int(m[r[0]][k], '–'))))));
    return h('table', 'ive', [h('thead', '', head), h('tbody', '', body)]);
  }

  function partyCard(m, types, L) {
    const key = 'p' + int(m.slot, 0);
    if (m.egg === true) {
      return h('div', 'card egg', h('div', 'sum', [icon(m.icon), h('div', 'main', h('div', 'l1', h('span', 'nick', L.egg)))]));
    }
    const hp = int(m.hp, 0), max = int(m.max, 0), down = max > 0 && hp <= 0;
    const item = text(m.item);
    const sum = h('summary', '', h('div', 'sum', [icon(m.icon), h('div', 'main', [
      nameLines(m, L, true),
      hpLine(L, scaled(hp, max), hpText(m)),
      h('div', 'chips row', [
        down ? faintChip(L) : statusChip(m.status, L),
        list(m.types).map((t) => typeChip(t, types)),
        item ? h('span', 'chip item', L.item + ': ' + item) : null
      ])
    ])]));
    const stats = isObj(m.stats) ? h('div', null, [h('h4', '', L.stats), h('div', 'stats',
      STAT_KEYS.map((k) => h('div', '', [h('b', '', L.stat[k]), h('span', '', int(m.stats[k], '–'))])))]) : null;
    const moves = list(m.moves).length ? h('div', null, [h('h4', '', L.moves),
      h('ul', 'moves', list(m.moves).map((mv) => moveRow(mv, types, L, [])))]) : null;
    const facts = h('dl', 'facts', [
      h('dt', '', L.ability), h('dd', '', text(m.ability) || '–'),
      h('dt', '', L.nature), h('dd', '', text(m.nature) || '–')
    ]);
    const ive = ivEvTable(m, L);
    const det = h('details', 'card mon' + (down ? ' fainted' : ''), [sum, h('div', 'detail', [facts, stats, moves, ive])]);
    det.open = ui.open.has(key);
    det.addEventListener('toggle', () => { if (det.open) ui.open.add(key); else ui.open.delete(key); });
    return det;
  }

  /* Rebuild only the cards whose data changed, so a tap is not lost to a repaint. */
  function reconcile(parent, store, items) {
    const keep = new Set(items.map((it) => it.key));
    store.forEach((rec, key) => { if (!keep.has(key)) { rec.el.remove(); store.delete(key); } });
    const els = items.map((it) => {
      let rec = store.get(it.key);
      if (!rec || rec.sig !== it.sig) {
        const el = it.build();
        if (rec && rec.el.parentNode === parent) parent.replaceChild(el, rec.el);
        rec = { sig: it.sig, el };
        store.set(it.key, rec);
      }
      return rec.el;
    });
    const now = Array.prototype.slice.call(parent.children);
    if (now.length !== els.length || els.some((el, i) => el !== now[i])) els.forEach((el) => parent.appendChild(el));
  }

  function paintParty(s, L) {
    const p = panels.party;
    const party = Array.isArray(s.party) ? s.party : null;
    const types = list(s.types), tsig = ui.lang + JSON.stringify(types);
    reconcile(p.grid, ui.stores.party, list(party).filter(isObj).map((m) => ({
      key: 'p' + int(m.slot, 0), sig: tsig + JSON.stringify(m), build: () => partyCard(m, types, L)
    })));
    p.note.textContent = party === null ? L.party.none : party.length ? '' : L.party.empty;
    p.note.hidden = !p.note.textContent;
  }

  /* ---- battle ---- */
  function youCard(b, types, foes, L) {
    const hp = int(b.hp, 0), max = int(b.max, 0), down = max > 0 && hp <= 0;
    return h('div', 'card btl' + (down ? ' fainted' : ''), [
      icon(b.icon),
      h('div', 'main', [
        nameLines(b, L, false), hpLine(L, scaled(hp, max), hpText(b)),
        h('div', 'chips row', down ? faintChip(L) : statusChip(b.status, L))
      ]),
      h('ul', 'moves', list(b.moves).map((m) => moveRow(m, types, L, foes)))
    ]);
  }
  function foeCard(f, types, L) {
    const bar = clamp(int(f.bar, 0), 0, 48);
    return h('div', 'card btl' + (bar === 0 ? ' fainted' : ''), [
      icon(f.icon),
      h('div', 'main', [
        nameLines(f, L, false), hpLine(L, bar, null),
        h('div', 'chips row', [
          bar === 0 ? faintChip(L) : statusChip(f.status, L),
          list(f.types).map((t) => typeChip(t, types))
        ])
      ])
    ]);
  }

  function paintBattle(s, L) {
    const p = panels.battle, b = isObj(s.battle) ? s.battle : null;
    p.none.textContent = L.battle.none;
    p.none.hidden = !!b;
    p.body.hidden = !b;
    if (!b) return;
    const types = list(s.types), tsig = ui.lang + JSON.stringify(types);
    const foes = list(b.foe).filter(isObj), you = list(b.you).filter(isObj);
    clear(p.kinds);
    p.kinds.appendChild(h('span', 'chip kind', L.battle[b.kind] ? L.battle[b.kind] : L.battle.other));
    if (b.double === true) p.kinds.appendChild(h('span', 'chip kind', L.battle.double));
    p.foeHead.textContent = L.battle.foe;
    p.youHead.textContent = L.battle.you;
    reconcile(p.foes, ui.stores.foe, foes.map((f, i) => ({
      key: 'f' + i, sig: tsig + JSON.stringify(f), build: () => foeCard(f, types, L)
    })));
    p.wait.textContent = L.battle.foeWait;
    p.wait.hidden = foes.length > 0;
    const foeNames = JSON.stringify(foes.map((f) => f.name));
    reconcile(p.you, ui.stores.you, you.map((m, i) => ({
      key: 'y' + i, sig: tsig + foeNames + JSON.stringify(m), build: () => youCard(m, types, foes, L)
    })));
  }

  /* ---- where, trainer, bag: small, rebuilt when their data changes ---- */
  function sync(name, key, build) {
    const sig = ui.lang + JSON.stringify(key);
    if (ui.sigs[name] === sig) return;
    ui.sigs[name] = sig;
    clear(panels[name]);
    build(panels[name]);
  }
  const pad2 = (n) => (n < 10 ? '0' : '') + n;
  function num(n) {
    try { return n.toLocaleString(ui.lang === 'pt-BR' ? 'pt-BR' : 'en-US'); } catch (e) { return String(n); }
  }

  function paintWhere(s, L) {
    const map = isObj(s.where) ? text(s.where.map) : '';
    sync('where', map, (p) => p.appendChild(h('div', 'card where', [
      h('div', 'lab', L.where.here), h('div', 'map', map || L.where.unknown)])));
  }

  function paintTrainer(s, L) {
    const t = isObj(s.trainer) ? s.trainer : null;
    sync('trainer', t, (p) => {
      if (!t) { p.appendChild(h('p', 'empty', L.trainer.none)); return; }
      const badges = list(t.badges).slice(0, 8);
      while (badges.length < 8) badges.push(0);
      const earned = badges.filter((b) => b).length;
      const play = list(t.play);
      const cards = [h('div', 'card', [
        h('div', 'who', [h('span', 'name', text(t.name)), genderEl(t.gender, L),
          h('span', 'tid', L.trainer.id + ' ' + String(int(t.id, 0)).padStart(5, '0'))]),
        h('div', 'kv', [
          h('div', '', [h('div', 'k', L.trainer.money), h('div', 'v', num(int(t.money, 0)))]),
          play.length === 3 ? h('div', '', [h('div', 'k', L.trainer.play),
            h('div', 'v', int(play[0], 0) + ':' + pad2(int(play[1], 0)) + ':' + pad2(int(play[2], 0)))]) : null
        ])
      ]), h('div', 'card', [
        h('div', 'k', L.trainer.badges + ' ' + earned + '/8'),
        h('div', 'badges', badges.map((on, i) => {
          const el = h('span', 'badge' + (on ? ' on' : ''), String(i + 1));
          el.setAttribute('role', 'img');
          el.setAttribute('aria-label', L.trainer.badge + ' ' + (i + 1) + ': ' + (on ? L.trainer.earned : L.trainer.notEarned));
          return el;
        }))
      ])];
      if (isObj(t.dex)) {
        cards.push(h('div', 'card', [h('div', 'k', L.trainer.dex), h('div', 'kv', [
          h('div', '', [h('div', 'sub', L.trainer.seen), h('div', 'v', int(t.dex.seen, 0))]),
          h('div', '', [h('div', 'sub', L.trainer.owned), h('div', 'v', int(t.dex.owned, 0))])])]));
      }
      p.appendChild(h('div', 'tc', cards));
    });
  }

  function paintBag(s, L) {
    const bag = isObj(s.bag) ? s.bag : null, cut = s.truncated === true;
    sync('bag', [bag, cut, ui.pocket], (p) => {
      const wrap = h('div', 'bagwrap');
      if (cut) wrap.appendChild(h('p', 'notice', L.bag.truncated));
      if (!bag) {
        if (!cut) wrap.appendChild(h('p', 'empty', L.bag.none));
        p.appendChild(wrap);
        return;
      }
      const tabs = h('div', 'pockets', POCKETS.map((k) => {
        const b = h('button', 'pk', [h('span', '', L.bag.pockets[k]), h('span', 'n', String(list(bag[k]).length))]);
        b.type = 'button';
        b.dataset.pocket = k;
        b.setAttribute('role', 'tab');
        b.setAttribute('aria-selected', String(k === ui.pocket));
        return b;
      }));
      tabs.setAttribute('role', 'tablist');
      const rows = list(bag[ui.pocket]).filter(isObj);
      wrap.appendChild(tabs);
      wrap.appendChild(rows.length ? h('ul', 'items', rows.map((r) => h('li', '', [
        h('span', 'iname', [text(r.n), r.mv ? h('span', 'mv', text(r.mv)) : null]),
        r.q == null ? null : h('span', 'iq', '×' + int(r.q, 0))
      ]))) : h('p', 'empty', L.bag.empty));
      p.appendChild(wrap);
    });
  }

  /* ---- shell: labels, tabs, messages ---- */
  function paintTab(name) {
    const s = ui.snap, L = lang();
    if (!s) return;
    if (name === 'party') paintParty(s, L);
    else if (name === 'battle') paintBattle(s, L);
    else if (name === 'where') paintWhere(s, L);
    else if (name === 'trainer') paintTrainer(s, L);
    else if (name === 'bag') paintBag(s, L);
  }

  function paintShell() {
    const L = lang(), s = ui.snap;
    document.documentElement.lang = ui.lang;
    document.title = L.title;
    $('title').textContent = L.title;
    TABS.forEach((t) => {
      const b = $('t-' + t);
      b.textContent = L.tabs[t];
      b.setAttribute('aria-selected', String(t === ui.tab));
      $('p-' + t).hidden = t !== ui.tab;
    });
    $('t-battle').classList.toggle('live', !!s && s.scene === 'battle');
    $('theme').textContent = L.theme.label + ': ' + L.theme[ui.theme];
    let title = '', hint = '', showData = false;
    if (ui.versionBad) { title = L.update; hint = L.updateHint; }
    else if (!s) title = L.waiting;
    else if (s.scene === 'title') { title = L.noGame; hint = L.noGameHint; }
    else showData = true;
    $('msg-title').textContent = title;
    $('msg-hint').textContent = hint;
    $('msg').hidden = showData;
    document.body.classList.toggle('nodata', !showData);
    TABS.forEach((t) => { if (!showData) $('p-' + t).hidden = true; });
  }

  function paintNet() {
    const L = lang();
    const state = net.fails >= 3 ? 'down' : net.live ? 'live' : ui.snap ? 'retry' : 'connecting';
    const kinds = { connecting: 'info', retry: 'warn', down: 'err' };
    const banner = $('banner');
    banner.hidden = state === 'live';
    banner.className = 'banner ' + (kinds[state] || '');
    banner.textContent = state === 'live' ? '' : L.net[state];
    const dot = $('dot');
    dot.className = 'dot ' + (state === 'live' ? 'live' : state === 'down' ? 'down' : state === 'retry' ? 'retry' : 'idle');
    dot.setAttribute('aria-label', state === 'live' ? L.net.ok : L.net[state]);
    dot.title = dot.getAttribute('aria-label');
    document.body.classList.toggle('stale', state === 'down');
  }

  function paintAll() {
    safe(paintShell);
    if (ui.snap && !ui.versionBad) safe(() => paintTab(ui.tab));
    safe(paintNet);
  }

  function showTab(name, byUser) {
    if (TABS.indexOf(name) < 0) return;
    if (byUser && name !== ui.tab) ui.auto = false;
    ui.tab = name;
    paintAll();
    if (byUser) window.scrollTo(0, 0);
  }

  // The Battle tab opens when a battle starts and the page goes back when it ends,
  // unless the user picked a tab in between.
  function autoTab(was, now) {
    if (now === 'battle' && was !== 'battle') {
      if (ui.tab !== 'battle' && !(was === null && ui.explicitTab)) {
        ui.prevTab = ui.tab; ui.tab = 'battle'; ui.auto = true;
      }
    } else if (was === 'battle' && now !== 'battle') {
      if (ui.auto && ui.tab === 'battle') ui.tab = ui.prevTab;
      ui.auto = false;
    }
  }

  function apply(s) {
    if (!isObj(s)) return;
    if (Math.floor(Number(s.v)) !== SUPPORTED_V) { ui.versionBad = true; paintAll(); return; }
    ui.versionBad = false;
    const was = ui.snap ? ui.snap.scene : null;
    ui.snap = s; // a seq that went backwards is a restarted game: it is painted like any other
    ui.lang = s.lang === 'pt-BR' ? 'pt-BR' : 'en';
    autoTab(was, s.scene);
    paintAll();
  }

  /* ---- connection: first paint from /api/state, then SSE; polling when SSE keeps failing ---- */
  const getState = () => fetchBody('/api/state', 'json');

  function stop() {
    net.gen++;
    clearTimeout(net.timer);
    if (net.es) { net.es.close(); net.es = null; }
  }

  function poll() {
    stop();
    const gen = net.gen;
    const tick = () => {
      getState().then((s) => {
        if (gen !== net.gen) return;
        net.fails = 0; net.live = true;
        safe(() => apply(s));
      }, () => {
        if (gen !== net.gen) return;
        net.fails++; net.live = false;
        paintNet();
      }).then(() => { if (gen === net.gen) net.timer = setTimeout(tick, 1000); });
    };
    tick();
  }

  function openStream() {
    const es = new EventSource('/api/events');
    net.es = es;
    es.onopen = () => { if (es !== net.es) return; net.fails = 0; net.live = true; paintNet(); };
    es.onmessage = (e) => {
      if (es !== net.es) return;
      net.fails = 0; net.live = true;
      let s = null;
      try { s = JSON.parse(e.data); } catch (err) { return; }
      safe(() => apply(s));
    };
    es.onerror = () => {
      if (es !== net.es) return;
      net.fails++; net.live = false;
      paintNet();
      if (net.fails >= 3) { poll(); return; }
      if (es.readyState === 2) { // refused (503, 403): the browser will not retry by itself
        es.close();
        const gen = net.gen;
        net.timer = setTimeout(() => { if (gen === net.gen) openStream(); }, 2000);
      }
    };
  }

  function connect() {
    stop();
    net.fails = 0; net.live = false;
    paintNet();
    if (!window.EventSource) { poll(); return; }
    openStream();
    const gen = net.gen;
    getState().then((s) => { if (gen === net.gen && !ui.snap) { net.live = true; apply(s); } }, () => {});
  }

  /* ---- theme ---- */
  function setTheme(mode) {
    ui.theme = mode;
    if (mode === 'auto') document.documentElement.removeAttribute('data-theme');
    else document.documentElement.setAttribute('data-theme', mode);
    try { sessionStorage.setItem('companion-theme', mode); } catch (e) { /* private mode: no memory, fine */ }
    paintShell();
  }

  /* ---- start ---- */
  function init() {
    TABS.forEach((t) => { panels[t] = $('p-' + t); });
    panels.party.grid = h('div', 'grid');
    panels.party.note = h('p', 'empty');
    panels.party.appendChild(panels.party.grid);
    panels.party.appendChild(panels.party.note);
    const b = panels.battle;
    b.none = h('p', 'empty');
    b.kinds = h('div', 'kinds');
    b.foeHead = h('h3', 'sec'); b.youHead = h('h3', 'sec');
    b.foes = h('div', 'stack'); b.you = h('div', 'stack');
    b.wait = h('p', 'pending');
    b.body = h('div', null, [b.kinds, h('div', 'cols', [h('div', null, [b.foeHead, b.foes, b.wait]), h('div', null, [b.youHead, b.you])])]);
    b.appendChild(b.none);
    b.appendChild(b.body);

    $('tabs').addEventListener('click', (e) => {
      const t = e.target.closest ? e.target.closest('.tab') : null;
      if (t) showTab(t.dataset.tab, true);
    });
    panels.bag.addEventListener('click', (e) => {
      const t = e.target.closest ? e.target.closest('.pk') : null;
      if (t) { ui.pocket = t.dataset.pocket; paintAll(); }
    });
    $('theme').addEventListener('click', () => {
      const order = ['auto', 'light', 'dark'];
      setTheme(order[(order.indexOf(ui.theme) + 1) % order.length]);
    });
    // free the game's one of four client slots at once, and rebuild after the browser's back/forward cache
    window.addEventListener('pagehide', stop);
    window.addEventListener('pageshow', (e) => { if (e.persisted) connect(); });
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) { net.hiddenAt = Date.now(); return; }
      if (net.hiddenAt && Date.now() - net.hiddenAt > 5000) connect(); // a sleeping phone loses its stream
    });

    const want = params.get('tab');
    if (TABS.indexOf(want) >= 0) { ui.tab = want; ui.prevTab = want; ui.explicitTab = true; }
    let theme = params.get('theme');
    if (theme !== 'light' && theme !== 'dark') {
      try { theme = sessionStorage.getItem('companion-theme'); } catch (e) { theme = null; }
    }
    if (theme === 'light' || theme === 'dark') setTheme(theme);
    paintAll();
    connect();
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else init();
})();
