// The pattern search of scene 3: the first rounds slowly, with the error at every point, the rest faster with a magnifier.
import { C, MONO, clamp, lerp, smooth, on, text, panel, line, dot, drawCard, label } from './lib.js';
import { MICS, NAMES, dist, cost } from './tdoa.js';
const AROUND = [[-1, 1], [0, 1], [1, 1], [1, 0], [1, -1], [0, -1], [-1, -1], [-1, 0]];
const WHO = { W: 'Bottom left', N: 'Top left', S: 'Bottom right', E: 'Top right' };
const num = v => v >= 9.95 ? v.toFixed(0) : v >= 1 ? v.toFixed(1) : v.toFixed(2);

export function plan(v, fit, T, c) {
  const at = [v.at('Start in'), v.at('halve the step'), v.at('net gets finer'), v.at('we move there'), v.at('look around again') + 1.1], n = fit.log.length, last = v.at('The answer') - .9;
  // From the fifth round on, every round is a little shorter than the one before
  const gaps = Array.from({ length: n - at.length }, (_, i) => .9 ** i), sum = gaps.reduce((a, b) => a + b), t0 = at.at(-1) + 1.1; let t = t0; for (const q of gaps) { at.push(t); t += q / sum * (last - t0); }
  const err = (x, y) => Math.sqrt(cost(T, c, x, y) / 4), log = fit.log.map(l => { const pts = AROUND.map(([i, j]) => { const x = l.x + i * l.step, y = l.y + j * l.step; return { x, y, e: err(x, y) }; }); return { ...l, pts, best: pts.reduce((a, b) => b.e < a.e ? b : a) }; });
  return { log, at, T, c, from: v.at('Start in') - .7, to: v.at('The answer') - .5, dots: v.at('eight positions'), ask: v.at('For each one'), asked: v.end('the four times'), none: v.at('If none'), one: v.at('If one does'), fast: at[5], sfx: at.slice(5).map((t, i) => ({ t, kind: 'tick', gain: .35 })) };
}
/** Everything about the round at time t: where the net is, with the glide from the round before. */
function now(S, t) {
  let i = 0; while (i < S.log.length - 1 && t >= S.at[i + 1]) i++; const l = S.log[i], p = S.log[Math.max(0, i - 1)], next = S.at[i + 1] ?? S.to, u = i ? smooth((t - S.at[i]) / Math.min(.55, (next - S.at[i]) * .55)) : 1;
  return { i, l, u, x: lerp(p.x, l.x, u), y: lerp(p.y, l.y, u), step: lerp(p.step, l.step, u), left: next - t, len: next - S.at[i] };
}
function net(g, P, S, t, q, { r = 11, numbers = 1, size = 28, a = 1 }) {
  const [cx, cy] = P(q.x, q.y), win = q.l.move && (q.i === 2 ? on(t, S.one, .35) : on(q.len - q.left, Math.min(.35, q.len * .45), .15));
  AROUND.forEach(([dx, dy], k) => {
    const o = q.i ? 1 : on(t, S.dots + k * .17, .22); if (o <= 0) return; const [x, y] = P(q.x + dx * q.step, q.y + dy * q.step), best = win > 0 && q.l.best === q.l.pts[k];
    line(g, [[cx, cy], [x, y]], best ? C.hit : '#8F8877', best ? 5 : 2.5, a * o); dot(g, x, y, best ? r * (1 + .5 * win) : r, { fill: best ? C.hit : '#FBF9F2', stroke: best ? C.hit : C.ink, lw: 3, a: a * o });
    const e = numbers * (q.i ? q.u ** 4 : on(t, S.ask + k * (S.asked - S.ask) / 8.5, .25)); if (e > 0) tagNum(g, num(q.l.pts[k].e), x, y + (dy < 0 ? 1 : -1) * (q.step > 45 ? -1 : 1) * (r + 24), size, best ? C.hit : C.ink, a * e);
  });
  const stay = !q.l.move && q.i < 2 ? on(t, q.i ? S.at[1] + .7 : S.none, .3) : 0; if (stay > 0) dot(g, cx, cy, r + 11, { stroke: C.green, lw: 5, a: a * stay });
  dot(g, cx, cy, r + 2, { fill: C.ink, a: a * on(t, S.at[0], .3) }); if (numbers > 0) tagNum(g, num(q.l.res), cx, cy - r - 26, size, stay > 0 ? C.green : C.ink, a * numbers * on(t, S.at[0] + .5, .3) * (q.i ? q.u ** 4 : 1));
}
function tagNum(g, s, x, y, size, color, a) { if (a <= 0) return; g.save(); g.globalAlpha *= a; g.font = `600 ${size}px ${MONO}`; const w = g.measureText(s).width + 14; g.fillStyle = 'rgba(251,249,242,.93)'; g.beginPath(); g.roundRect(x - w / 2, y - size * .62, w, size * 1.24, 5); g.fill(); g.fillStyle = color; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(s, x, y + 1); g.restore(); }

