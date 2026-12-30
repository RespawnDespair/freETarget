import { plan, searchCard, searchPanel } from './search.js';
import { W, HH, C, SANS, MONO, clamp, lerp, smooth, on, win, text, drawCard } from './lib.js';
import { mic } from './frame.js';
import { MICS, dist, speed, search, curve, Z, cost } from './tdoa.js';
// Card 1, shot 1 of 28 December 2026 (20261228_series1.jsonl), first edge per microphone in microseconds.
const T = { N: 14.43, E: 73.17, S: 57.24, W: 0 }, c = speed(6), fit = search(T, c), HIT = [fit.x, fit.y];
export const lead = .5, tail = 1.3;
const NAME = { W: 'Bottom left', N: 'Top left', S: 'Bottom right', E: 'Top right' }, COL = { N: C.blue, S: C.green, E: C.plum, W: C.ink };
const ARR = [['W', 2.7], ['N', 4.9], ['S', 7.6], ['E', 9.5]];
const flat = d => Math.sqrt(Math.max(0, d * d - Z * Z));
const KEYS = [[1.2, 0], ...ARR.map(([n, t]) => [t, dist(...HIT, n)]), [10.9, 175]];
function front(t) { if (t <= KEYS[0][0]) return -1; for (let i = 1; i < KEYS.length; i++) if (t < KEYS[i][0]) { const [a, x] = KEYS[i - 1], [b, y] = KEYS[i]; return lerp(x, y, (t - a) / (b - a)); } return -1; }
const usAt = r => (r - dist(...HIT, 'W')) / c;
const CURVES = [['N', 13.5], ['S', 16.1], ['E', 16.7]].map(([n, at]) => ({ n, at, d: (T[n] - T.W) * c, pts: curve(n, 'W', (T[n] - T.W) * c, 104) }));
const CX = 640, CY = 490, K0 = 3.3, KS = 5.35, K1 = 7;
let S = null; export const prepare = v => { S = plan(v, fit, T, c); };
export const more = () => S.sfx;

function camera(t, T1) {
  // Look at the crossing for the residual, then the whole card for the search, then the answer.
  let k = K0, x = 0, y = 0;
  const z1 = smooth((t - 19.2) / 1.7) * (1 - smooth((t - 22.9) / .8));
  if (z1 > 0) { k = K0 * Math.pow(260 / K0, z1); const f = 1 - (K0 / k); x = HIT[0] * f; y = HIT[1] * f; }
  const z = smooth((T1 - S.from) / 1.1), back = smooth((T1 - S.to) / 1.2);
  if (z > 0) { k = lerp(lerp(K0, KS, z), K1, back); const f = (1 - K0 / K1) * back; x = fit.x * f; y = fit.y * f; }
  return { k, x, y };
}
const Hyp = (g, P, pts, upto) => { g.beginPath(); const m = Math.floor(pts.length * upto); for (let i = 0; i < m; i++) { const [a, b] = P(...pts[i]); i ? g.lineTo(a, b) : g.moveTo(a, b); } g.stroke(); };

