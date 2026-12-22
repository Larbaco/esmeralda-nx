/* The companion page (docs/COMPANION.md). Plain JS, ES2017, no libraries, no
   external requests. It paints the snapshot the game serves (section 4.1) and
   nothing else: every game name (species, move, item, type, map, ability,
   nature) comes from the snapshot as is; the page's own words are in STR.
   The page holds no game art and no game text list. Names from the snapshot
   are only ever put in with textContent. */
(function () {
  'use strict';

  const SUPPORTED_V = 1;
  const TABS = ['party', 'battle', 'where', 'map', 'trainer', 'bag'];
  const POCKETS = ['items', 'balls', 'tms', 'berries', 'key'];
  const STAT_KEYS = ['atk', 'def', 'spa', 'spd', 'spe'];
  const IVEV_KEYS = ['hp', 'atk', 'def', 'spa', 'spd', 'spe'];
  const THEMES = ['auto', 'day', 'night', 'sun'];
  const EFF_ICON = { 0: 'i-eq', 1: 'i-up', 2: 'i-down', 3: 'i-no', 4: 'i-dia' };
  // The game sends an event at least every 15 s while a stream is open (a snapshot about every second while it
  // plays): two heartbeats and some slack without one means the stream is dead.
  const DEAD_MS = 35000, STALE_MS = 20000;
  const FONTS = [['Pixelify Sans', 'pixelify', '500 700'], ['Nunito', 'nunito', '600 900'], ['Silkscreen', 'silkscreen', '400']];

  /* ---- every word of the page's own, English and Brazilian Portuguese ---- */
  const STR = {
    en: {
      title: 'Companion',
      tabs: { party: 'Party', battle: 'Battle', where: 'Where', map: 'Map', trainer: 'Trainer', bag: 'Bag' },
      link: {
        connecting: 'Connecting…', live: 'Live', retry: 'Reconnecting…', none: 'No game running', down: 'Game not reachable',
        ago: 'last update {n} s ago'
      },
      down: 'Game not reachable. Check that it is running and that this device is on the same Wi-Fi.',
      waiting: 'Waiting for the game…',
      noGame: 'No game running',
      noGameHint: 'Start or continue a game and it will show up here.',
      update: 'Update the page',
      updateHint: 'The game sends a newer data format than this page understands. Reload the page to get the new one.',
      lv: 'Lv.', hp: 'HP', low: 'LOW', egg: 'Egg', fainted: 'Fainted', fntShort: 'FNT', male: 'Male', female: 'Female',
      status: { SLP: 'Asleep', PSN: 'Poisoned', PAR: 'Paralyzed', BRN: 'Burned', FRZ: 'Frozen' },
      stShort: { SLP: 'SLP', PSN: 'PSN', PAR: 'PAR', BRN: 'BRN', FRZ: 'FRZ' },
      ability: 'Ability', nature: 'Nature', moves: 'Moves', pp: 'PP', stats: 'Stats', ivs: 'IVs', evs: 'EVs',
      radar: { ivs: 'IVs, 0 to 31', evs: 'EVs, 0 to 255', title: 'IVs and EVs' },
      cond: {
        title: 'Contest condition', cool: 'Cool', beauty: 'Beauty', cute: 'Cute', smart: 'Smart', tough: 'Tough',
        sheen: 'Sheen', of: '{n} of 31', sparkles: '{n} of 9 sparkles'
      },
      stat: { atk: 'Attack', def: 'Defense', spa: 'Sp. Atk', spd: 'Sp. Def', spe: 'Speed' },
      statShort: { hp: 'HP', atk: 'Atk', def: 'Def', spa: 'SpA', spd: 'SpD', spe: 'Spe' },
      party: { empty: 'No Pokémon in the party yet.', none: 'No party data yet.', pick: 'Pick a Pokémon' },
      battle: {
        wild: 'Wild', trainer: 'Trainer', safari: 'Safari', other: 'Battle', double: 'Double', vs: 'vs',
        foeWait: 'Waiting for the foe to appear…', none: 'Not in a battle.', strip: 'Party', stripOf: '{a} able, {f} fainted'
      },
      stage: { acc: 'Acc', eva: 'Eva', accName: 'Accuracy', evaName: 'Evasion', up: 'raised', down: 'lowered', by: 'by' },
      eff: { 0: 'Neutral', 1: 'Super effective', 2: 'Not very effective', 3: 'No effect', 4: 'Status move' },
      where: {
        here: 'You are in', unknown: 'Unknown place', trail: 'Recent places', area: 'Seen here', caught: 'Caught', seenOnly: 'Seen',
        none: 'No Pokémon seen here yet.', hint: 'Only what the Pokédex already knows about this place.'
      },
      trainer: {
        none: 'No trainer data yet.', id: 'ID', money: 'Money', play: 'Play time', dex: 'Pokédex', seen: 'Seen', owned: 'Owned',
        badges: 'Badges', badge: 'Badge', earned: 'earned', notEarned: 'not earned', stars: '{n} of 4 stars on the card'
      },
      bag: {
        pockets: { items: 'Items', balls: 'Poké Balls', tms: 'TMs & HMs', berries: 'Berries', key: 'Key Items' },
        empty: 'Nothing here.', none: 'No bag data yet.',
        truncated: 'The bag is too big to send live, so it is left out.'
      },
      theme: { label: 'Theme', auto: 'Auto', day: 'Day', night: 'Night', sun: 'Sun' },
      awake: {
        on: 'Keep screen on', off: 'Screen kept on',
        note: 'Not guaranteed. Also set Auto-Lock to Never (iPhone) or Stay awake (Android).',
        fail: 'This browser did not allow it. Set Auto-Lock to Never instead.'
      },
      lic: 'Font licenses',
      // phone control (docs/COMPANION.md, "The page"): the PIN box, the touch menu; its words are the page's own
      ctl: {
        play: 'Play from the phone', playS: 'Play', hint: 'Type the 6-digit PIN the console shows.', pair: 'Pair',
        forget: 'Forget this phone', paired: 'Paired: you can play from here.',
        e: {
          fmt: 'The PIN has 6 digits.', pin: 'Wrong PIN, {n} tries left.', pin1: 'Wrong PIN, 1 try left.', lock: 'Locked, try again in {s} s.',
          off: 'Control was turned off after too many wrong PINs: turn it on again on the console.', net: 'No answer from the console.',
          other: 'Something went wrong ({c}).', sess: 'This phone was signed out: type the PIN again.'
        },
        ask: 'What should {n} do?', mv: 'Pick a move', tg: 'Which one?', wait: 'The battle is going: continue on the console',
        fight: 'FIGHT', bag: 'BAG', mon: 'POKéMON', run: 'RUN', onc: '(on the console)', again: 'Tap again to run', back: 'Back',
        turn: 'Your turn: {l}', sent: 'Sent…', noans: 'No answer from the console, trying again…', slow: 'Slow down',
        foe: 'Foe', ally: 'Partner', mvA: '{n}, {t} type, PP {a} of {b}', tgA: '{n}, {s}, {v}'
      },
      map: {
        aria: 'Map of Hoenn', inA: 'Zoom in', outA: 'Zoom out', fitA: 'Show the whole map', meA: 'Center on my position', fit: 'Fit', me: 'Me',
        you: 'You', fly: 'Can fly here', no: 'Not visited', load: 'Loading the map…', err: 'The map is not available on this console yet.'
      }
    },
    'pt-BR': {
      title: 'Segunda tela',
      tabs: { party: 'Equipe', battle: 'Batalha', where: 'Local', map: 'Mapa', trainer: 'Treinador', bag: 'Mochila' },
      link: {
        connecting: 'Conectando…', live: 'Ao vivo', retry: 'Reconectando…', none: 'Nenhum jogo em andamento', down: 'Jogo inacessível',
        ago: 'última atualização há {n} s'
      },
      down: 'Jogo inacessível. Confira se ele está aberto e se este aparelho está na mesma rede Wi-Fi.',
      waiting: 'Aguardando o jogo…',
      noGame: 'Nenhum jogo em andamento',
      noGameHint: 'Inicie ou continue um jogo e ele aparece aqui.',
      update: 'Atualize a página',
      updateHint: 'O jogo envia um formato de dados mais novo do que esta página entende. Recarregue a página para obter a nova.',
      lv: 'Nv.', hp: 'HP', low: 'BAIXO', egg: 'Ovo', fainted: 'Desmaiado', fntShort: 'DES', male: 'Macho', female: 'Fêmea',
      status: { SLP: 'Dormindo', PSN: 'Envenenado', PAR: 'Paralisado', BRN: 'Queimado', FRZ: 'Congelado' },
      stShort: { SLP: 'DRM', PSN: 'ENV', PAR: 'PAR', BRN: 'QMD', FRZ: 'CGL' },
      ability: 'Habilidade', nature: 'Natureza', moves: 'Golpes', pp: 'PP', stats: 'Atributos', ivs: 'IVs', evs: 'EVs',
      radar: { ivs: 'IVs, de 0 a 31', evs: 'EVs, de 0 a 255', title: 'IVs e EVs' },
      cond: {
        title: 'Condição de concurso', cool: 'Estilo', beauty: 'Beleza', cute: 'Fofura', smart: 'Esperteza', tough: 'Dureza',
        sheen: 'Brilho', of: '{n} de 31', sparkles: '{n} de 9 brilhos'
      },
      stat: { atk: 'Ataque', def: 'Defesa', spa: 'At. Esp.', spd: 'Def. Esp.', spe: 'Velocid.' },
      statShort: { hp: 'HP', atk: 'Atq', def: 'Def', spa: 'AtE', spd: 'DfE', spe: 'Vel' },
      party: { empty: 'Nenhum Pokémon na equipe ainda.', none: 'Sem dados da equipe ainda.', pick: 'Escolha um Pokémon' },
      battle: {
        wild: 'Selvagem', trainer: 'Treinador', safari: 'Safari', other: 'Batalha', double: 'Dupla', vs: 'vs',
        foeWait: 'Aguardando o oponente aparecer…', none: 'Fora de batalha.', strip: 'Equipe', stripOf: '{a} em pé, {f} desmaiados'
      },
      stage: { acc: 'Prec', eva: 'Esq', accName: 'Precisão', evaName: 'Esquiva', up: 'aumentou', down: 'diminuiu', by: 'em' },
      eff: { 0: 'Neutro', 1: 'Super eficaz', 2: 'Pouco eficaz', 3: 'Sem efeito', 4: 'Golpe de status' },
      where: {
        here: 'Você está em', unknown: 'Local desconhecido', trail: 'Lugares recentes', area: 'Vistos aqui', caught: 'Capturado', seenOnly: 'Visto',
        none: 'Nenhum Pokémon visto aqui ainda.', hint: 'Só o que a Pokédex já sabe sobre este lugar.'
      },
      trainer: {
        none: 'Sem dados do treinador ainda.', id: 'ID', money: 'Dinheiro', play: 'Tempo de jogo', dex: 'Pokédex', seen: 'Vistos',
        owned: 'Capturados', badges: 'Insígnias', badge: 'Insígnia', earned: 'conquistada', notEarned: 'não conquistada', stars: '{n} de 4 estrelas no cartão'
      },
      bag: {
        pockets: { items: 'Itens', balls: 'Poké Bolas', tms: 'MTs e MOs', berries: 'Frutas', key: 'Itens-chave' },
        empty: 'Nada aqui.', none: 'Sem dados da mochila ainda.',
        truncated: 'A mochila é grande demais para ser enviada ao vivo, então ficou de fora.'
      },
      theme: { label: 'Tema', auto: 'Auto', day: 'Dia', night: 'Noite', sun: 'Sol' },
      awake: {
        on: 'Manter a tela ligada', off: 'Tela mantida ligada',
        note: 'Sem garantia. Ajuste também o Bloqueio Automático para Nunca (iPhone) ou Manter ativo (Android).',
        fail: 'Este navegador não permitiu. Ajuste o Bloqueio Automático para Nunca.'
      },
      lic: 'Licenças das fontes',
      ctl: {
        play: 'Jogar pelo celular', playS: 'Jogar', hint: 'Digite o PIN de 6 dígitos que o console mostra.', pair: 'Parear',
        forget: 'Esquecer este celular', paired: 'Pareado: você já pode jogar daqui.',
        e: {
          fmt: 'O PIN tem 6 dígitos.', pin: 'PIN errado, restam {n} tentativas.', pin1: 'PIN errado, resta 1 tentativa.', lock: 'Bloqueado, tente de novo em {s} s.',
          off: 'O controle foi desligado após PINs errados demais: ligue de novo no console.', net: 'Sem resposta do console.',
          other: 'Algo deu errado ({c}).', sess: 'Este celular foi desconectado: digite o PIN de novo.'
        },
        ask: 'O que {n} deve fazer?', mv: 'Escolha um golpe', tg: 'Qual deles?', wait: 'A batalha segue: continue no console',
        fight: 'LUTAR', bag: 'BOLSA', mon: 'POKéMON', run: 'FUGIR', onc: '(no console)', again: 'Toque de novo para fugir', back: 'Voltar',
        turn: 'Sua vez: {l}', sent: 'Enviado…', noans: 'Sem resposta do console, tentando de novo…', slow: 'Devagar',
        foe: 'Oponente', ally: 'Parceiro', mvA: '{n}, tipo {t}, PP {a} de {b}', tgA: '{n}, {s}, {v}'
      },
      map: {
        aria: 'Mapa de Hoenn', inA: 'Aproximar', outA: 'Afastar', fitA: 'Mostrar o mapa inteiro', meA: 'Centralizar em mim', fit: 'Tudo', me: 'Eu',
        you: 'Você', fly: 'Pode voar até aqui', no: 'Não visitado', load: 'Carregando o mapa…', err: 'O mapa ainda não está disponível neste console.'
      }
    }
  };

  /* ---- small helpers ---- */
  const $ = (id) => document.getElementById(id);
  const isObj = (x) => x !== null && typeof x === 'object' && !Array.isArray(x);
  const list = (x) => (Array.isArray(x) ? x : []);
  const int = (x, d) => (typeof x === 'number' && isFinite(x) ? Math.trunc(x) : d);
  const text = (x) => (typeof x === 'string' ? x : typeof x === 'number' ? String(x) : '');
  const safe = (fn) => { try { fn(); } catch (e) { if (window.console) console.error(e); } };
  const root = document.documentElement;
  const SVG_NS = 'http://www.w3.org/2000/svg';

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
  // an icon of the sprite in index.html
  function sv(id, cls) {
    const s = document.createElementNS(SVG_NS, 'svg'), u = document.createElementNS(SVG_NS, 'use');
    if (cls) s.setAttribute('class', cls);
    u.setAttribute('href', '#' + id);
    s.setAttribute('aria-hidden', 'true');
    s.appendChild(u);
    return s;
  }
  // a duration from the stylesheet's tokens in ms; 0 when reduced motion is on
  function tok(name) {
    const v = parseFloat(getComputedStyle(root).getPropertyValue(name));
    return isFinite(v) ? v : 0;
  }
  function slide(el, dx, ms) {
    if (!el || !el.animate || ms <= 0) return;
    el.animate([{ opacity: 0, transform: 'translateX(' + dx + 'px)' }, { opacity: 1, transform: 'none' }], { duration: ms, easing: 'linear' });
  }

  /* ---- state ---- */
  const params = new URLSearchParams(location.search);
  // ?art=off: no picture of the game is asked for (not the icons, the window frame or the sprites); the page draws
  // its own placeholders. For screenshots that are kept in a public repository and for a console whose art is unreadable.
  const ART = params.get('art') !== 'off';
  const ui = {
    snap: null, lang: /^pt/i.test(navigator.language || '') ? 'pt-BR' : 'en',
    tab: 'party', prevTab: 'party', auto: false, explicitTab: false, touchedAt: 0,
    pocket: 'items', theme: 'auto', sel: -1, versionBad: false, shellLang: '',
    open: new Set(), sigs: {}, stores: { party: new Map(), foe: new Map(), you: new Map() },
    sent: null, note: '', flash: -1, qk: '', said: '', wasBusy: false, runQ: -1, runAt: 0 // phone control
  };
  const net = { es: null, gen: 0, fails: 0, live: false, timer: null, lastEventAt: 0, lastResume: 0 };
  const panels = {};
  const lang = () => STR[ui.lang];
  // two panes or one: app.css says so (its --panes), so the page's script and its style cannot disagree
  const wide = () => { try { return getComputedStyle(root).getPropertyValue('--panes').trim() === '2'; } catch (e) { return false; } };

  // the browser's storage may be absent or refuse writes (a private window): localStorage, then sessionStorage, then memory
  const mem = {}, STORES = ['localStorage', 'sessionStorage'];
  const kv = {
    get(k) {
      for (let i = 0; i < 2; i++) { try { const v = window[STORES[i]].getItem(k); if (v !== null) return v; } catch (e) { /* not here */ } }
      return k in mem ? mem[k] : null;
    },
    set(k, v) { mem[k] = v; STORES.some((s) => { try { window[s].setItem(k, v); return true; } catch (e) { return false; } }); },
    del(k) { delete mem[k]; STORES.forEach((s) => { try { window[s].removeItem(k); } catch (e) { /* not here */ } }); }
  };
  const fmt = (t, o) => t.replace(/\{(\w)\}/g, (m, k) => (k in o ? o[k] : m));

  // Phone control (docs/COMPANION.md, "The PIN"): the session token and the last number sent live in the browser's storage and, as
  // X-Companion-Token, in the header of a POST: nowhere else.
  const TOK = /^[A-Z2-7]{26}$/;
  const auth = { tok: kv.get('companion.tok') || '', n: int(+kv.get('companion.n'), 0) };
  if (!TOK.test(auth.tok)) auth.tok = '';
  const pair = { busy: false, err: '', left: 0, code: 0, until: 0 };
  function setTok(tok, n) {
    auth.tok = tok; auth.n = n; ui.sent = null;
    if (tok) { kv.set('companion.tok', tok); kv.set('companion.n', String(n)); } else { kv.del('companion.tok'); kv.del('companion.n'); }
  }

  // A GET that gives up after 4 s (a game that hangs must not stall the page) and is never cached.
  function fetchBody(url, kind) {
    const ctl = window.AbortController ? new AbortController() : null;
    const timer = setTimeout(() => { if (ctl) ctl.abort(); }, 4000);
    return fetch(url, { cache: 'no-store', signal: ctl ? ctl.signal : undefined })
      .then((r) => { if (!r.ok) throw new Error('http ' + r.status); return r[kind](); })
      .then((v) => { clearTimeout(timer); return v; }, (e) => { clearTimeout(timer); throw e; });
  }

  /* ---- the game serves four clients and the event stream is one of them: the page's other requests go one at a time ---- */
  function loadFonts() {
    if (!window.FontFace || !document.fonts) return;
    let i = 0, tries = 0;
    const next = () => {
      if (i >= FONTS.length) return;
      const f = new FontFace(FONTS[i][0], 'url(/fonts/' + FONTS[i][1] + '.woff2) format("woff2")', { weight: FONTS[i][2], display: 'swap' });
      f.load().then(() => { document.fonts.add(f); i++; tries = 0; next(); }, () => {
        if (++tries >= 6) { i++; tries = 0; }
        setTimeout(next, 1000); // a 503 from a full game: try again; the system font shows meanwhile
      });
    };
    next();
  }

  /* ---- the game's pictures: 32 B of palette, then 4bpp pixels in 8x8 tiles (what the GBA's VRAM holds). They come
     from the game's RAM at runtime, are never cached by the browser (no-store) and live in memory only. The game serves
     four clients and the event stream is one of them, so the pictures are asked for one at a time. ---- */
  let scratch = null;
  let iconChain = Promise.resolve();
  const getCx = () => (scratch = scratch || document.createElement('canvas').getContext('2d'));
  function palette16(b) {
    const pal = [];
    for (let i = 0; i < 16; i++) {
      const c = b[2 * i] | (b[2 * i + 1] << 8);
      const r = c & 31, g = (c >> 5) & 31, bl = (c >> 10) & 31;
      pal.push([(r << 3) | (r >> 2), (g << 3) | (g >> 2), (bl << 3) | (bl >> 2)]);
    }
    return pal;
  }
  // tw x th tiles of 8x8 pixels, row-major, from byte `base`; colour 0 is transparent
  function tilesImage(b, base, tw, th, pal) {
    const w = tw * 8, img = getCx().createImageData(w, th * 8);
    for (let ty = 0; ty < th; ty++) {
      for (let tx = 0; tx < tw; tx++) {
        for (let y = 0; y < 8; y++) {
          for (let x = 0; x < 8; x++) {
            const byte = b[base + (ty * tw + tx) * 32 + y * 4 + (x >> 1)];
            const ix = x & 1 ? byte >> 4 : byte & 15;
            if (ix === 0) continue;
            const p = ((ty * 8 + y) * w + tx * 8 + x) * 4;
            img.data[p] = pal[ix][0]; img.data[p + 1] = pal[ix][1]; img.data[p + 2] = pal[ix][2]; img.data[p + 3] = 255;
          }
        }
      }
    }
    return img;
  }
  function artBytes(url, size) {
    const p = iconChain.then(() => fetchBody(url, 'arrayBuffer')).then((buf) => {
      if (buf.byteLength < size) throw new Error('short picture');
      return new Uint8Array(buf);
    });
    iconChain = p.catch(() => {});
    return p;
  }

  /* ---- the window frame: the game's own, nine tiles. The page builds a 24 x 24 image from them (a blob URL, so the
     CSP says img-src 'self' blob:) and the panels' border-image shows it; the Nintendo art is in the owner's RAM and
     the owner's browser, never in the page or the repository. ---- */
  const frame = { id: -1, url: '', failedAt: 0 };
  function setFrame(url) {
    if (frame.url) { try { URL.revokeObjectURL(frame.url); } catch (e) { /* the old one is just not freed */ } }
    frame.url = url;
    if (url) root.style.setProperty('--game-frame', 'url("' + url + '")'); else root.style.removeProperty('--game-frame');
    root.classList.toggle('has-frame', !!url);
  }
  function loadFrame(id) {
    if (!ART || id === frame.id || Date.now() - frame.failedAt < 15000) return;
    frame.id = id;
    artBytes('/api/frame/' + id, 320).then((b) => {
      if (frame.id !== id) return null; // another frame was picked while this one came
      const c = document.createElement('canvas');
      c.width = c.height = 24;
      c.getContext('2d').putImageData(tilesImage(b, 32, 3, 3, palette16(b)), 0, 0);
      return new Promise((res) => (c.toBlob ? c.toBlob(res, 'image/png') : res(null)));
    }).then((blob) => {
      if (blob === null || frame.id < 0) return;
      if (blob) setFrame(URL.createObjectURL(blob));
    }).catch(() => { frame.id = -1; frame.failedAt = Date.now(); setFrame(''); });
  }

  /* ---- icons: 32 B palette + two 4bpp 32x32 frames, drawn side by side on one canvas, kept in memory only ---- */
  const iconData = new Map(); // id -> [ImageData, ImageData]
  const iconLoading = new Map(); // id -> Promise
  const iconFailed = new Map(); // id -> time of the last failure

  function decodeIcon(buf) {
    if (buf.byteLength < 1056) throw new Error('short icon');
    const b = new Uint8Array(buf), pal = palette16(b);
    return [tilesImage(b, 32, 4, 4, pal), tilesImage(b, 32 + 512, 4, 4, pal)];
  }

  function loadIcon(id) {
    if (!ART) return Promise.resolve(null);
    if (iconData.has(id)) return Promise.resolve(iconData.get(id));
    if (iconLoading.has(id)) return iconLoading.get(id);
    if (Date.now() - (iconFailed.get(id) || 0) < 15000) return Promise.resolve(null);
    const p = artBytes('/api/icon/' + id, 1056)
      .then((b) => { const fr = decodeIcon(b.buffer); iconData.set(id, fr); iconLoading.delete(id); return fr; })
      .catch(() => { iconLoading.delete(id); iconFailed.set(id, Date.now()); return null; });
    iconLoading.set(id, p);
    return p;
  }

  function drawIcon(canvas) {
    const fr = iconData.get(+canvas.dataset.icon);
    if (!fr) return;
    const cx = canvas.getContext('2d');
    canvas.classList.remove('broken');
    cx.putImageData(fr[0], 0, 0);
    cx.putImageData(fr[1], 32, 0);
  }
  function fillIcon(canvas) {
    const id = +canvas.dataset.icon;
    if (id < 0) { canvas.classList.add('broken'); return; }
    loadIcon(id).then((fr) => { if (fr) drawIcon(canvas); else canvas.classList.add('broken'); });
  }
  function icon(id) {
    const c = document.createElement('canvas');
    c.width = 64; c.height = 32; c.className = 'icon';
    c.setAttribute('aria-hidden', 'true');
    c.dataset.icon = int(id, -1);
    if (!ART) c.classList.add('ph');
    else if (iconData.has(+c.dataset.icon)) drawIcon(c); else fillIcon(c);
    return h('div', 'ico', h('div', 'win', c));
  }
  setInterval(() => { document.querySelectorAll('canvas.broken').forEach(fillIcon); }, 8000);

  /* ---- the other pictures: a Pokémon's front picture (64 x 64; a rare palette when the game draws it so), an item's
     icon (24 x 24) and the trainer's picture (64 x 64). The same 32 B palette + tiles as the party icons. ---- */
  const PICS = { front: [2080, 8, 8], item: [320, 3, 3], trainer: [2080, 8, 8] };
  const picData = new Map(); // 'front:280s' -> ImageData
  const picLoading = new Map();
  const picFailed = new Map();
  const picKey = (kind, id, alt) => kind + ':' + id + (alt ? 's' : '');

  function loadPic(kind, id, alt) {
    const key = picKey(kind, id, alt);
    if (!ART) return Promise.resolve(null);
    if (picData.has(key)) return Promise.resolve(picData.get(key));
    if (picLoading.has(key)) return picLoading.get(key);
    if (Date.now() - (picFailed.get(key) || 0) < 15000) return Promise.resolve(null);
    const spec = PICS[kind];
    const p = artBytes('/api/' + kind + '/' + id + (alt ? 's' : ''), spec[0])
      .then((b) => { const img = tilesImage(b, 32, spec[1], spec[2], palette16(b)); picData.set(key, img); picLoading.delete(key); return img; })
      .catch(() => { picLoading.delete(key); picFailed.set(key, Date.now()); return null; });
    picLoading.set(key, p);
    return p;
  }
  function fillPic(c) {
    const key = c.dataset.key;
    if (picData.has(key)) { c.classList.remove('broken'); c.getContext('2d').putImageData(picData.get(key), 0, 0); return; }
    const m = /^(\w+):(\d+)(s?)$/.exec(key);
    if (!m) { c.classList.add('broken'); return; }
    loadPic(m[1], +m[2], m[3] === 's').then((img) => {
      if (img) { c.classList.remove('broken'); c.getContext('2d').putImageData(img, 0, 0); } else c.classList.add('broken');
    });
  }
  // a picture of the game on a canvas of its own size; id < 0 or no art leaves a placeholder
  function pic(kind, id, alt) {
    const spec = PICS[kind], c = document.createElement('canvas');
    c.width = spec[1] * 8; c.height = spec[2] * 8;
    c.className = 'pic ' + kind;
    c.setAttribute('aria-hidden', 'true');
    id = int(id, -1);
    if (!ART) c.classList.add('ph');
    else if (id < 0) c.classList.add('broken');
    else { c.dataset.key = picKey(kind, id, alt); fillPic(c); }
    return c;
  }
  const portrait = (m) => h('div', 'ico big', h('div', 'win', pic('front', m.icon, m.pal === 1)));
  const itemPic = (id) => (int(id, 0) > 0 ? pic('item', id, false) : null);
  setInterval(() => { document.querySelectorAll('canvas.pic.broken[data-key]').forEach(fillPic); }, 8000);

  /* ---- the HP bar: the game's 48 steps, drawn in whole steps and tweened linearly ---- */
  const drawn = new Map(); // bar key -> steps on screen now
  const tweens = new Map(); // bar key -> animation frame id

  function barClass(n) { return n > 24 ? 'g' : n > 9 ? 'y' : n > 0 ? 'r' : 'e'; }
  function drawBar(fill, n) {
    fill.style.setProperty('--n', n);
    fill.className = 'fill ' + barClass(n);
  }
  function tween(key, fill, from, to) {
    cancelAnimationFrame(tweens.get(key));
    const ms = Math.min(tok('--t-hp'), Math.abs(to - from) * 12.5); // the game drains about 80 steps a second
    if (ms <= 0 || document.hidden) { drawBar(fill, to); drawn.set(key, to); return; }
    const t0 = performance.now();
    const frame = (now) => {
      const k = Math.min(1, (now - t0) / ms), n = Math.round(from + (to - from) * k);
      if (n !== drawn.get(key)) { drawBar(fill, n); drawn.set(key, n); }
      if (k < 1) tweens.set(key, requestAnimationFrame(frame));
    };
    tweens.set(key, requestAnimationFrame(frame));
  }
  // A card that is rebuilt starts its bar where the old one was and runs to the new value: never ahead of the data.
  function hpBar(key, steps, big, label) {
    const fill = h('i', 'fill');
    const bar = h('span', 'bar' + (big ? ' big' : ''), fill);
    const from = drawn.has(key) ? drawn.get(key) : steps;
    drawBar(fill, from);
    drawn.set(key, from);
    if (from !== steps) tween(key, fill, from, steps);
    bar.setAttribute('role', 'img');
    bar.setAttribute('aria-label', label);
    return bar;
  }
  function scaled(hp, max) { return hp <= 0 || max <= 0 ? 0 : Math.max(1, Math.floor(hp * 48 / max)); }
  // HP, the bar, and the exact numbers when the game shows them. Red bars say LOW in words too.
  function hpRow(L, key, steps, numbers, big) {
    const red = steps > 0 && steps <= 9;
    return h('div', 'hp', [
      red ? h('span', 'lowtag', L.low) : h('span', 'lab', L.hp),
      hpBar(key, steps, big, L.hp + (numbers ? ' ' + numbers : '')),
      numbers ? h('span', 'num', numbers) : null
    ]);
  }
  const hpText = (m) => (typeof m.hp === 'number' && typeof m.max === 'number' ? int(m.hp, 0) + '/' + int(m.max, 0) : null);

  // a new status or level makes the card flash once (the old value is kept per card)
  const seenMon = new Map();
  function forget(re) {
    [drawn, seenMon].forEach((m) => m.forEach((v, k) => { if (re.test(k)) m.delete(k); }));
  }
  function changed(key, sig) {
    const was = seenMon.get(key);
    seenMon.set(key, sig);
    return was !== undefined && was !== sig;
  }

  /* ---- pieces ---- */
  function typeChip(id, types) {
    const i = int(id, -1);
    return h('span', 'chip t' + (i >= 0 && i <= 17 ? i : 9), typeof types[i] === 'string' ? types[i] : '?');
  }
  function statusChip(code, L) {
    const c = text(code);
    if (!L.status[c]) return null;
    const el = h('span', 'chip st-' + c, L.stShort[c]);
    el.setAttribute('role', 'img');
    el.setAttribute('aria-label', L.status[c]);
    return el;
  }
  function faintChip(L) {
    const el = h('span', 'chip st-FNT', L.fntShort);
    el.setAttribute('role', 'img');
    el.setAttribute('aria-label', L.fainted);
    return el;
  }
  function genderEl(g, L) {
    if (g !== 'M' && g !== 'F') return null;
    const el = sv(g === 'M' ? 'i-male' : 'i-female', 'gen ' + (g === 'M' ? 'gen-m' : 'gen-f'));
    el.removeAttribute('aria-hidden');
    el.setAttribute('role', 'img');
    el.setAttribute('aria-label', g === 'M' ? L.male : L.female);
    return el;
  }

  function effMarks(eff, foes, L) {
    if (!Array.isArray(eff)) return null;
    const codes = eff.map((raw) => int(raw, -1));
    const known = codes.filter((c) => c in EFF_ICON);
    if (!known.length) return null;
    const same = known.every((c) => c === known[0]);
    const wrap = h('div', 'effs');
    (same ? [known[0]] : codes).forEach((c, i) => {
      if (!(c in EFF_ICON)) return;
      // different answers for two foes: name the foe; the same answer is said once
      const who = !same && foes.length > 1 && foes[i] ? h('small', '', '· ' + text(foes[i].name)) : null;
      wrap.appendChild(h('span', 'eff eff-' + c, [sv(EFF_ICON[c]), h('span', '', L.eff[c]), who]));
    });
    return wrap;
  }

  function ppEl(m, L) {
    const pp = int(m.pp, -1), max = int(m.max, -1);
    if (pp < 0) return null;
    const cls = pp === 0 ? ' zero' : pp > 0 && max > 0 && pp * 4 <= max ? ' low' : '';
    return h('span', 'pp' + cls, L.pp + ' ' + pp + (max > 0 ? '/' + max : ''));
  }
  // a move in a list (party detail)
  function moveRow(m, types, L) {
    return h('li', 'move', [typeChip(m.t, types), h('span', 'mname', text(m.n)), ppEl(m, L)]);
  }
  // a move as the battle shows it: a tile with the type's colour on its edge
  function moveTile(m, types, L, foes) {
    const i = int(m.t, 9);
    const li = h('li', 'tile t' + (i >= 0 && i <= 17 ? i : 9), [
      h('div', 'top1', [typeChip(m.t, types), ppEl(m, L)]), h('span', 'mname', text(m.n))
    ]);
    const effs = effMarks(m.eff, foes, L);
    if (effs) li.appendChild(effs);
    return li;
  }

  // stat stages (the game's own words are messages; this is their running total, sent once the game asks the player again)
  const STAGE_KEYS = ['atk', 'def', 'spa', 'spd', 'spe', 'acc', 'eva'];
  function stageChips(m, L) {
    const st = list(m.st);
    if (st.length !== 7) return null;
    const chips = [];
    STAGE_KEYS.forEach((k, i) => {
      const v = Math.max(-6, Math.min(6, int(st[i], 0)));
      if (!v) return;
      const short = L.stage[k] || L.statShort[k], full = L.stage[k + 'Name'] || L.stat[k];
      const el = h('span', 'chip stg ' + (v > 0 ? 'up' : 'dn'), [sv(v > 0 ? 'i-up' : 'i-down'), short + ' ' + (v > 0 ? '+' : '−') + Math.abs(v)]);
      el.setAttribute('role', 'img');
      el.setAttribute('aria-label', full + ' ' + (v > 0 ? L.stage.up : L.stage.down) + ' ' + L.stage.by + ' ' + Math.abs(v));
      chips.push(el);
    });
    return chips.length ? h('div', 'chips stages', chips) : null;
  }

  function nameLines(m, L) {
    const name = text(m.name), nick = text(m.nick) || name;
    return [
      h('div', 'l1', [h('span', 'nick', nick), genderEl(m.gender, L), typeof m.lv === 'number' ? h('span', 'lv', L.lv + ' ' + int(m.lv, 0)) : null]),
      name && name !== nick ? h('div', 'sp', name) : null
    ];
  }

  /* ---- radar charts, drawn here from the snapshot's numbers: the stat hexagon (IVs and EVs, only when the game shows
     them) and the contest condition of the PokéNav (five corners and its sparkles) ---- */
  const svgEl = (tag, attrs) => {
    const el = document.createElementNS(SVG_NS, tag);
    Object.keys(attrs || {}).forEach((k) => el.setAttribute(k, attrs[k]));
    return el;
  };
  const RADAR = { cx: 110, cy: 100, r: 62, lr: 74 };
  const polar = (i, n, r) => {
    const a = -Math.PI / 2 + i * 2 * Math.PI / n;
    return [RADAR.cx + r * Math.cos(a), RADAR.cy + r * Math.sin(a)];
  };
  const pts = (n, rs) => rs.map((r, i) => polar(i, n, r).map((v) => v.toFixed(1)).join(',')).join(' ');
  // labels: [{ text, cls }]; layers: [{ cls, vals: 0..1 per corner }]
  function radar(labels, layers, aria) {
    const n = labels.length, svg = svgEl('svg', { viewBox: '0 0 220 200', class: 'radar' });
    if (aria) { svg.setAttribute('role', 'img'); svg.setAttribute('aria-label', aria); } else svg.setAttribute('aria-hidden', 'true');
    [1 / 3, 2 / 3, 1].forEach((k) => svg.appendChild(svgEl('polygon', { class: 'ring', points: pts(n, labels.map(() => RADAR.r * k)) })));
    labels.forEach((l, i) => {
      const e = polar(i, n, RADAR.r);
      svg.appendChild(svgEl('line', { class: 'spoke', x1: RADAR.cx, y1: RADAR.cy, x2: e[0].toFixed(1), y2: e[1].toFixed(1) }));
    });
    layers.forEach((l) => svg.appendChild(svgEl('polygon', { class: l.cls, points: pts(n, l.vals.map((v) => RADAR.r * Math.max(0, Math.min(1, v)))) })));
    labels.forEach((l, i) => {
      const p = polar(i, n, RADAR.lr), t = svgEl('text', {
        x: p[0].toFixed(1), y: (p[1] + 4).toFixed(1), class: 'axl' + (l.cls ? ' ' + l.cls : ''),
        'text-anchor': p[0] < RADAR.cx - 6 ? 'end' : p[0] > RADAR.cx + 6 ? 'start' : 'middle'
      });
      t.textContent = l.text;
      svg.appendChild(t);
    });
    return svg;
  }
  // the PokéNav's graph is concave: a small value already reaches out (4 to 35 pixels from the centre for 0 to 255)
  const condRadius = (q) => 0.11 + 0.89 * Math.pow(Math.max(0, Math.min(31, q)) / 31, 0.45);
  const HEX_ORDER = ['hp', 'atk', 'def', 'spe', 'spd', 'spa'];
  const COND_KEYS = ['cool', 'beauty', 'cute', 'smart', 'tough'];

  function statHexagon(m, L) {
    if (!isObj(m.ivs) || !isObj(m.evs)) return null;
    const svg = radar(HEX_ORDER.map((k) => ({ text: L.statShort[k] })), [
      { cls: 'evs', vals: HEX_ORDER.map((k) => int(m.evs[k], 0) / 255) },
      { cls: 'ivs', vals: HEX_ORDER.map((k) => int(m.ivs[k], 0) / 31) }
    ]);
    return h('figure', 'radfig', [svg, h('figcaption', 'legend', [
      h('span', 'key ivs', L.radar.ivs), h('span', 'key evs', L.radar.evs)])]);
  }
  function condGraph(m, L) {
    const c = list(m.cond);
    if (c.length !== 6) return null;
    const q = c.slice(0, 5).map((v) => Math.max(0, Math.min(31, int(v, 0))));
    const sparks = Math.max(0, Math.min(9, int(c[5], 0)));
    const aria = L.cond.title + ': ' + COND_KEYS.map((k, i) => L.cond[k] + ' ' + L.cond.of.replace('{n}', q[i])).join(', ') + '. '
      + L.cond.sheen + ': ' + L.cond.sparkles.replace('{n}', sparks);
    const svg = radar(COND_KEYS.map((k) => ({ text: L.cond[k], cls: 'c-' + k })), [{ cls: 'cond', vals: q.map(condRadius) }], aria);
    const dots = [];
    for (let i = 0; i < 9; i++) dots.push(h('i', i < sparks ? 'spk on' : 'spk'));
    return h('figure', 'radfig', [h('h4', '', L.cond.title), svg, h('div', 'sparks', [h('span', '', L.cond.sheen), h('span', 'dots', dots)])]);
  }

  /* ---- party ---- */
  function ivEvTable(m, L) {
    const rows = [['ivs', L.ivs], ['evs', L.evs]].filter((r) => isObj(m[r[0]]));
    if (!rows.length) return null;
    const head = h('tr', '', [h('th', '', '')].concat(IVEV_KEYS.map((k) => h('th', '', L.statShort[k]))));
    const body = rows.map((r) => h('tr', '', [h('td', '', r[1])].concat(IVEV_KEYS.map((k) => h('td', '', int(m[r[0]][k], '–'))))));
    const table = h('table', 'ive', [h('thead', '', head), h('tbody', '', body)]);
    const hex = statHexagon(m, L);
    return hex ? h('div', 'ivev', [table, hex]) : table;
  }

  // nature, ability, stats, moves, and IVs and EVs when the snapshot has them: in the card, or in the right pane
  function detailBody(m, types, L, noPortrait) {
    const stats = isObj(m.stats) ? h('div', '', [h('h4', '', L.stats), h('div', 'stats', STAT_KEYS.map((k) => {
      const d = h('div', '', [h('b', '', L.statShort[k]), h('span', '', String(int(m.stats[k], '–')))]);
      d.title = L.stat[k];
      return d;
    }))]) : null;
    const moves = list(m.moves).length ? h('div', '', [h('h4', '', L.moves), h('ul', 'moves', list(m.moves).map((mv) => moveRow(mv, types, L)))]) : null;
    const facts = h('dl', 'facts', [
      h('dt', '', L.ability), h('dd', '', text(m.ability) || '–'), h('dt', '', L.nature), h('dd', '', text(m.nature) || '–')
    ]);
    return [noPortrait ? facts : h('div', 'dtop', [portrait(m), facts]), stats, moves, ivEvTable(m, L), condGraph(m, L)];
  }

  function chipRow(m, types, L, down) {
    const item = text(m.item), ic = itemPic(m.iid);
    return h('div', 'chips', [
      down ? faintChip(L) : statusChip(m.status, L), list(m.types).map((t) => typeChip(t, types)),
      item ? h('span', 'chip item' + (ic ? ' haspic' : ''), [ic, item]) : null
    ]);
  }

  function partyCard(m, types, L, key) {
    const slot = int(m.slot, 0);
    if (m.egg === true) {
      const egg = h('div', 'card mon egg', h('div', 'sum', [icon(m.icon), h('div', 'main', h('div', 'l1', h('span', 'nick', L.egg)))]));
      egg.dataset.slot = slot;
      return egg;
    }
    const hp = int(m.hp, 0), max = int(m.max, 0), down = max > 0 && hp <= 0;
    const flash = changed(key, text(m.status) + '|' + int(m.lv, 0));
    const sum = h('summary', '', h('div', 'sum', [icon(m.icon), h('div', 'main', [
      nameLines(m, L), hpRow(L, key, scaled(hp, max), hpText(m), false), chipRow(m, types, L, down)
    ]), sv('i-more', 'more')]));
    const det = h('details', 'card mon' + (down ? ' fainted' : '') + (flash ? ' flash' : ''), [sum, h('div', 'detail', detailBody(m, types, L))]);
    det.dataset.slot = slot;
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
    const mons = list(party).filter(isObj);
    reconcile(p.grid, ui.stores.party, mons.map((m) => {
      const key = 'p' + int(m.slot, 0);
      return { key, sig: tsig + JSON.stringify(m), build: () => partyCard(m, types, L, key) };
    }));
    p.note.textContent = party === null ? L.party.none : party.length ? '' : L.party.empty;
    p.note.hidden = !p.note.textContent;
    // the pane at the right shows one Pokémon: the one picked, else the first that is not an egg
    const real = mons.filter((m) => m.egg !== true);
    if (!real.some((m) => int(m.slot, 0) === ui.sel)) ui.sel = real.length ? int(real[0].slot, 0) : -1;
    Array.prototype.forEach.call(p.grid.children, (el) => el.classList.toggle('sel', +el.dataset.slot === ui.sel));
    const mon = real.filter((m) => int(m.slot, 0) === ui.sel)[0];
    sync('detail', [mon, types], (d) => {
      if (!mon) { d.appendChild(h('p', 'empty', L.party.pick)); return; }
      const down = int(mon.max, 0) > 0 && int(mon.hp, 0) <= 0;
      d.appendChild(h('div', 'frame plate' + (down ? ' fainted' : ''), [
        h('div', 'row', [portrait(mon), h('div', 'main', [nameLines(mon, L), chipRow(mon, types, L, down)])]),
        h('div', 'detail', detailBody(mon, types, L, true))
      ]));
    });
  }

  /* ---- battle ---- */
  function youPlate(b, types, foes, L, key, asking) {
    const hp = int(b.hp, 0), max = int(b.max, 0), down = max > 0 && hp <= 0;
    const flash = changed(key, text(b.status) + '|' + int(b.lv, 0));
    return h('div', 'frame plate' + (down ? ' fainted' : '') + (flash ? ' flash' : '') + (asking ? ' ask' : ''), [
      h('div', 'row', [portrait(b), h('div', 'main', [nameLines(b, L), h('div', 'chips', down ? faintChip(L) : statusChip(b.status, L)), stageChips(b, L)])]),
      hpRow(L, key, scaled(hp, max), hpText(b), true),
      h('ul', 'tiles', list(b.moves).map((m) => moveTile(m, types, L, foes)))
    ]);
  }
  function foePlate(f, types, L, key) {
    const bar = Math.max(0, Math.min(48, int(f.bar, 0)));
    const flash = changed(key, text(f.status) + '|' + int(f.lv, 0));
    return h('div', 'frame plate' + (bar === 0 ? ' fainted' : '') + (flash ? ' flash' : ''), [
      h('div', 'row', [portrait(f), h('div', 'main', [
        nameLines(f, L), h('div', 'chips', [bar === 0 ? faintChip(L) : statusChip(f.status, L), list(f.types).map((t) => typeChip(t, types))]), stageChips(f, L)
      ])]),
      hpRow(L, key, bar, null, true)
    ]);
  }
  // o o o x . . : able, fainted and empty places of the party (eggs do not fight)
  function partyStrip(party, L) {
    const mons = list(party).filter((m) => isObj(m) && m.egg !== true);
    const down = mons.filter((m) => int(m.hp, 0) <= 0).length;
    const dots = [];
    for (let i = 0; i < 6; i++) dots.push(h('i', i >= mons.length ? 'dot e' : int(mons[i].hp, 0) > 0 ? 'dot' : 'dot x'));
    const el = h('div', 'strip', [L.battle.strip, h('div', 'dots', dots)]);
    el.setAttribute('role', 'img');
    el.setAttribute('aria-label', L.battle.strip + ': ' + L.battle.stripOf.replace('{a}', mons.length - down).replace('{f}', down));
    return el;
  }

  function paintBattle(s, L) {
    const p = panels.battle, b = isObj(s.battle) ? s.battle : null;
    p.none.textContent = L.battle.none;
    p.none.hidden = !!b;
    p.body.hidden = !b;
    if (!b) { forget(/^[fy]/); return; } // the next battle's bars start where its Pokémon are, not where the last one's ended
    const types = list(s.types), tsig = ui.lang + JSON.stringify(types);
    const foes = list(b.foe).filter(isObj), you = list(b.you).filter(isObj);
    clear(p.kinds);
    p.kinds.appendChild(h('span', 'chip kind', L.battle[b.kind] ? L.battle[b.kind] : L.battle.other));
    if (b.double === true) p.kinds.appendChild(h('span', 'chip kind', L.battle.double));
    reconcile(p.foes, ui.stores.foe, foes.map((f, i) => ({
      key: 'f' + i, sig: tsig + JSON.stringify(f), build: () => foePlate(f, types, L, 'f' + i + ':' + int(f.icon, 0) + ':' + int(f.lv, 0))
    })));
    p.wait.textContent = L.battle.foeWait;
    p.wait.hidden = foes.length > 0;
    p.vs.textContent = L.battle.vs;
    p.vs.hidden = !you.length;
    const foeNames = JSON.stringify(foes.map((f) => f.name));
    const asks = auth.tok && isObj(s.ctl) && s.ctl.k ? s.ctl.b : -1; // the battler the console asks about: its plate is outlined
    reconcile(p.you, ui.stores.you, you.map((m, i) => ({
      key: 'y' + i, sig: tsig + foeNames + JSON.stringify(m) + (m.b === asks), build: () => youPlate(m, types, foes, L, 'y' + i + ':' + int(m.slot, 0), m.b === asks)
    })));
    sync('strip', s.party, (el) => el.appendChild(partyStrip(s.party, L)));
  }

  /* ---- where, trainer, bag: small, rebuilt when their data changes ---- */
  function sync(name, key, build) {
    const sig = ui.lang + JSON.stringify(key);
    if (ui.sigs[name] === sig) return;
    ui.sigs[name] = sig;
    const el = panels[name];
    clear(el);
    build(el);
  }
  const pad2 = (n) => (n < 10 ? '0' : '') + n;
  function num(n) {
    try { return n.toLocaleString(ui.lang === 'pt-BR' ? 'pt-BR' : 'en-US'); } catch (e) { return String(n); }
  }

  // The Area strip: the species the Pokédex already knows live here, seen or caught. The game sends nothing else.
  function areaStrip(where, L) {
    if (!isObj(where) || !Array.isArray(where.area)) return null;
    const mons = where.area.filter(isObj);
    const cells = mons.map((a) => {
      const got = int(a.c, 0) === 1;
      const li = h('li', 'amon' + (got ? ' got' : ''), [
        icon(a.s), h('span', 'an', text(a.n)), h('span', 'bal', null), h('span', 'vh', ' ' + (got ? L.where.caught : L.where.seenOnly))
      ]);
      return li;
    });
    return h('section', 'area', [
      h('h4', '', L.where.area),
      cells.length ? h('ul', 'amons', cells) : h('p', 'empty small', L.where.none),
      h('p', 'note', L.where.hint)
    ]);
  }

  /* The trail: the last places the game named, kept by this page only (in memory and this tab's session storage,
     never sent anywhere): A, then B, then C. A place twice in a row is one; the newest is last. */
  const TRAIL_MAX = 6;
  const trail = { list: [], loaded: false };
  function trailStore(v) {
    try {
      if (v === undefined) return JSON.parse(sessionStorage.getItem('companion-trail') || '[]');
      sessionStorage.setItem('companion-trail', JSON.stringify(v));
    } catch (e) { /* private mode: memory only */ }
    return [];
  }
  function noteTrail(map) {
    if (!trail.loaded) { trail.loaded = true; trail.list = list(trailStore()).filter((x) => typeof x === 'string').slice(-TRAIL_MAX); }
    if (!map || trail.list[trail.list.length - 1] === map) return;
    trail.list.push(map);
    if (trail.list.length > TRAIL_MAX) trail.list.shift();
    trailStore(trail.list);
  }
  function trailEl(L) {
    if (trail.list.length < 2) return null;
    const items = [];
    trail.list.forEach((name, i) => {
      if (i) items.push(h('li', 'sep', '›'));
      items.push(h('li', i === trail.list.length - 1 ? 'here' : '', name));
    });
    return h('section', 'trail', [h('h4', '', L.where.trail), h('ol', '', items)]);
  }

  function paintWhere(s, L) {
    const where = isObj(s.where) ? s.where : null, map = where ? text(where.map) : '';
    sync('where', [map, where ? where.area : null, trail.list, hasCell(s)], (p) => {
      const to = hasCell(s) ? h('a', 'btn maplink', L.tabs.map) : null;
      if (to) to.href = '#map';
      put(p, [h('div', 'frame where', [h('div', 'lab', L.where.here), h('div', 'map', map || L.where.unknown), to]), trailEl(L), areaStrip(where, L)]); // trailEl is null until a second place
    });
  }

  function paintTrainer(s, L) {
    const t = isObj(s.trainer) ? s.trainer : null;
    sync('trainer', t, (p) => {
      if (!t) { p.appendChild(h('p', 'empty', L.trainer.none)); return; }
      const badges = list(t.badges).slice(0, 8);
      while (badges.length < 8) badges.push(0);
      const earned = badges.filter((b) => b).length;
      const play = list(t.play);
      const dex = isObj(t.dex) ? t.dex : null;
      const seen = dex ? int(dex.seen, 0) : 0, owned = dex ? int(dex.owned, 0) : 0;
      const fill = h('i');
      fill.style.width = (seen > 0 ? Math.min(100, owned * 100 / seen) : 0) + '%';
      const stars = Math.max(0, Math.min(4, int(t.stars, 0)));
      const card = h('div', 'frame tcard', [
        h('div', 'tpic', h('div', 'ico big', h('div', 'win', pic('trainer', t.pic, false)))),
        h('div', 'who', [h('span', 'name', text(t.name)), genderEl(t.gender, L), h('span', 'tid', L.trainer.id + ' ' + String(int(t.id, 0)).padStart(5, '0')),
          h('span', 'stars', stars ? [h('span', 'sr', '★'.repeat(stars)), h('span', 'vh', L.trainer.stars.replace('{n}', stars))] : null)]),
        h('div', 'kv', [
          h('div', '', [h('div', 'k', L.trainer.money), h('div', 'v', num(int(t.money, 0)))]),
          play.length === 3 ? h('div', '', [h('div', 'k', L.trainer.play),
            h('div', 'v', int(play[0], 0) + ':' + pad2(int(play[1], 0)) + ':' + pad2(int(play[2], 0)))]) : null
        ]),
        dex ? h('div', 'dex', [h('div', 'k', L.trainer.dex), h('div', 'dexbar', fill),
          h('div', 'dexn', [h('span', '', L.trainer.seen + ' ' + seen), h('span', '', L.trainer.owned + ' ' + owned)])]) : null,
        h('div', 'badges', badges.map((on, i) => {
          const el = h('span', 'bdg' + (on ? ' on' : ''));
          el.setAttribute('role', 'img');
          el.setAttribute('aria-label', L.trainer.badge + ' ' + (i + 1) + ': ' + (on ? L.trainer.earned : L.trainer.notEarned));
          return el;
        })),
        h('span', 'vh', L.trainer.badges + ' ' + earned + '/8')
      ]);
      card.dataset.stars = stars;
      p.appendChild(h('div', 'stack', card));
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
      wrap.appendChild(rows.length ? h('ul', 'frame items', rows.map((r) => h('li', '', [
        h('span', 'iname', [h('span', 'iwin', itemPic(r.id)), h('span', 'itext', [text(r.n), r.mv ? h('span', 'mv', text(r.mv)) : null])]),
        r.q == null ? null : h('span', 'iq', '×' + int(r.q, 0))
      ]))) : h('p', 'empty', L.bag.empty));
      p.appendChild(wrap);
    });
  }

  /* ---- phone control: the PIN box and the touch menu (docs/COMPANION.md, "The routes of phone control", "The PIN", "The page"). The console asks one question
     at a time (ctl.k); the page draws its buttons and sends at most one answer to it. ---- */
  function post(path, body, tok) {
    const ctl = window.AbortController ? new AbortController() : null;
    const timer = setTimeout(() => { if (ctl) ctl.abort(); }, 4000);
    const headers = { 'Content-Type': 'application/json' };
    if (tok) headers['X-Companion-Token'] = tok;
    return fetch(path, { method: 'POST', headers, body: JSON.stringify(body), cache: 'no-store', signal: ctl ? ctl.signal : undefined })
      .then((r) => r.json().then((j) => [r, isObj(j) ? j : {}], () => [r, {}]))
      .then((v) => { clearTimeout(timer); return { code: v[0].status, j: v[1], wait: int(+v[0].headers.get('Retry-After'), 0) }; }, (e) => { clearTimeout(timer); throw e; });
  }
  let flip = false;
  function say(t) { flip = !flip; $('say').textContent = t + (flip ? '\u200b' : ''); } // the live region: a changed text is read out
  const repaint = () => safe(() => paintCtl(ui.snap, lang()));
  function note(k) { ui.note = k; repaint(); setTimeout(() => { if (ui.note === k) { ui.note = ''; repaint(); } }, 3000); }

  function doPair(pin) {
    if (pair.busy || Date.now() < pair.until) return;
    pair.err = '';
    if (!/^\d{6}$/.test(pin)) pair.err = 'fmt';
    else {
      pair.busy = true;
      post('/api/pair', { pin }).then((r) => {
        pair.busy = false;
        if (r.code === 200 && TOK.test(text(r.j.tok))) { setTok(r.j.tok, 0); $('pin').value = ''; say(lang().ctl.paired); }
        else if (r.code === 401) { pair.left = int(r.j.left, 0); pair.err = pair.left === 1 ? 'pin1' : 'pin'; }
        else if (r.code === 429) {
          const wait = int(r.j.wait, 0) || r.wait || 30;
          pair.err = 'lock'; pair.until = Date.now() + 1000 * wait;
          setTimeout(repaint, 1000 * wait + 50); // the button is back the moment the lockout ends
        }
        else if (r.code === 403) pair.err = 'off';
        else { pair.err = 'other'; pair.code = r.code; }
        paintAll();
      }, () => { pair.busy = false; pair.err = 'net'; paintAll(); });
    }
    paintAll();
  }

  // One command at a time: `ui.sent` is it, from the tap until the console moves on. Every button of the menu is disabled
  // meanwhile, so a double tap cannot send twice (and `dup` covers a lost reply).
  function act(c, body, i) {
    if (ui.sent || !auth.tok) return;
    auth.n++;
    kv.set('companion.n', String(auth.n));
    ui.sent = { n: auth.n, q: c.q, body, i, t: Date.now(), maybe: false, fail: 0, again: false, retried: false, busy: false };
    try { if (navigator.vibrate) navigator.vibrate(10); } catch (e) { /* no motor */ }
    repaint();
    tx(ui.sent);
  }
  function tx(m) {
    const was = m.maybe; // an earlier try may have reached the console
    m.maybe = true; m.fail = 0;
    post('/api/do', Object.assign({ n: m.n, q: m.q }, m.body), auth.tok).then((r) => {
      if (ui.sent !== m) return; // the snapshot has moved on already
      const res = r.code === 200 ? r.j.r : r.code;
      if (res === 'ok' || res === 'busy') m.busy = res === 'busy'; // ctl.q moves on, or ctl.last ends it
      else if (res === 'dup') {
        if (was) return; // the first try did arrive: as ok
        const c = ui.snap && isObj(ui.snap.ctl) && isObj(ui.snap.ctl.last) ? int(ui.snap.ctl.last.n, 0) : 0;
        auth.n = m.n = Math.max(m.n, c) + 20; // a lost count (another tab, cleared storage): jump ahead, once
        kv.set('companion.n', String(auth.n));
        tx(m);
      } else if (res === 'timeout') hold(m);
      else if (res === 503 && !m.again) { m.again = true; m.maybe = false; setTimeout(() => { if (ui.sent === m) tx(m); }, 300); }
      else {
        ui.sent = null;
        if (res === 401) { setTok('', 0); pair.err = 'sess'; }
        else if (res === 'stale') getState().then((s) => safe(() => apply(s)), () => {});
        else if (res === 429 || res === 503) note('slow');
        else if (res === 'bad') { ui.flash = m.i; setTimeout(() => { ui.flash = -1; repaint(); }, 700); console.warn('companion: the console refused', m.body); }
        else console.warn('companion: unexpected answer', r.code, r.j);
        paintAll();
      }
    }, () => hold(m));
  }
  // no answer: the same n goes again, once, when the stream is live again (heard)
  function hold(m) {
    if (m.retried) { ui.sent = null; note('net'); return; }
    m.fail = Date.now();
    repaint();
  }
  function resend() {
    const m = ui.sent;
    if (m && m.fail && Date.now() - m.fail > 300) { m.retried = true; tx(m); repaint(); }
  }
  // the console moved on (a new question), or ended the command: the buttons come back
  function settle(c) {
    const m = ui.sent, last = isObj(c.last) ? c.last : null;
    if (m && (c.q !== m.q || (last && last.r !== 'run' && (last.n === m.n || m.busy)))) ui.sent = null;
  }

  const ACTS = ['fight', 'bag', 'mon', 'run'];
  const typeIdx = (t) => { const i = int(t, 9); return i >= 0 && i <= 17 ? i : 9; };
  function drawMenu(s, c, L) {
    const C = L.ctl, b = s.battle, types = list(s.types), foes = list(b.foe).filter(isObj), you = list(b.you).filter(isObj);
    const me = you.filter((m) => m.b === c.b)[0], m = ui.sent;
    const busy = !!m || (isObj(c.last) && c.last.r === 'run');
    const armed = ui.runQ === c.q && Date.now() - ui.runAt < 3000;
    const tgs = list(c.tg).map((t) => foes.filter((f) => f.b === t)[0] || you.filter((y) => y.b === t)[0]);
    const line = m && m.fail ? C.noans : busy ? C.sent : ui.note === 'net' ? C.e.net : C[ui.note] || '';
    const qk = [c.k, c.q, c.b].join(), fresh = ui.qk !== qk || (ui.wasBusy && !busy);
    sync('ctl', [c.k, c.q, c.b, c.back, c.mv, busy, armed, line, ui.flash, types, c.k === 'move' ? [me && me.moves, foes.map((f) => f.name)] : c.k === 'target' ? tgs : me && me.nick], (p) => {
      let n = 0;
      const mk = (cls, kids, label, body) => {
        const i = n++, el = h('button', 'mbtn ' + cls + (ui.flash === i ? ' bad' : ''), kids);
        el.type = 'button'; el.disabled = busy;
        el.setAttribute('aria-label', label);
        el.addEventListener('click', () => (typeof body === 'function' ? body() : act(c, body, i)));
        return el;
      };
      const who = (x) => text(x.nick) || text(x.name);
      let ask = '', btns = [];
      if (c.k === 'action') {
        ask = fmt(C.ask, { n: me ? who(me) : '' });
        btns = ACTS.map((a) => {
          const out = a === 'bag' || a === 'mon', go = a === 'run' && armed;
          return mk(a + (go ? ' armed' : ''), [h('span', '', go ? C.again : C[a]), out ? h('small', '', C.onc) : null], C[a] + (out ? ' ' + C.onc : ''),
            a === 'run' && !armed ? () => { ui.runQ = c.q; ui.runAt = Date.now(); say(C.again); repaint(); setTimeout(repaint, 3100); } : { a });
        });
      } else if (c.k === 'move') {
        ask = C.mv;
        btns = list(me && me.moves).slice(0, int(c.mv, 4)).map((x, i) => {
          const t = typeIdx(x.t), pp = int(x.pp, -1);
          return mk('mv t' + t + (pp === 0 ? ' dry' : ''), [h('span', 'mname', text(x.n)), h('div', 'top1', [typeChip(x.t, types), ppEl(x, L)]), effMarks(x.eff, foes, L)],
            fmt(C.mvA, { n: text(x.n), t: text(types[t]), a: pp, b: int(x.max, 0) }), { a: 'move', m: i });
        });
      } else if (c.k === 'target') {
        ask = C.tg;
        btns = tgs.map((x, i) => {
          if (!x) return null;
          const foe = foes.indexOf(x) >= 0, steps = foe ? Math.max(0, Math.min(48, int(x.bar, 0))) : scaled(int(x.hp, 0), int(x.max, 0));
          return mk('tg', [h('div', 'l1', [h('span', 'nick', who(x)), typeof x.lv === 'number' ? h('span', 'lv', L.lv + ' ' + int(x.lv, 0)) : null]),
            h('span', 'side', foe ? C.foe : C.ally), hpBar('t' + c.tg[i], steps, false, L.hp)],
            fmt(C.tgA, { n: who(x), s: foe ? C.foe : C.ally, v: L.lv + ' ' + int(x.lv, 0) }), { a: 'target', t: c.tg[i] });
        });
      } else {
        p.appendChild(h('p', 'pending wait', [h('i', 'spin'), C.wait]));
        return;
      }
      p.appendChild(h('p', 'ask', ask));
      p.appendChild(h('div', 'mgrid k-' + c.k, btns));
      if (c.back) p.appendChild(mk('back', C.back, C.back, { a: 'back' }));
      if (line) p.appendChild(h('p', 'sent', line));
    });
    ui.qk = qk; ui.wasBusy = busy;
    if (c.k && ui.qk !== ui.said) {
      ui.said = ui.qk;
      const names = c.k === 'action' ? ACTS.map((a) => C[a]) : c.k === 'move' ? list(me && me.moves).slice(0, int(c.mv, 4)).map((x) => text(x.n)) : tgs.filter(Boolean).map((x) => text(x.nick) || text(x.name));
      say(c.k === 'action' ? fmt(C.turn, { l: names.join(', ') }) : (c.k === 'move' ? C.mv : C.tg) + ': ' + names.join(', '));
    }
    if (fresh && c.k && !busy && ui.tab === 'battle') { const f = panels.ctl.querySelector('button:not(:disabled)'); if (f) { f.focus({ preventScroll: true }); panels.ctl.scrollIntoView({ block: 'nearest' }); } }
  }

  function paintCtl(s, L) {
    if (!s) return;
    const c = isObj(s.ctl) ? s.ctl : null, C = L.ctl;
    if (!c && auth.tok) setTok('', 0); // control was turned off on the console: the token is dead
    if (c) settle(c);
    const open = !!c && !auth.tok;
    if (pair.until && Date.now() >= pair.until) { pair.until = 0; if (pair.err === 'lock') pair.err = ''; }
    const wait = Math.ceil((pair.until - Date.now()) / 1000), e = open && pair.err ? fmt(C.e[pair.err], { n: pair.left, s: wait, c: pair.code }) : '';
    $('pair').hidden = !open;
    $('pair-e').hidden = !e;
    $('pair-e').textContent = e;
    $('pair-go').disabled = pair.busy || wait > 0;
    $('play').hidden = !open || ui.tab === 'battle';
    $('forget').hidden = !(c && auth.tok);
    const live = !!c && !!auth.tok && isObj(s.battle);
    $('ctl').hidden = !live;
    if (live) drawMenu(s, c, L);
  }

  /* ---- the Hoenn map (docs/COMPANION.md, "The Hoenn map"): map.js draws it, this is the tab around it. The picture is asked for once,
     when the tab is first opened, and kept in memory only. ---- */
  const mapx = { view: null, st: '', at: 0, on: false, mark: '' };
  const hasCell = (s) => !!s && isObj(s.where) && Array.isArray(s.where.cell);
  function loadMap() {
    mapx.st = 'load'; mapx.at = Date.now();
    artBytes('/api/region', 16).then((u8) => {
      const region = HoennMap.decode(u8.buffer);
      mapx.st = 'ok'; mapx.on = true;
      $('mapbox').hidden = false;
      mapx.view = HoennMap.create($('map'), region, { art: ART, onMark: (k) => { mapx.mark = k ? text(k.n) : ''; paintMap(ui.snap, lang()); } });
      paintAll();
    }).catch(() => { mapx.st = 'err'; paintAll(); });
  }
  function paintMap(s, L) {
    if (!s) return;
    const M = L.map, show = ui.tab === 'map' && hasCell(s);
    if (show && (!mapx.st || (mapx.st === 'err' && Date.now() - mapx.at > 15000))) loadMap();
    const v = mapx.view;
    if (v) { v.update(s); if (show !== mapx.on) { mapx.on = show; v.setActive(show); } }
    $('mapbox').hidden = mapx.st !== 'ok';
    $('m-note').hidden = !(show && mapx.st !== 'ok');
    $('m-note').textContent = mapx.st === 'err' ? M.err : M.load;
    const k = list(s.where && s.where.marks).filter((x) => x.n === mapx.mark)[0], chip = $('m-chip');
    chip.hidden = !k;
    if (k) { chip.className = 'mapchip ' + (k.f ? 'fly' : 'no'); chip.textContent = text(k.n) + ': ' + (k.f ? M.fly : M.no).toLowerCase(); }
  }

  /* ---- the link: one state, and the gem that shows it ---- */
  function linkState() {
    if (net.fails >= 3) return 'down';
    if (!net.live) return ui.snap ? 'retry' : 'connecting';
    if (Date.now() - net.lastEventAt > STALE_MS) return 'retry';
    return ui.snap && ui.snap.scene === 'title' ? 'none' : 'live';
  }
  const GEM = { live: 'live', none: 'none', down: 'none', retry: 'wait', connecting: 'wait' };

  function paintNet() {
    const L = lang(), state = linkState();
    const ago = Math.max(0, Math.round((Date.now() - net.lastEventAt) / 1000));
    let line = L.link[state];
    if ((state === 'retry' || state === 'down') && net.lastEventAt && ago >= 2) line += ' · ' + L.link.ago.replace('{n}', ago);
    $('link').textContent = line;
    const gem = $('gem');
    gem.dataset.state = GEM[state];
    gem.setAttribute('aria-label', L.link[state]);
    const banner = $('banner');
    banner.hidden = state !== 'down';
    banner.textContent = state === 'down' ? L.down : '';
    document.body.classList.toggle('stale', state === 'down');
  }

  /* ---- shell: labels, tabs, messages ---- */
  function paintShell() {
    const L = lang(), s = ui.snap;
    if (ui.shellLang !== ui.lang) {
      ui.shellLang = ui.lang;
      root.lang = ui.lang;
      document.title = L.title;
      TABS.forEach((t) => { $('t-' + t).lastChild.textContent = L.tabs[t]; });
      safe(measure); // the names changed length
      $('lic').textContent = L.lic;
      $('awake-note').textContent = L.awake.note;
      const C = L.ctl, M = L.map;
      $('play').textContent = C.playS; $('play').setAttribute('aria-label', C.play);
      $('pair-h').textContent = C.play; $('pair-p').textContent = C.hint; $('pair-go').textContent = C.pair; $('forget').textContent = C.forget;
      $('map').setAttribute('aria-label', M.aria);
      [['m-in', 'inA'], ['m-out', 'outA'], ['m-fit', 'fitA'], ['m-me', 'meA']].forEach((b) => $(b[0]).setAttribute('aria-label', M[b[1]]));
      $('m-fit').textContent = M.fit; $('m-me').textContent = M.me;
      $('lg-me').textContent = M.you; $('lg-fly').textContent = M.fly; $('lg-no').textContent = M.no;
    }
    $('t-map').hidden = !hasCell(s);
    document.body.dataset.tab = ui.tab;
    TABS.forEach((t) => $('t-' + t).setAttribute('aria-selected', String(t === ui.tab)));
    $('t-battle').classList.toggle('live', !!s && s.scene === 'battle' && ui.tab !== 'battle');
    $('theme').textContent = L.theme[ui.theme];
    $('theme').setAttribute('aria-label', L.theme.label + ': ' + L.theme[ui.theme]);
    $('awake').textContent = awake.on ? L.awake.off : L.awake.on;
    $('awake').setAttribute('aria-pressed', String(awake.on));
    if (awake.failed) $('awake-note').textContent = L.awake.fail; else $('awake-note').textContent = L.awake.note;
    $('place').textContent = s && isObj(s.where) && text(s.where.map) ? text(s.where.map) : L.title;
    let title = '', hint = '', showData = false;
    if (ui.versionBad) { title = L.update; hint = L.updateHint; }
    else if (!s) title = L.waiting;
    else if (s.scene === 'title') { title = L.noGame; hint = L.noGameHint; }
    else showData = true;
    $('msg-title').textContent = title;
    $('msg-hint').textContent = hint;
    $('msg').hidden = showData;
    document.body.classList.toggle('nodata', !showData);
    const gender = s && isObj(s.trainer) ? s.trainer.gender : '';
    root.dataset.gender = gender === 'F' ? 'F' : 'M';
  }

  function paintAll() {
    safe(paintShell);
    if (ui.snap && !ui.versionBad) {
      const s = ui.snap, L = lang();
      [paintParty, paintBattle, paintWhere, paintTrainer, paintBag, paintCtl, paintMap].forEach((fn) => safe(() => fn(s, L)));
    }
    safe(paintNet);
  }

  function showTab(name, byUser) {
    if (TABS.indexOf(name) < 0) return;
    const was = ui.tab;
    if (byUser && name !== ui.tab) ui.auto = false;
    ui.tab = name;
    paintAll();
    if (byUser) window.scrollTo(0, 0);
    if (name !== was) {
      const el = $('p-' + (wide() && name === 'party' ? 'detail' : name));
      slide(el, TABS.indexOf(name) > TABS.indexOf(was) ? 24 : -24, tok('--t-page'));
    }
  }

  // The Battle tab opens when a battle starts and the page goes back when it ends, unless the user picked a tab in
  // between or touched the page in the last 3 s.
  function autoTab(was, now) {
    if (now === 'battle' && was !== 'battle') {
      const busy = Date.now() - ui.touchedAt < 3000 && was !== null;
      if (ui.tab !== 'battle' && !busy && !(was === null && ui.explicitTab)) {
        ui.prevTab = ui.tab; ui.tab = 'battle'; ui.auto = true;
        return true;
      }
    } else if (was === 'battle' && now !== 'battle') {
      if (ui.auto && ui.tab === 'battle') ui.tab = ui.prevTab;
      ui.auto = false;
    }
    return false;
  }

  // what the idle dim watches: everything but the play time and the counter
  let lastSig = '';
  function apply(s) {
    if (!isObj(s)) return;
    if (Math.floor(Number(s.v)) !== SUPPORTED_V) { ui.versionBad = true; paintAll(); return; }
    ui.versionBad = false;
    if (s.scene !== 'title' && isObj(s.where)) safe(() => noteTrail(text(s.where.map)));
    if (typeof s.frame === 'number') safe(() => loadFrame(int(s.frame, 0)));
    const was = ui.snap ? ui.snap.scene : null;
    ui.snap = s; // a seq that went backwards is a restarted game: it is painted like any other
    ui.lang = s.lang === 'pt-BR' ? 'pt-BR' : 'en';
    const sig = JSON.stringify([s.scene, s.where, s.party, s.battle, s.bag, isObj(s.trainer) ? [s.trainer.name, s.trainer.money, s.trainer.badges, s.trainer.dex] : 0]);
    if (sig !== lastSig) { lastSig = sig; bump(); }
    if (ui.tab === 'map' && !hasCell(s)) ui.tab = 'where'; // the Map tab is the PokéNav's
    const opened = autoTab(was, s.scene);
    paintAll();
    if (opened) slide($('p-battle'), 0, tok('--t-fade'));
  }

  /* ---- connection: first paint from /api/state, then SSE; polling when SSE keeps failing ---- */
  const getState = () => fetchBody('/api/state', 'json');

  function heard() { net.lastEventAt = Date.now(); net.fails = 0; net.live = true; resend(); }

  function stop() {
    net.gen++;
    clearTimeout(net.timer);
    if (net.es) { net.es.close(); net.es = null; }
  }

  function poll() {
    stop();
    const gen = net.gen;
    let failed = false;
    const tick = () => {
      getState().then((s) => {
        if (gen !== net.gen) return;
        heard();
        safe(() => apply(s));
        if (failed) connect(); // the game was gone and is back: the stream is worth another try
      }, () => {
        if (gen !== net.gen) return;
        failed = true; net.fails++; net.live = false;
        paintNet();
      }).then(() => { if (gen === net.gen) net.timer = setTimeout(tick, 1000); });
    };
    tick();
  }

  function openStream() {
    const es = new EventSource('/api/events');
    net.es = es;
    es.onopen = () => { if (es !== net.es) return; heard(); paintNet(); };
    es.onmessage = (e) => {
      if (es !== net.es) return;
      heard();
      let s = null;
      try { s = JSON.parse(e.data); } catch (err) { return; }
      safe(() => apply(s));
    };
    es.addEventListener('hb', () => { if (es === net.es) { heard(); paintNet(); } });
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
    net.fails = 0; net.live = false; net.lastEventAt = net.lastResume = Date.now();
    paintNet();
    if (!window.EventSource) { poll(); return; }
    openStream();
    const gen = net.gen;
    getState().then((s) => { if (gen === net.gen && !ui.snap) { heard(); apply(s); } }, () => {});
  }

  // a phone that slept, a tab that came back, a network that returned: rebuild the stream unless it is plainly healthy
  function resume() {
    const now = Date.now();
    if (now - net.lastResume < 2000) return;
    if (net.es && net.es.readyState === 1 && net.live && now - net.lastEventAt < 3000) return;
    connect();
  }

  /* ---- theme: Auto follows the system, never forces dark ---- */
  const dark = window.matchMedia ? matchMedia('(prefers-color-scheme: dark)') : null;
  const keep = { get: () => kv.get('companion-theme'), set: (v) => kv.set('companion-theme', v) };
  function applyTheme() {
    const scheme = ui.theme === 'auto' ? (dark && dark.matches ? 'night' : 'day') : ui.theme;
    root.dataset.scheme = scheme;
    root.dataset.theme = ui.theme;
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.setAttribute('content', getComputedStyle(root).getPropertyValue('--bg').trim());
  }
  function setTheme(mode, save) {
    ui.theme = mode;
    if (save) keep.set(mode);
    applyTheme();
    paintShell();
  }
  const themeName = (x) => (x === 'light' ? 'day' : x === 'dark' ? 'night' : THEMES.indexOf(x) >= 0 ? x : null);

  /* ---- keep the screen on: Wake Lock where the page may use it, else a tiny muted looping video (NoSleep style) ---- */
  const awake = { on: false, lock: null, video: null, failed: false };
  function playVideo() {
    if (!awake.video) {
      const v = document.createElement('video');
      v.muted = true; v.loop = true; v.playsInline = true;
      v.setAttribute('muted', ''); v.setAttribute('playsinline', ''); v.setAttribute('aria-hidden', 'true');
      v.className = 'keepawake';
      [['mp4', 'video/mp4'], ['webm', 'video/webm']].forEach((t) => {
        const src = document.createElement('source');
        src.src = '/keepawake.' + t[0]; src.type = t[1];
        v.appendChild(src);
      });
      document.body.appendChild(v);
      awake.video = v;
    }
    return awake.video.play();
  }
  function toggleAwake() {
    if (awake.on) {
      awake.on = false;
      if (awake.lock) { awake.lock.release().catch(() => {}); awake.lock = null; }
      if (awake.video) awake.video.pause();
      paintShell();
      return;
    }
    awake.failed = false;
    const viaVideo = () => Promise.resolve().then(playVideo).then(() => { awake.on = true; }, () => { awake.failed = true; });
    const first = navigator.wakeLock && window.isSecureContext
      ? navigator.wakeLock.request('screen').then((l) => { awake.lock = l; awake.on = true; l.addEventListener('release', () => { if (awake.lock === l) awake.lock = null; }); }, viaVideo)
      : viaVideo();
    first.then(paintShell);
  }

  /* ---- after 60 s with nothing new the chrome dims a little (long sessions on an OLED) ---- */
  let lastChange = Date.now();
  function bump() {
    lastChange = Date.now();
    document.body.classList.remove('dim');
  }

  /* ---- the screen: the game's pictures at whole device pixels, and the bars' real sizes ---- */
  // One game pixel is drawn --g1, --g15 and --g2 CSS px wide (1, 1.5 and 2 pixels of the game per CSS pixel), each
  // snapped to a whole number of device pixels: a screen with a ratio of 2.8125 draws 3, 4 and 6, so the game's
  // pictures, the window frame and the HP bars are never blurred or uneven. app.css holds 1, 1.5 and 2 px as the fallback.
  function fitScreen() {
    const dpr = window.devicePixelRatio || 1;
    [['--g1', 1], ['--g15', 1.5], ['--g2', 2]].forEach((p) => root.style.setProperty(p[0], (Math.max(1, Math.round(p[1] * dpr)) / dpr).toFixed(5) + 'px'));
  }
  // The tab bar's and the header's real heights (they grow with the font size), so the page never ends behind the bar
  // and a pane that sticks knows how much of the screen it has. A bar at the bottom or a rail at the left, whichever
  // app.css chose for this screen.
  function measure() {
    const bar = $('rail'), top = document.querySelector('.top');
    if (bar && bar.offsetWidth > 0) {
      const r = bar.getBoundingClientRect(), side = r.height > r.width;
      root.style.setProperty('--rail-h', side ? '0px' : Math.ceil(r.height) + 'px');
      root.style.setProperty('--rail-w', side ? Math.ceil(r.width) + 'px' : '0px');
    }
    if (top) root.style.setProperty('--top-h', getComputedStyle(top).position === 'sticky' ? Math.ceil(top.getBoundingClientRect().height) + 'px' : '0px');
    fitTabs();
  }
  // The tab names are one line each and a tab is a fifth of the screen wide: with a large font (Android's setting
  // multiplies the page's text) "Treinador" is wider than its tab. Scale the labels down together until the widest fits
  // (a bar at the bottom only: a rail at the left is as wide as its widest name).
  function fitTabs() {
    const bar = $('rail');
    if (!bar || bar.offsetWidth === 0) return;
    let fit = 1;
    if (bar.offsetHeight < bar.offsetWidth) {
      const prev = parseFloat(root.style.getPropertyValue('--tab-fit')) || 1;
      let ratio = 0; // the widest name against its tab, at the size it has now
      Array.prototype.forEach.call(bar.querySelectorAll('.tab'), (t) => {
        const l = t.querySelector('.lbl');
        if (l) ratio = Math.max(ratio, l.getBoundingClientRect().width / Math.max(1, t.clientWidth - 2));
      });
      fit = ratio > 1 ? prev / ratio : ratio < 0.85 && prev < 1 ? Math.min(1, prev / (ratio / 0.95)) : prev;
      fit = Math.max(0.7, Math.min(1, fit));
    }
    root.style.setProperty('--tab-fit', fit.toFixed(3));
  }
  function watchScreen() {
    safe(fitScreen); safe(measure);
    addEventListener('resize', () => { safe(fitScreen); safe(measure); });
    if (document.fonts && document.fonts.addEventListener) document.fonts.addEventListener('loadingdone', () => safe(measure)); // the names change width when their font arrives
    if (window.ResizeObserver) {
      const ro = new ResizeObserver(() => safe(measure));
      ro.observe($('rail')); ro.observe(document.querySelector('.top'));
    }
  }

  /* ---- start ---- */
  function init() {
    watchScreen();
    TABS.forEach((t) => { panels[t] = $('p-' + t); });
    panels.detail = $('p-detail');
    panels.strip = h('div');
    panels.party.grid = h('div', 'grid');
    panels.party.note = h('p', 'empty');
    panels.party.appendChild(panels.party.grid);
    panels.party.appendChild(panels.party.note);
    const b = panels.battle;
    b.none = h('p', 'empty');
    b.kinds = h('div', 'kinds');
    b.foes = h('div', 'stack'); b.you = h('div', 'stack');
    b.wait = h('p', 'pending');
    b.vs = h('div', 'vs');
    b.body = h('div', null, [b.kinds, b.foes, b.wait, b.vs, b.you, panels.strip]);
    b.appendChild(b.none);
    b.appendChild(b.body);
    panels.ctl = $('ctl');
    b.appendChild($('pair')); b.appendChild(panels.ctl); // under the plates

    $('rail').addEventListener('click', (e) => {
      const t = e.target.closest ? e.target.closest('.tab') : null;
      if (t) showTab(t.dataset.tab, true);
    });
    panels.bag.addEventListener('click', (e) => {
      const t = e.target.closest ? e.target.closest('.pk') : null;
      if (t) { ui.pocket = t.dataset.pocket; paintAll(); }
    });
    // two panes: a tap on a card picks the Pokémon the right pane shows, and the card does not open
    panels.party.addEventListener('click', (e) => {
      const card = e.target.closest ? e.target.closest('.mon') : null;
      if (!card || !wide()) return;
      e.preventDefault();
      if (!card.classList.contains('egg')) { ui.sel = +card.dataset.slot; paintAll(); }
    });
    panels.where.addEventListener('click', (e) => {
      const a = e.target.closest ? e.target.closest('.maplink') : null;
      if (a) { e.preventDefault(); showTab('map', true); }
    });
    $('pair-f').addEventListener('submit', (e) => { e.preventDefault(); doPair($('pin').value.trim()); });
    $('pin').addEventListener('input', (e) => { e.target.value = e.target.value.replace(/\D/g, ''); });
    $('play').addEventListener('click', () => { showTab('battle', true); $('pin').focus(); });
    $('forget').addEventListener('click', () => {
      const t = auth.tok;
      setTok('', 0);
      paintAll();
      if (t) post('/api/unpair', {}, t).then(() => {}, () => {});
    });
    [['m-in', (v) => v.step(1)], ['m-out', (v) => v.step(-1)], ['m-fit', (v) => v.fitView()], ['m-me', (v) => v.me()]].forEach((b) => {
      $(b[0]).addEventListener('click', () => { if (mapx.view) b[1](mapx.view); });
    });
    $('theme').addEventListener('click', () => setTheme(THEMES[(THEMES.indexOf(ui.theme) + 1) % THEMES.length], true));
    $('awake').addEventListener('click', toggleAwake);
    ['pointerdown', 'keydown', 'touchstart', 'wheel'].forEach((ev) => addEventListener(ev, () => { ui.touchedAt = Date.now(); bump(); }, { passive: true }));
    addEventListener('scroll', () => { ui.touchedAt = Date.now(); }, { passive: true });
    if (dark && dark.addEventListener) dark.addEventListener('change', () => { if (ui.theme === 'auto') applyTheme(); });

    // free the game's one of four client slots at once, and rebuild after the browser's back/forward cache
    addEventListener('pagehide', stop);
    addEventListener('pageshow', resume);
    addEventListener('focus', resume);
    addEventListener('online', resume);
    document.addEventListener('visibilitychange', () => {
      document.body.classList.toggle('bg', document.hidden);
      if (document.hidden) return;
      resume();
      if (awake.on && awake.lock === null && navigator.wakeLock && window.isSecureContext) {
        navigator.wakeLock.request('screen').then((l) => { awake.lock = l; }, () => {});
      }
    });
    setInterval(() => {
      if (document.hidden) return;
      if (net.lastEventAt && Date.now() - net.lastEventAt > DEAD_MS) connect(); // not even a heartbeat
      paintNet();
      if (pair.until) repaint(); // the lockout's countdown
      if (ui.sent && Date.now() - ui.sent.t > 8000) { ui.sent = null; repaint(); } // the console never answered: the buttons come back
      if (Date.now() - lastChange > 60000) document.body.classList.add('dim');
    }, 1000);

    const want = params.get('tab');
    if (TABS.indexOf(want) >= 0) { ui.tab = want; ui.prevTab = want; ui.explicitTab = true; }
    ui.theme = themeName(params.get('theme')) || themeName(keep.get()) || 'auto';
    applyTheme();
    paintAll();
    connect();
    loadFonts();
  }

  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else init();
})();
