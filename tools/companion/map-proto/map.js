// PROTOTYPE (docs/COMPANION.md, v2): the Hoenn map on the phone. Decodes what /api/region serves (the game's own region
// map picture, from the owner's ROM at runtime), draws it on a canvas at a whole number of device pixels per game pixel,
// with the player's dot and the marks the snapshot names, in the page's own art. Pan with one finger, pinch with two,
// double tap to zoom in, the wheel on a desktop. The page's real version goes in web/companion/app.js (v2).
'use strict';
function decodeRegion(buf) {
  const v = new DataView(buf), u8 = new Uint8Array(buf);
  if (String.fromCharCode(...u8.subarray(0, 4)) !== 'HRM1') throw new Error('not a region map');
  const tw = u8[4], th = u8[5], ox = u8[6], oy = u8[7], cols = u8[8], rows = u8[9], first = u8[10], ncol = u8[11];
  const ntiles = v.getUint16(12, true), nsec = v.getUint16(14, true);
  let at = 16;
  const pal = [];
  for (let i = 0; i < ncol; i++, at += 2) {
    const c = v.getUint16(at, true);
    pal.push([(c & 31) * 255 / 31 | 0, ((c >> 5) & 31) * 255 / 31 | 0, ((c >> 10) & 31) * 255 / 31 | 0]);
  }
  const tiles = u8.subarray(at, at + ntiles * 64); at += ntiles * 64;
  const map = u8.subarray(at, at + tw * th); at += tw * th;
  const grid = u8.subarray(at, at + cols * rows); at += cols * rows;
  const sections = [];
  for (let i = 0; i < nsec; i++, at += 4) sections.push({ x: u8[at], y: u8[at + 1], w: u8[at + 2], h: u8[at + 3] });
  const cv = document.createElement('canvas');
  cv.width = tw * 8; cv.height = th * 8;
  const g = cv.getContext('2d'), img = g.createImageData(cv.width, cv.height);
  for (let ty = 0; ty < th; ty++) for (let tx = 0; tx < tw; tx++) {
    const t = map[ty * tw + tx];
    for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
      const p = tiles[t * 64 + y * 8 + x], c = pal[p - first] || [0, 0, 0], o = ((ty * 8 + y) * cv.width + tx * 8 + x) * 4;
      img.data[o] = c[0]; img.data[o + 1] = c[1]; img.data[o + 2] = c[2]; img.data[o + 3] = 255;
    }
  }
  g.putImageData(img, 0, 0);
  return { canvas: cv, ox, oy, cols, rows, grid, sections, w: cv.width, h: cv.height };
}