export function searchCard(g, t, S, P, k) {
  const a = smooth((t - S.from) / .7) * (1 - smooth((t - S.to) / .6)); if (a <= 0) return; const q = now(S, t), [ox, oy] = P(0, 0);
  g.save(); g.globalAlpha = a; g.fillStyle = '#E4DFD2'; g.fillRect(110, 112, 1060, 780); g.save(); g.translate(ox, oy); g.fillStyle = '#FBF9F2'; g.fillRect(-70 * k, -70 * k, 140 * k, 140 * k); g.globalAlpha = a * .3; drawCard(g, k, { paper: false }); g.restore();
  const trail = [[0, 0]]; for (let i = 1; i <= q.i; i++) if (S.log[i - 1].move) trail.push([S.log[i - 1].nx, S.log[i - 1].ny]); if (trail.length > 1) { trail[trail.length - 1] = S.log[q.i - 1].move ? [q.x, q.y] : trail.at(-1); line(g, trail.map(p => P(...p)), C.hit, 5, .8); }
  const small = clamp((q.step - 3) / 5); net(g, P, S, t, q, { r: lerp(4, 11, clamp(q.step / 8)), numbers: clamp((q.step - 7) / 5), size: q.step > 20 ? 30 : 25 });
  if (small < 1) { const [x, y] = P(q.x, q.y), z = on(t, S.fast, .5); panel(g, x - 6 * k, y - 6 * k, 12 * k, 12 * k, { fill: null, stroke: C.blue, r: 4, a: z }); line(g, [[x + 6 * k, y + 6 * k], [1170, 700]], C.blue, 2.5, z * .7); }
  g.restore();
}
export function searchPanel(g, t, S, X) {
  const a = smooth((t - S.from - .2) / .5) * (1 - smooth((t - S.to) / .5)); if (a <= 0) return; const q = now(S, t), fast = on(t, S.fast, .5);
  g.save(); g.globalAlpha = a; text(g, 'Searching for the best fit', X, 170, { size: 34, weight: 600 });
  const col = (s, v, x, color = C.ink) => { text(g, s, x, 226, { size: 25, color: C.soft }); text(g, v, x, 280, { size: 38, font: MONO, weight: 500, color }); };
  const f = s => s >= .1 ? +s.toFixed(3) + ' mm' : s.toFixed(3) + ' mm'; col('Round', `${q.i + 1}`, X); col('Step', f(q.l.step), X + 130, C.blue); col('Error', q.l.res.toFixed(2) + ' mm', X + 372, C.hit);
  const say = q.i === 0 && t < S.dots ? 'Where we are now' : q.i === 0 && t < S.none ? 'Eight positions around it' : q.l.move ? (q.i === 2 && t < S.one ? 'The net gets finer' : 'One is better: move there') : q.i === 3 ? 'Look around again' : 'None is better: halve the step';
  text(g, say, X, 348, { size: 30, weight: 600, color: q.l.move && !(q.i === 2 && t < S.one) ? C.hit : C.ink });
  // While the question is asked: measured and expected times for the point under test
  const m = on(t, S.ask, .4) * (1 - fast); if (m > 0) {
    const k = Math.min(7, Math.floor((t - S.ask) / ((S.asked - S.ask) / 8.5))), p = q.i === 0 && t < S.none ? q.l.pts[Math.max(0, k)] : q.l.move && t >= S.one ? q.l.best : { x: q.l.x, y: q.l.y, e: q.l.res };
    const off = NAMES.reduce((s, n) => s + S.T[n] - dist(p.x, p.y, n) / S.c, 0) / 4, px = u => X + 200 + (u + 200) / 480 * 360; g.save(); g.globalAlpha *= m;
    text(g, 'How far off are the four times?', X, 430, { size: 28, weight: 500 }); dot(g, X + 9, 470, 9, { fill: C.ink }); text(g, 'measured', X + 28, 479, { size: 24, color: C.soft }); dot(g, X + 179, 470, 9, { stroke: C.hit, lw: 4 }); text(g, 'expected for this point', X + 198, 479, { size: 24, color: C.soft });
    ['W', 'N', 'S', 'E'].forEach((n, i) => { const y = 540 + i * 62, u = S.T[n], e = dist(p.x, p.y, n) / S.c + off, xa = px(u), xb = px(clamp(e, -200, 280)); text(g, WHO[n], X, y + 9, { size: 26 }); line(g, [[X + 200, y], [X + 560, y]], C.line, 2); line(g, [[xa, y], [xb, y]], C.hit, 9, .45); dot(g, xb, y, 10, { fill: C.paper, stroke: C.hit, lw: 4 }); dot(g, xa, y, 9, { fill: C.ink }); });
    text(g, `Error here: ${num(p.e)} mm`, X, 822, { size: 32, weight: 600, color: C.hit }); g.restore(); }
  // Magnifier in three fixed strengths, so the net visibly shrinks inside each of them
  if (fast > 0) { const w = 560, h = 430, y0 = 400, stage = [36, 420, 3600], bar = [5, .5, .05]; let s = 0; if (q.l.step < .4) s = 1; if (q.l.step < .05) s = 2;
    let i0 = q.i; while (i0 > 0 && (S.log[i0 - 1].step < .05 ? 2 : S.log[i0 - 1].step < .4 ? 1 : 0) === s) i0--; const u = s && S.at[i0] ? smooth((t - S.at[i0]) / .3) : 1, k = Math.exp(lerp(Math.log(stage[Math.max(0, s - 1)]), Math.log(stage[s]), u)), aim = s ? S.log.at(-1) : { x: q.x, y: q.y }, P = (x, y) => [X + w / 2 + (x - lerp(s === 1 ? q.x : aim.x, aim.x, u)) * k, y0 + h / 2 - (y - lerp(s === 1 ? q.y : aim.y, aim.y, u)) * k];
    g.save(); g.globalAlpha *= fast; panel(g, X, y0, w, h, { fill: '#FBF9F2', r: 8 }); g.save(); g.beginPath(); g.roundRect(X, y0, w, h, 8); g.clip();
    if (s === 0) { const [hx, hy] = P(S.log.at(-1).x, S.log.at(-1).y); dot(g, hx, hy, 2.25 * k, { fill: 'rgba(30,32,35,.12)' }); }
    net(g, P, S, t, q, { r: 9, numbers: 0 }); g.restore(); panel(g, X, y0, w, h, { fill: null, stroke: C.blue, r: 8 });
    label(g, 'Magnified', X + 14, y0 + h - 34, 1, { bg: C.blue, size: 24, align: 'left' }); const b = bar[s] * k, bx = X + w - 24 - b, by = y0 + h - 24; if (u > .9) { line(g, [[bx, by - 10], [bx, by], [bx + b, by], [bx + b, by - 10]], C.ink, 3); text(g, `${bar[s]} mm`, bx + b / 2, by - 16, { size: 24, weight: 500, align: 'center' }); } g.restore(); }
  g.restore();
}
