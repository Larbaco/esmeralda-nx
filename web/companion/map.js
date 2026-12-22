/*
 * The Hoenn map of the companion page (docs/COMPANION.md, "The Hoenn map").
 *
 * decode(buffer) reads what GET /api/region serves: the game's own region map picture (tiles, palette, tile map), the grid of
 * sections under the PokeNav's cursor and every section's rectangle, all read from the player's ROM by the console at start-up
 * (nothing of it is in this file, the bundle or the repo). create(canvas, region, options) draws it and answers touches:
 *
 *   - the picture at a whole number of device pixels to a game pixel when at rest (pinch and wheel pass through fractions, then
 *     settle), never smaller than the fit and never bigger than 12 CSS pixels, never out of the view (smaller than the view,
 *     it is centred);
 *   - one finger or the mouse pans; two fingers pinch about their middle; the wheel and a double click zoom about the pointer;
 *     the keys do the same on a desktop (arrows, + and -, F fits, M finds the player);
 *   - the player: a dot with a ring that pulses (not with prefers-reduced-motion) on where.cell;
 *   - the marks the game draws (where.marks): a ring around each marked section, solid red when the player can fly there and dashed
 *     grey when not (the shape says it as the colour does); a tap on one calls options.onMark(mark, point), which the page shows
 *     as a chip, and draws its name; a tap elsewhere calls it with null. No label is drawn at rest, so none overlaps at high zoom;
 *   - options.art = false draws a plain grid in place of the picture (the committed screenshots hold none of the game's art).
 *
 * The module knows nothing of the rest of the page: update(snapshot) gives it the place, setActive(false) stops its animation when
 * the tab is hidden.
 */