function mapView(canvas, region, snap, opts = {}) {
  const dpr = window.devicePixelRatio || 1, ctx = canvas.getContext('2d');
  const where = (snap && snap.where) || {};
  const st = { z: 1, x: 0, y: 0 }; // device pixels per game pixel, and the picture's top left in device pixels
  const size = () => ({ w: canvas.width, h: canvas.height });
  const fit = () => Math.max(1, Math.floor(Math.min(size().w / region.w, size().h / region.h)));
  const clampZ = (z) => Math.min(Math.max(z, Math.min(fit(), 1)), 12 * dpr);
  function clamp() {
    const { w, h } = size(), iw = region.w * st.z, ih = region.h * st.z;
    st.x = iw <= w ? (w - iw) / 2 : Math.min(0, Math.max(w - iw, st.x));
    st.y = ih <= h ? (h - ih) / 2 : Math.min(0, Math.max(h - ih, st.y));
  }
  function zoomAt(z, px, py) {  // keep the game pixel under (px, py) where it is
    z = clampZ(z);
    const gx = (px - st.x) / st.z, gy = (py - st.y) / st.z;
    st.z = z; st.x = px - gx * z; st.y = py - gy * z; clamp(); draw();
  }
  function focus(cx, cy, z) {   // a tile of the picture to the middle
    st.z = clampZ(z);
    st.x = size().w / 2 - (cx * 8 + 4) * st.z; st.y = size().h / 2 - (cy * 8 + 4) * st.z; clamp(); draw();
  }
  function draw() {
    const { w, h } = size();
    ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.clearRect(0, 0, w, h);
    ctx.fillStyle = '#9db8ff'; ctx.fillRect(0, 0, w, h);
    ctx.imageSmoothingEnabled = false;
    ctx.setTransform(st.z, 0, 0, st.z, st.x, st.y);
    ctx.drawImage(region.canvas, 0, 0);
    for (const m of where.marks || []) {   // the game's marks, in the page's own art: a ring around the section
      const s = region.sections[m.s]; if (!s) continue;
      ctx.lineWidth = 1.4 / st.z * dpr; ctx.strokeStyle = m.f ? '#c4161c' : '#5c6678';
      ctx.strokeRect((s.x + region.ox) * 8 - 1, (s.y + region.oy) * 8 - 1, s.w * 8 + 2, s.h * 8 + 2);
      if (st.z >= 3 * dpr) { ctx.fillStyle = '#10243a'; ctx.font = `${7}px "Pixelify Sans", monospace`; ctx.fillText(m.n, (s.x + region.ox) * 8, (s.y + region.oy + s.h) * 8 + 9); }
    }
    if (where.cell) {                      // the player: a dot with a ring, where the PokeNav's icon is
      const cx = where.cell[0] * 8 + 4, cy = where.cell[1] * 8 + 4;
      ctx.beginPath(); ctx.arc(cx, cy, 5, 0, 7); ctx.fillStyle = '#ffd400'; ctx.fill();
      ctx.lineWidth = 1.5; ctx.strokeStyle = '#1a1a1a'; ctx.stroke();
    }
  }
  // gestures: pointer events, one finger pans, two pinch about their middle
  const ptr = new Map();
  let last = null;
  canvas.style.touchAction = 'none';
  canvas.addEventListener('pointerdown', (e) => {
    canvas.setPointerCapture(e.pointerId); ptr.set(e.pointerId, [e.offsetX * dpr, e.offsetY * dpr]);
    last = ptr.size === 1 ? { n: 1, x: e.offsetX * dpr, y: e.offsetY * dpr } : null; // the first move already pans
  });
  canvas.addEventListener('pointermove', (e) => {
    if (!ptr.has(e.pointerId)) return;
    ptr.set(e.pointerId, [e.offsetX * dpr, e.offsetY * dpr]);
    const p = [...ptr.values()];
    if (p.length === 1) {
      if (last && last.n === 1) { st.x += p[0][0] - last.x; st.y += p[0][1] - last.y; clamp(); draw(); }
      last = { n: 1, x: p[0][0], y: p[0][1] };
    } else if (p.length >= 2) {
      const mx = (p[0][0] + p[1][0]) / 2, my = (p[0][1] + p[1][1]) / 2, d = Math.hypot(p[0][0] - p[1][0], p[0][1] - p[1][1]);
      if (last && last.n === 2) { st.x += mx - last.x; st.y += my - last.y; zoomAt(st.z * d / last.d, mx, my); }
      last = { n: 2, x: mx, y: my, d };
    }
  });
  const up = (e) => { ptr.delete(e.pointerId); last = null; };
  canvas.addEventListener('pointerup', up); canvas.addEventListener('pointercancel', up);
  canvas.addEventListener('wheel', (e) => { e.preventDefault(); zoomAt(st.z * (e.deltaY < 0 ? 1.25 : 0.8), e.offsetX * dpr, e.offsetY * dpr); }, { passive: false });
  canvas.addEventListener('dblclick', (e) => zoomAt(st.z * 2, e.offsetX * dpr, e.offsetY * dpr));
  new ResizeObserver(() => { canvas.width = canvas.clientWidth * dpr; canvas.height = canvas.clientHeight * dpr; if (!st.set) { st.z = fit(); st.set = true; } clamp(); draw(); }).observe(canvas);
  return { zoomAt, focus, draw, state: st, fit, me: () => where.cell && focus(where.cell[0], where.cell[1], Math.max(st.z, 4 * dpr)) };
}