export function draw(g, t, T1) {
  g.fillStyle = C.paper; g.fillRect(0, 0, W, HH);
  const cam = camera(t, T1), k = cam.k, P = (x, y) => [CX + (x - cam.x) * k, CY - (y - cam.y) * k], far = clamp((k / K0 - 1) / 2), zoom = k / K0 > 1.02;
  // Left: the test frame, to scale
  g.save(); if (zoom) { g.beginPath(); g.roundRect(110, 112, 1060, 780, 10); g.clip(); g.fillStyle = '#F6F3EA'; g.globalAlpha = far; g.fillRect(110, 112, 1060, 780); g.globalAlpha = 1; }
  const quiet = lerp(lerp(1, .28, on(t, 12.6, 1)), .55, on(t, 36.2, .6)), [ox, oy] = P(0, 0);
  if (k < 60) {
    g.save(); g.globalAlpha = 1 - far * .85; g.translate(ox, oy); g.scale(k / K0, k / K0); const s = K0;
    g.strokeStyle = '#C9C6BE'; g.lineWidth = 22 * s; for (const [x, y] of Object.values(MICS)) { g.beginPath(); g.moveTo(x * .8 * s, y * .8 * s); g.lineTo(x * 1.27 * s, y * 1.27 * s); g.stroke(); }
    g.fillStyle = '#C9C6BE'; g.beginPath(); g.roundRect(-85 * s, -85 * s, 170 * s, 170 * s, 5 * s); g.roundRect(-65 * s, -65 * s, 130 * s, 130 * s, 2 * s); g.fill('evenodd');
    g.fillStyle = '#F6F3EA'; g.fillRect(-65 * s, -65 * s, 130 * s, 130 * s);
    g.save(); g.beginPath(); g.rect(-65 * s, -65 * s, 130 * s, 130 * s); g.clip(); g.globalAlpha *= quiet; drawCard(g, s, { paper: false }); g.restore(); g.restore();
    g.save(); g.globalAlpha = 1 - far; for (const [n, at] of ARR) mic(g, P, k, n, on(t, at, .15) * (1 - .75 * on(t, at + .3, 1.2)) * (1 - on(t, 11, .5))); g.restore();
  }
  // Sound front
  const r = front(t);
  if (r > 0) { g.save(); const [hx, hy] = P(...HIT); g.beginPath(); g.rect(110, 90, 1060, 830); g.clip(); for (let i = 0; i < 4; i++) { const q = flat(r) - i * 7; if (q <= 0) continue; g.globalAlpha = (i ? .3 - i * .07 : 1) * (1 - smooth((t - 9.9) / .9)); g.strokeStyle = C.wave; g.lineWidth = i ? 3 : 6; g.beginPath(); g.arc(hx, hy, q * k, 0, 7); g.stroke(); } g.restore(); }
  // Hole
  const [hx, hy] = P(...HIT), hole = on(t, 1.05, .12) * (t > 23.3 ? on(t, 36.3, .4) : 1 - on(t, 11, .5));
  if (hole > 0) { g.save(); g.globalAlpha = hole; g.fillStyle = C.ink; g.beginPath(); g.arc(hx, hy, 2.25 * k, 0, 7); g.fill(); g.restore(); }
  // Hyperbolas
  const gone = 1 - on(t, 23.0, .6);
  for (const { n, at, pts } of CURVES) if (t > at && gone > 0) { g.save(); g.globalAlpha = gone; g.strokeStyle = COL[n]; g.lineWidth = 5; Hyp(g, P, pts, smooth((t - at) / 1.1)); g.restore(); }
  const cross = on(t, 17.5, .3) * (1 - on(t, 19.4, .4)); if (cross > 0) { g.save(); g.globalAlpha = cross; g.strokeStyle = C.hit; g.lineWidth = 5; g.beginPath(); g.arc(hx, hy, 24 + 30 * (1 - cross), 0, 7); g.stroke(); g.restore(); }
  const z1 = win(t, 20.6, 22.8, .35);
  if (z1 > 0) { g.save(); g.globalAlpha = z1; const [ax, ay] = P(HIT[0] - 1.8, HIT[1] - 1.25); g.strokeStyle = C.ink; g.lineWidth = 4; g.beginPath(); g.moveTo(ax, ay - 10); g.lineTo(ax, ay); g.lineTo(ax + k, ay); g.lineTo(ax + k, ay - 10); g.stroke(); text(g, '1 mm', ax + k / 2, ay - 18, { size: 28, weight: 500, align: 'center' }); g.fillStyle = C.hit; g.beginPath(); g.arc(hx, hy, 11 * on(t, 22, .3), 0, 7); g.fill(); text(g, 'best fit', hx - 22, hy + 40, { size: 30, weight: 600, color: C.hit, align: 'right', alpha: on(t, 22, .3) }); g.restore(); }
  searchCard(g, T1, S, P, k);
  g.restore();
  // Final answer with dimensions
  const e1 = on(t, 37.2, .5), e2 = on(t, 39.4, .5);
  if (t > 36.2) { g.save(); g.strokeStyle = C.hit; g.lineWidth = 6; g.globalAlpha = on(t, 36.3, .4); g.beginPath(); g.arc(hx, hy, 22, 0, 7); g.stroke(); g.restore();
    const [zx, zy] = P(0, 0); g.save(); g.fillStyle = C.ink; g.strokeStyle = C.ink; g.lineWidth = 3; g.globalAlpha = e1; const yy = zy - 110; g.beginPath(); g.moveTo(zx, zy); g.lineTo(zx, yy - 14); g.moveTo(hx, hy - 26); g.lineTo(hx, yy - 14); g.moveTo(zx, yy); g.lineTo(lerp(zx, hx, e1), yy); g.stroke(); g.restore(); label(g, '13.8 mm left', (zx + hx) / 2, yy - 40, e1);
    g.save(); g.strokeStyle = C.ink; g.lineWidth = 3; g.globalAlpha = e2; const xx = hx - 80; g.beginPath(); g.moveTo(zx, zy); g.lineTo(xx - 12, zy); g.moveTo(hx - 26, hy); g.lineTo(xx - 12, hy); g.moveTo(xx, zy); g.lineTo(xx, hy); g.stroke(); g.restore(); label(g, '3.6 mm low', xx - 112, (zy + hy) / 2, e2); }

  // Right: what the ESP32 recorded, then the maths
  const X = 1250;
  text(g, 'Shot 1, card 1, 28 December 2026, 6 °C', X, 880, { size: 26, color: C.soft });
  const p1 = 1 - on(t, 12.4, .5);
  if (p1 > 0) { g.save(); g.globalAlpha = p1; text(g, 'First edge at each microphone', X, 190, { size: 34, weight: 600 });
    const us = r > 0 ? usAt(r) : t > 10 ? 99 : -99, x0 = X, x1 = 1810, px = u => lerp(x0, x1, (u + 8) / 98);
    ARR.forEach(([n, at], i) => { const y = 300 + i * 130, o = on(t, at, .2); text(g, NAME[n], X, y - 50, { size: 28, weight: 500 }); text(g, n === 'W' ? '0 µs' : '+' + T[n].toFixed(1) + ' µs', x1, y - 50, { size: 30, font: MONO, weight: 500, align: 'right', alpha: o, color: C.wave });
      g.strokeStyle = C.line; g.lineWidth = 3; g.beginPath(); g.moveTo(x0, y + 10); g.lineTo(x1, y + 10); g.stroke();
      const e = Math.min(px(us), x1); g.strokeStyle = C.ink; g.lineWidth = 5; g.beginPath(); g.moveTo(x0, y + 10); g.lineTo(Math.min(Math.max(e, x0), px(T[n])), y + 10); if (us >= T[n]) { g.lineTo(px(T[n]), y - 32); g.lineTo(Math.max(e, px(T[n])), y - 32); } g.stroke(); });
    if (us > -8 && us < 90) { g.strokeStyle = C.wave; g.lineWidth = 3; ARR.forEach((_, i) => { g.beginPath(); g.moveTo(px(us), 260 + i * 130); g.lineTo(px(us), 316 + i * 130); g.stroke(); }); }
    text(g, '0', px(0), 760, { size: 24, font: MONO, align: 'center', color: C.soft }); text(g, '40', px(40), 760, { size: 24, font: MONO, align: 'center', color: C.soft }); text(g, '80 µs', px(80), 760, { size: 24, font: MONO, align: 'center', color: C.soft }); g.restore(); }
  const p2 = win(t, 12.8, 23.0, .5);
  if (p2 > 0) { g.save(); g.globalAlpha = p2; text(g, 'Time difference × speed of sound', X, 190, { size: 34, weight: 600 }); text(g, '0.335 mm per µs at 6 °C', X, 236, { size: 28, color: C.soft });
    CURVES.forEach(({ n, at, d }, i) => { const y = 340 + i * 150, o = on(t, at - .4, .4); g.save(); g.globalAlpha *= o; g.fillStyle = COL[n]; g.fillRect(X, y - 30, 44, 8); g.restore(); text(g, `${NAME[n]} − bottom left`, X + 64, y - 14, { size: 30, weight: 500, alpha: o }); text(g, `${T[n].toFixed(1)} µs → ${d.toFixed(1)} mm farther`, X + 64, y + 34, { size: 30, font: MONO, alpha: o, color: COL[n] }); }); g.restore(); }
  searchPanel(g, T1, S, X);
  const p4 = on(t, 36.5, .5);
  if (p4 > 0) { g.save(); g.globalAlpha = p4; text(g, 'Result', X, 190, { size: 34, weight: 600 }); text(g, 'x  −13.8 mm', X, 330, { size: 64, font: MONO, weight: 500, alpha: e1, color: C.hit }); text(g, 'y   −3.6 mm', X, 430, { size: 64, font: MONO, weight: 500, alpha: e2, color: C.hit }); text(g, 'Error left over 0.31 mm', X, 520, { size: 32, alpha: e2, color: C.soft }); g.restore(); }
}
function label(g, s, x, y, a) { if (a <= 0) return; g.save(); g.globalAlpha = a; g.font = `600 30px ${SANS}`; const w = g.measureText(s).width + 28; g.fillStyle = C.ink; g.beginPath(); g.roundRect(x - w / 2, y - 24, w, 48, 6); g.fill(); g.fillStyle = '#fff'; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(s, x, y + 1); g.restore(); }
export const sfx = [{ t: 1.05, kind: 'shot', gain: .7 }, ...ARR.map(([, t]) => ({ t, kind: 'tick' }))];