(function (root) {
  'use strict';

  var TILE = 8;
  var MAX_CSS_ZOOM = 12;
  var TAP_CSS = 8; // a touch that moves less than this is a tap
  var TAP_MS = 500;

  /** The /api/region answer as {canvas, w, h, ox, oy, cols, rows, grid, sections}. Throws on anything that is not one. */
  function decode(buf) {
    var u8 = new Uint8Array(buf);
    var v = new DataView(buf);
    if (u8.length < 16 || String.fromCharCode(u8[0], u8[1], u8[2], u8[3]) !== 'HRM1') throw new Error('not a region map');
    var tw = u8[4], th = u8[5], ox = u8[6], oy = u8[7], cols = u8[8], rows = u8[9], first = u8[10], ncol = u8[11];
    var ntiles = v.getUint16(12, true), nsec = v.getUint16(14, true);
    var need = 16 + ncol * 2 + ntiles * 64 + tw * th + cols * rows + nsec * 4;
    if (u8.length !== need || !tw || !th) throw new Error('a region map of the wrong size');
    var at = 16, pal = [], i, x, y, c;
    for (i = 0; i < ncol; i++, at += 2) {
      c = v.getUint16(at, true);
      pal.push([((c & 31) * 255 / 31) | 0, (((c >> 5) & 31) * 255 / 31) | 0, (((c >> 10) & 31) * 255 / 31) | 0]);
    }
    var tiles = u8.subarray(at, at + ntiles * 64); at += ntiles * 64;
    var map = u8.subarray(at, at + tw * th); at += tw * th;
    var grid = u8.subarray(at, at + cols * rows); at += cols * rows;
    var sections = [];
    for (i = 0; i < nsec; i++, at += 4) sections.push({ x: u8[at], y: u8[at + 1], w: u8[at + 2], h: u8[at + 3] });
    var cv = document.createElement('canvas');
    cv.width = tw * TILE;
    cv.height = th * TILE;
    var g = cv.getContext('2d');
    var img = g.createImageData(cv.width, cv.height);
    for (var ty = 0; ty < th; ty++) {
      for (var tx = 0; tx < tw; tx++) {
        var t = map[ty * tw + tx];
        for (y = 0; y < TILE; y++) {
          for (x = 0; x < TILE; x++) {
            var col = pal[tiles[t * 64 + y * TILE + x] - first] || [0, 0, 0];
            var o = ((ty * TILE + y) * cv.width + tx * TILE + x) * 4;
            img.data[o] = col[0]; img.data[o + 1] = col[1]; img.data[o + 2] = col[2]; img.data[o + 3] = 255;
          }
        }
      }
    }
    g.putImageData(img, 0, 0);
    return { canvas: cv, w: cv.width, h: cv.height, ox: ox, oy: oy, cols: cols, rows: rows, grid: grid, sections: sections };
  }

  /** The zoom (device pixels to a game pixel) that fits the picture in a view: a whole number, at least 1. */
  function fitZoom(viewW, viewH, pictureW, pictureH) {
    return Math.max(1, Math.floor(Math.min(viewW / pictureW, viewH / pictureH)));
  }

  function create(canvas, region, options) {
    var opts = options || {};
    var art = opts.art !== false;
    var ctx = canvas.getContext('2d');
    var dpr = window.devicePixelRatio || 1;
    var st = { z: 1, x: 0, y: 0, auto: true };   // z: device pixels to a game pixel; x, y: the picture's top left, device pixels
    var where = {};
    var selected = -1;                            // the index in where.marks of the tapped mark
    var active = true, destroyed = false, raf = 0, lastFrame = 0, settleTimer = 0, focal = null;
    var reduce = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : { matches: false };

    function viewW() { return canvas.width; }
    function viewH() { return canvas.height; }
    function fit() { return fitZoom(viewW(), viewH(), region.w, region.h); }
    function maxZ() { return MAX_CSS_ZOOM * dpr; }
    function clampZ(z) { return Math.min(Math.max(z, fit()), Math.max(maxZ(), fit())); }

    function clamp() {
      var iw = region.w * st.z, ih = region.h * st.z;
      st.x = iw <= viewW() ? (viewW() - iw) / 2 : Math.min(0, Math.max(viewW() - iw, st.x));
      st.y = ih <= viewH() ? (viewH() - ih) / 2 : Math.min(0, Math.max(viewH() - ih, st.y));
    }

    /** Zoom to z keeping the game pixel under (px, py), device pixels of the canvas, where it is. */
    function zoomAt(z, px, py) {
      var gx = (px - st.x) / st.z, gy = (py - st.y) / st.z;
      z = clampZ(z);
      st.auto = false;
      st.z = z;
      st.x = px - gx * z;
      st.y = py - gy * z;
      clamp();
      draw();
    }

    function settle() {
      settleTimer = 0;
      var z = clampZ(Math.round(st.z));
      if (z !== st.z) {
        var p = focal || [viewW() / 2, viewH() / 2];
        zoomAt(z, p[0], p[1]);
      } else if (st.x !== Math.round(st.x) || st.y !== Math.round(st.y)) {
        st.x = Math.round(st.x);
        st.y = Math.round(st.y);
        draw();
      }
    }

    function later() {
      if (settleTimer) clearTimeout(settleTimer);
      settleTimer = setTimeout(settle, opts.settleMs === undefined ? 160 : opts.settleMs);
    }

    /** One step to the next whole zoom, about the middle of the view: the buttons' and the keys' + and -. */
    function step(dir) {
      var z = dir > 0 ? Math.floor(st.z + 1e-6) + 1 : Math.ceil(st.z - 1e-6) - 1;
      zoomAt(z, viewW() / 2, viewH() / 2);
    }

    /** A tile of the picture (0-31, 0-19) to the middle of the view at zoom z (device pixels per game pixel). */
    function focus(cx, cy, z) {
      st.auto = false;
      st.z = clampZ(Math.round(z));
      st.x = viewW() / 2 - (cx * TILE + TILE / 2) * st.z;
      st.y = viewH() / 2 - (cy * TILE + TILE / 2) * st.z;
      clamp();
      draw();
    }

    function me() {
      if (where.cell) focus(where.cell[0], where.cell[1], Math.max(st.z, 4 * dpr));
    }

    function fitView() {
      st.auto = true;
      st.z = fit();
      clamp();
      draw();
    }

    function rect(m) {
      var s = region.sections[m.s];
      return s ? { x: (s.x + region.ox) * TILE, y: (s.y + region.oy) * TILE, w: s.w * TILE, h: s.h * TILE } : null;
    }

    function drawGrid() {
      var w = region.w, h = region.h;
      ctx.fillStyle = '#cfe0f4';
      ctx.fillRect(0, 0, w, h);
      ctx.lineWidth = 1 / st.z;
      ctx.strokeStyle = '#9db3d0';
      ctx.beginPath();
      for (var x = 0; x <= w; x += TILE) { ctx.moveTo(x, 0); ctx.lineTo(x, h); }
      for (var y = 0; y <= h; y += TILE) { ctx.moveTo(0, y); ctx.lineTo(w, y); }
      ctx.stroke();
      ctx.strokeStyle = '#5c6678';
      ctx.strokeRect(0, 0, w, h);
    }

    function ring(r, color, dashed, thick) {
      ctx.lineWidth = (thick ? 2.4 : 1.4) * dpr / st.z;
      ctx.strokeStyle = color;
      ctx.setLineDash(dashed ? [3 * dpr / st.z, 2 * dpr / st.z] : []);
      ctx.strokeRect(r.x - 1, r.y - 1, r.w + 2, r.h + 2);
      ctx.setLineDash([]);
    }

    function draw() {
      if (destroyed) return;
      var marks = where.marks || [];
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.fillStyle = '#7f9fc8';
      ctx.fillRect(0, 0, viewW(), viewH());
      ctx.imageSmoothingEnabled = false;
      ctx.setTransform(st.z, 0, 0, st.z, st.x, st.y);
      if (art) ctx.drawImage(region.canvas, 0, 0); else drawGrid();
      for (var i = 0; i < marks.length; i++) {
        var r = rect(marks[i]);
        if (r) ring(r, marks[i].f ? '#c4161c' : '#4a5568', !marks[i].f, i === selected);
      }
      if (where.cell) {
        var cx = where.cell[0] * TILE + TILE / 2, cy = where.cell[1] * TILE + TILE / 2;
        var pulse = reduce.matches ? 0 : (Math.sin(Date.now() / 380) + 1) / 2;
        ctx.beginPath();
        ctx.arc(cx, cy, 5.5 + 2.5 * pulse, 0, 6.2832);
        ctx.fillStyle = 'rgba(255, 212, 0, ' + (0.35 - 0.2 * pulse).toFixed(2) + ')';
        ctx.fill();
        ctx.beginPath();
        ctx.arc(cx, cy, 3.4, 0, 6.2832);
        ctx.fillStyle = '#ffd400';
        ctx.fill();
        ctx.lineWidth = 1.2 * dpr / st.z;
        ctx.strokeStyle = '#161616';
        ctx.stroke();
      }
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      if (selected >= 0 && marks[selected] && rect(marks[selected])) { // the tapped mark's name, in device pixels so it never scales
        var q = rect(marks[selected]);
        var size = Math.round(12 * dpr);
        ctx.font = '600 ' + size + 'px system-ui, sans-serif';
        var tw = ctx.measureText(marks[selected].n).width + 10 * dpr;
        var lx = Math.min(Math.max(st.x + q.x * st.z, 2), viewW() - tw - 2);
        var ly = st.y + q.y * st.z - size - 10 * dpr;
        if (ly < 2) ly = st.y + (q.y + q.h) * st.z + 6 * dpr;
        ctx.fillStyle = 'rgba(16, 36, 58, 0.92)';
        ctx.fillRect(lx, ly, tw, size + 6 * dpr);
        ctx.fillStyle = '#fff';
        ctx.textBaseline = 'top';
        ctx.fillText(marks[selected].n, lx + 5 * dpr, ly + 3 * dpr);
      }
    }

    function frame(t) {
      raf = 0;
      if (destroyed || !active) return;
      if (where.cell && !reduce.matches) {
        if (t - lastFrame >= 50) { lastFrame = t; draw(); }
        raf = requestAnimationFrame(frame);
      }
    }

    function animate() {
      if (!raf && active && !destroyed && where.cell && !reduce.matches) raf = requestAnimationFrame(frame);
    }

    function markAt(px, py) {
      var marks = where.marks || [], gx = (px - st.x) / st.z, gy = (py - st.y) / st.z;
      var pad = (10 * dpr) / st.z, best = -1, bestD = 1e9;
      for (var i = 0; i < marks.length; i++) {
        var r = rect(marks[i]);
        if (!r) continue;
        if (gx >= r.x - pad && gx <= r.x + r.w + pad && gy >= r.y - pad && gy <= r.y + r.h + pad) {
          var d = Math.hypot(gx - (r.x + r.w / 2), gy - (r.y + r.h / 2));
          if (d < bestD) { best = i; bestD = d; }
        }
      }
      return best;
    }

    function tap(px, py) {
      var i = markAt(px, py);
      selected = i === selected ? -1 : i;
      draw();
      if (opts.onMark) opts.onMark(selected >= 0 ? where.marks[selected] : null, { x: px / dpr, y: py / dpr });
    }

    // pointers: one pans, two pinch about their middle
    var ptr = {}, count = 0, last = null, down = null;
    function pos(e) {
      var b = canvas.getBoundingClientRect();
      return [(e.clientX - b.left) * dpr, (e.clientY - b.top) * dpr];
    }
    canvas.style.touchAction = 'none';
    canvas.addEventListener('pointerdown', function (e) {
      try { canvas.setPointerCapture(e.pointerId); } catch (err) { /* the pointer has gone */ }
      ptr[e.pointerId] = pos(e);
      count = Object.keys(ptr).length;
      var p = pos(e);
      last = count === 1 ? { n: 1, x: p[0], y: p[1] } : null;
      down = count === 1 ? { x: p[0], y: p[1], t: Date.now(), moved: 0 } : null;
    });
    canvas.addEventListener('pointermove', function (e) {
      if (!ptr[e.pointerId]) return;
      ptr[e.pointerId] = pos(e);
      var p = Object.keys(ptr).map(function (k) { return ptr[k]; });
      if (p.length === 1) {
        if (last && last.n === 1) {
          st.x += p[0][0] - last.x;
          st.y += p[0][1] - last.y;
          st.auto = false;
          clamp();
          draw();
          if (down) down.moved = Math.max(down.moved, Math.hypot(p[0][0] - down.x, p[0][1] - down.y));
        }
        last = { n: 1, x: p[0][0], y: p[0][1] };
      } else if (p.length >= 2) {
        var mx = (p[0][0] + p[1][0]) / 2, my = (p[0][1] + p[1][1]) / 2, d = Math.hypot(p[0][0] - p[1][0], p[0][1] - p[1][1]);
        down = null;
        if (last && last.n === 2 && last.d > 0) {
          st.x += mx - last.x;
          st.y += my - last.y;
          focal = [mx, my];
          zoomAt(st.z * d / last.d, mx, my);
          later();
        }
        last = { n: 2, x: mx, y: my, d: d };
      }
    });
    function release(e) {
      var wasTap = down && e.type === 'pointerup' && down.moved < TAP_CSS * dpr && Date.now() - down.t < TAP_MS;
      delete ptr[e.pointerId];
      count = Object.keys(ptr).length;
      last = null;
      if (wasTap) tap(down.x, down.y);
      down = null;
      if (!count) later();
    }
    canvas.addEventListener('pointerup', release);
    canvas.addEventListener('pointercancel', release);
    canvas.addEventListener('wheel', function (e) {
      e.preventDefault();
      var p = pos(e);
      focal = p;
      zoomAt(st.z * (e.deltaY < 0 ? 1.25 : 0.8), p[0], p[1]);
      later();
    }, { passive: false });
    canvas.addEventListener('dblclick', function (e) {
      var p = pos(e);
      zoomAt(Math.round(st.z) * 2, p[0], p[1]);
    });
    canvas.addEventListener('keydown', function (e) {
      var k = e.key, move = 40 * dpr;
      if (k === 'ArrowLeft') st.x += move;
      else if (k === 'ArrowRight') st.x -= move;
      else if (k === 'ArrowUp') st.y += move;
      else if (k === 'ArrowDown') st.y -= move;
      else if (k === '+' || k === '=') { step(1); e.preventDefault(); return; }
      else if (k === '-' || k === '_') { step(-1); e.preventDefault(); return; }
      else if (k === 'f' || k === 'F') { fitView(); e.preventDefault(); return; }
      else if (k === 'm' || k === 'M') { me(); e.preventDefault(); return; }
      else return;
      st.auto = false;
      clamp();
      draw();
      e.preventDefault();
    });

    function resize() {
      dpr = window.devicePixelRatio || 1;
      var w = Math.max(1, Math.round(canvas.clientWidth * dpr)), h = Math.max(1, Math.round(canvas.clientHeight * dpr));
      if (canvas.width !== w) canvas.width = w;
      if (canvas.height !== h) canvas.height = h;
      if (st.auto) st.z = fit();
      st.z = clampZ(st.z);
      clamp();
      draw();
    }
    var observer = window.ResizeObserver ? new ResizeObserver(resize) : null;
    if (observer) observer.observe(canvas); else window.addEventListener('resize', resize);
    resize();
    animate();

    return {
      /** The snapshot's place: where.cell and where.marks. A mark that is no longer there ends the selection. */
      update: function (snap) {
        var w = (snap && snap.where) || {};
        var name = selected >= 0 && where.marks && where.marks[selected] ? where.marks[selected].n : null;
        where = w;
        selected = -1;
        if (name !== null) (w.marks || []).forEach(function (m, i) { if (m.n === name) selected = i; });
        draw();
        animate();
      },
      setActive: function (on) { active = !!on; if (active) { resize(); animate(); } },
      zoomAt: zoomAt,
      step: step,
      focus: focus,
      me: me,
      fitView: fitView,
      fit: fit,
      settle: settle,
      markAt: markAt,
      select: function (i) { selected = i; draw(); },
      draw: draw,
      state: function () { return { z: st.z, x: st.x, y: st.y, auto: st.auto, w: viewW(), h: viewH(), dpr: dpr, selected: selected }; },
      destroy: function () {
        destroyed = true;
        if (observer) observer.disconnect(); else window.removeEventListener('resize', resize);
        if (raf) cancelAnimationFrame(raf);
        if (settleTimer) clearTimeout(settleTimer);
      }
    };
  }

  root.HoennMap = { decode: decode, create: create, fitZoom: fitZoom };
})(window);
