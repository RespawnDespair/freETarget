import { C, MONO, W, clamp, lerp, smooth, on, win, text, paper, chapter, label, line, dot, arrow } from './lib.js';
import { frame, mic } from './frame.js'; import { MICS, dist, speed } from './tdoa.js';
const HIT = [27, 21], c = speed(6), K = 3.3, OX = 640, OY = 490, Z2 = 169, X = 1250, flat = d => Math.sqrt(Math.max(0, d * d - Z2)), WHO = { W: 'Bottom left', N: 'Top left', S: 'Bottom right', E: 'Top right' };
export function make(v) {
  const order = ['E', 'S', 'N', 'W'], R = Object.fromEntries(order.map(n => [n, dist(...HIT, n)]));
  const t = { hit: v.at('punches through'), speed: v.at('three hundred and thirty-five'), one: v.at('one millimetre'), mics: v.at('There is a microphone'), run: v.at('The one closest'), first: v.at('first'), last: v.at('last'), never: v.at('We never'), fired: v.at('when the shot'), diff: v.at('The differences') };
  const keys = [[t.run + .3, 0], [t.first, R.E], [lerp(t.first, t.last, .45), R.S], [lerp(t.first, t.last, .68), R.N], [t.last, R.W], [t.last + 1.2, 205]];
  const front = (T, k) => { if (T < k[0][0]) return -1; for (let i = 1; i < k.length; i++) if (T < k[i][0]) return lerp(k[i - 1][1], k[i][1], (T - k[i - 1][0]) / (k[i][0] - k[i - 1][0])); return -1; };
  const at = Object.fromEntries(order.map((n, i) => [n, keys[i + 1][0]])), run1 = [[t.hit + .15, 0], [t.hit + 6.2, 200]];
  const wave = (g, r) => { if (r <= 0) return; g.save(); g.beginPath(); g.rect(110, 90, 1060, 830); g.clip(); for (let i = 0; i < 4; i++) { const q = r - i * 7; if (q <= 0) continue; g.globalAlpha = (i ? .3 - i * .07 : 1) * (1 - smooth((r - 168) / 30)); g.strokeStyle = C.wave; g.lineWidth = i ? 3 : 6; g.beginPath(); g.arc(OX + HIT[0] * K, OY - HIT[1] * K, q * K, 0, 7); g.stroke(); } g.restore(); };
  return { lead: .7, tail: 1.4, sfx: [{ t: t.hit, kind: 'shot', gain: .8 }, { t: t.run + .3, kind: 'shot', gain: .3 }, ...order.map(n => ({ t: at[n], kind: 'tick' }))],
    draw(g, T) {
      paper(g); chapter(g, 'Sound as a ruler'); frame(g, OX, OY, K);
      for (const n of order) { const hi = win(T, t.mics + order.indexOf(n) * .15, t.run, .3); mic(g, (x, y) => [OX + x * K, OY - y * K], K, n, Math.max(hi, on(T, at[n], .12))); }
      const hx = OX + HIT[0] * K, hy = OY - HIT[1] * K; dot(g, hx, hy, 2.25 * K, { fill: C.ink, a: on(T, t.hit, .08) });
      const pel = clamp((T - t.hit + .28) / .28); if (pel > 0 && pel < 1) { g.save(); g.translate(hx, hy); const s = lerp(9, 1, pel); g.globalAlpha = .9; g.fillStyle = '#6F747A'; g.beginPath(); g.arc(0, 0, 2.25 * K * s, 0, 7); g.fill(); g.restore(); }
      const loop = T < t.hit ? T : t.hit + (T - t.hit) % 7, r1 = T < t.mics ? front(loop, run1) : -1, r2 = front(T, keys); wave(g, r1); wave(g, flat(Math.max(0, r2)));
      for (const [i, n] of order.entries()) { const [x, y] = [OX + MICS[n][0] * K, OY - MICS[n][1] * K], a = on(T, at[n], .25); label(g, ['1st', '2nd', '3rd', '4th'][i], x + (x < OX ? 95 : -95), y, a, { bg: C.wave }); }
      const p1 = win(T, t.hit - .2, t.mics - .5, .4);
      if (p1 > 0) { g.save(); g.globalAlpha = p1; text(g, 'Time since the crack', X, 190, { size: 34, weight: 600 }); const us = Math.max(0, r1 > 0 ? r1 / c : loop > t.hit + 1 ? 200 / c : 0); text(g, us.toFixed(0) + ' µs', X, 290, { size: 84, font: MONO, weight: 500, color: C.wave });
        const a = on(T, t.speed, .4); text(g, 'Speed of sound at 6 °C', X, 420, { size: 28, color: C.soft, alpha: a }); text(g, '335 m/s', X, 484, { size: 60, weight: 600, alpha: a });
        const b = on(T, t.one, .4); if (b > 0) { g.save(); g.globalAlpha *= b; text(g, '1 mm takes 3 µs', X, 610, { size: 40, weight: 600 }); const y = 720, w = 540, q = ((T - t.one) / 3.2) % 1.15; line(g, [[X, y], [X + w, y]], C.ink, 4); for (let i = 0; i <= 10; i++) { const x = X + i * w / 10, on1 = q * 10 >= i; line(g, [[x, y], [x, y - (i % 5 ? 20 : 34)]], C.ink, 3); if (i % 2 === 0) { text(g, i, x, y - 46, { size: 24, align: 'center', color: C.soft }); text(g, i * 3, x, y + 40, { size: 26, font: MONO, align: 'center', color: on1 ? C.wave : C.soft, weight: 500 }); } } text(g, 'mm', X + w + 18, y - 46, { size: 24, color: C.soft }); text(g, 'µs', X + w + 18, y + 40, { size: 24, color: C.soft }); if (q <= 1) line(g, [[X + q * w, y - 62], [X + q * w, y + 14]], C.wave, 6); g.restore(); } g.restore(); }
      const p2 = on(T, t.mics - .1, .5);
      if (p2 > 0) { g.save(); g.globalAlpha = p2; text(g, 'When does each corner hear it?', X, 190, { size: 34, weight: 600 }); const t0 = X + 180, px = d => t0 + (d - 80) * 3.4, now = r2 > 0 ? r2 : T > t.last ? 999 : 0;
        const nv = on(T, t.never, .4), df = on(T, t.diff, .5);
        order.forEach((n, i) => { const y = 300 + i * 105; text(g, WHO[n], X, y + 10, { size: 28, weight: 500 }); line(g, [[t0, y], [X + 570, y]], C.line, 2.5); const a = on(T, at[n], .2); dot(g, px(R[n]), y, 13, { fill: C.wave, a }); if (now > 82 && now < 190) line(g, [[px(Math.min(now, 192)), y - 22], [px(Math.min(now, 192)), y + 22]], C.wave, 3); if (i) { line(g, [[px(R.E), y], [px(R.E) + (px(R[n]) - px(R.E)) * df, y]], C.wave, 9, df); text(g, '+' + ((R[n] - R.E) / c).toFixed(0) + ' µs', px(R[n]) - 4, y - 28, { size: 28, font: MONO, weight: 500, color: C.wave, align: 'center', alpha: df }); } });
        line(g, [[px(R.E), 270], [px(R.E), 640]], C.wave, 3, df, [8, 8]);
        if (nv > 0) { text(g, 'Moment of the shot', X, 740, { size: 28, color: C.soft, alpha: nv }); text(g, 'unknown, and not needed', X, 786, { size: 34, weight: 600, alpha: nv }); } g.restore(); }
     
    } };
}
