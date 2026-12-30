import { C, MONO, SANS, clamp, lerp, smooth, on, win, text, paper, chapter, panel, label, line, dot, random } from './lib.js';
const X0 = 110, X1 = 1810;
/** KY-037 from above. s = px per mm, board 43 x 15 mm, capsule on the left. */
export function board(g, x, y, s) {
  g.save(); g.translate(x, y); g.scale(s, s); const box = (a, b, w, h, c, r = .3) => { g.fillStyle = c; g.beginPath(); g.roundRect(a, b, w, h, r); g.fill(); };
  g.shadowColor = 'rgba(0,0,0,.28)'; g.shadowBlur = 26; g.shadowOffsetY = 10; box(0, 0, 36, 15, '#A3262A', .8); g.shadowColor = 'transparent';
  g.strokeStyle = '#8B1E22'; g.lineWidth = .35; for (const p of [[[6, 4], [11, 4], [13, 2.4]], [[6, 11], [12, 11], [13.5, 12.4]], [[24, 3], [29, 3], [32, 3.7]], [[24, 11.5], [28, 11.5], [32, 11.3]], [[22, 7], [32, 7.5]]]) { g.beginPath(); p.forEach(([a, b], i) => i ? g.lineTo(a, b) : g.moveTo(a, b)); g.stroke(); }
  g.fillStyle = '#E9DDD0'; for (const [a, b] of [[27.2, 2], [27.2, 13]]) { g.beginPath(); g.arc(a, b, 1.1, 0, 7); g.fill(); g.fillStyle = C.paper; g.beginPath(); g.arc(a, b, .75, 0, 7); g.fill(); g.fillStyle = '#E9DDD0'; }
  for (let i = 0; i < 6; i++) box([9.6, 9.6, 23.2, 23.2, 28.6, 28.6][i], [2, 12, 1.6, 12.6, 5, 9.4][i], 1.9, 1, '#1b1b1d', .1);
  box(12.4, .9, 9.6, 5, '#2A56B4', .3); const b = g.createRadialGradient(14, 3.4, .1, 14, 3.4, 1.2); b.addColorStop(0, '#F3D98A'); b.addColorStop(1, '#B08A34'); g.fillStyle = b; g.beginPath(); g.arc(14, 3.4, 1.15, 0, 7); g.fill(); g.strokeStyle = '#5E4818'; g.lineWidth = .3; g.beginPath(); g.moveTo(13.2, 3); g.lineTo(14.8, 3.8); g.stroke();
  for (let i = 0; i < 4; i++) { box(14.4 + i * 1.27, 7.6, .5, 6.2, '#C8CBCF', .1); } box(13.8, 8.5, 5.6, 4.4, '#17181A', .2); g.fillStyle = '#B9BDC2'; g.font = `600 1.25px ${SANS}`; g.textAlign = 'center'; g.fillText('LM393', 16.6, 11.2);
  for (let i = 0; i < 4; i++) { box(32.2, 2.2 + i * 2.9, 1.9, 1.9, '#1b1b1d', .2); box(33, 2.85 + i * 2.9, 8, .65, '#C9A544', .1); g.fillStyle = '#F3E9E0'; g.font = `600 1.35px ${SANS}`; g.fillText(['A0', 'G', '+', 'D0'][i], 30.7, 3.7 + i * 2.9); }
  g.fillStyle = '#A9ADB2'; g.beginPath(); g.arc(-.5, 7.5, 4.9, 0, 7); g.fill(); const m = g.createRadialGradient(-2, 6, .5, -.5, 7.5, 4.6); m.addColorStop(0, '#E2E4E7'); m.addColorStop(1, '#8D9298'); g.fillStyle = m; g.beginPath(); g.arc(-.5, 7.5, 4.4, 0, 7); g.fill(); g.fillStyle = '#26282B'; g.beginPath(); g.arc(-.5, 7.5, 3.3, 0, 7); g.fill(); g.fillStyle = '#3A3D41'; g.beginPath(); g.arc(-.5, 7.5, 2.7, 0, 7); g.fill();
  g.restore();
}
export function make(v) {
  const t = { kits: v.at('sensor kits'), wave: v.at('It does not'), comp: v.at('A comparator'), louder: v.at('louder than'), or: v.at('or not'), messy: v.at('And it is messy'), hyst: v.at('no hysteresis'), chat: v.at('its output chatters'), mill: v.at('more than a million'), first: v.at('We need'), storm: v.at('followed by') };
  const N = 1500, r = random(5), snd = [], TH = .36; for (let i = 0; i < N; i++) { const u = i / N, k = u < .3 ? 0 : Math.exp(-(u - .3) * 4.2) * smooth((u - .3) / .05); snd.push(k * (Math.sin(u * 210) * .75 + Math.sin(u * 333 + 1) * .3) + (r() - .5) * .05); }
  const n = random(9), slow = [], out = []; for (let i = 0; i < 900; i++) { const u = i / 900; const s = .12 + .62 * smooth((u - .05) / 1.05) + (n() - .5) * .3 * (u > .1 ? 1 : .5); slow.push(s); out.push(s > .42 ? 1 : 0); } const first = out.indexOf(1);
  return { lead: .7, tail: 1.5, sfx: [], draw(g, T) {
    paper(g); chapter(g, 'The cheap microphone'); const up = smooth((T - t.wave + 1) / .9), S = lerp(27, 17, up), bx = lerp(430, 250, up), by = lerp(250, 140, up); board(g, bx, by, S);
    const P = (x, y) => [bx + x * S, by + y * S], a1 = win(T, .5, t.wave - 1.3, .25), name = (s, x, y, dx, dy, a) => { const [px, py] = P(x, y); line(g, [[px, py], [px + dx, py + dy]], C.ink, 3, a); label(g, s, px + dx, py + dy, a); };
    name('Microphone', -.5, 11, -60, 190, a1 * on(T, .7, .3)); name('Threshold screw', 14, 1.6, 30, -110, a1 * on(T, 1.1, .3)); name('Comparator', 16.6, 12, 60, 190, a1 * on(T, 1.5, .3)); name('Output D0', 39, 11.8, 110, 150, a1 * on(T, 1.9, .3));
    if (up > .9) { const a = on(T, t.wave + .4, .4); text(g, 'KY-037', 1080, 200, { size: 60, weight: 600, alpha: a }); text(g, 'about $2, in many sensor kits', 1080, 246, { size: 30, color: C.soft, alpha: a }); text(g, 'A0 carries the raw signal. We only use D0.', 1080, 330, { size: 28, alpha: on(T, t.comp, .4) }); }
    const hi = win(T, t.comp, t.messy, .3); if (hi > 0) { const [x, y] = P(13.2, 7.2); panel(g, x, y, 6.8 * S, 7 * S, { fill: null, stroke: C.hit, lw: 6, a: hi }); }
    // Sound and what the board says about it
    const p = win(T, t.wave, t.messy + .3, .5), w = X1 - X0; if (p > 0) { g.save(); g.globalAlpha = p; const y = 590, h = 130, m = Math.floor(N * clamp((T - t.wave) / 3)); panel(g, X0, 440, w, 460, { fill: '#F6F3EA' });
      text(g, 'Sound', X0 + 30, 490, { size: 28, weight: 600 }); line(g, snd.slice(0, m).map((s, i) => [X0 + 40 + i / N * (w - 80), y - s * h]), C.soft, 2.5);
      const a = on(T, t.louder - .2, .4); line(g, [[X0 + 40, y - TH * h], [X1 - 40, y - TH * h]], C.hit, 4, a, [14, 10]); text(g, 'threshold', X1 - 50, y - TH * h - 14, { size: 26, color: C.hit, align: 'right', weight: 500, alpha: a });
      const b = clamp((T - t.louder + .3) / 1.7); if (b > 0) { text(g, 'Output D0', X0 + 30, 760, { size: 28, weight: 600 }); const pts = []; let last = 0; for (let i = 0; i < N * b; i++) { const x = X0 + 40 + i / N * (w - 80), o = snd[i] > TH ? 1 : 0; if (o !== last) pts.push([x, 860 - last * 70]); pts.push([x, 860 - o * 70]); last = o; } line(g, pts, C.ink, 4); text(g, 'loud', X1 - 50, 800, { size: 24, color: C.soft, align: 'right' }); text(g, 'quiet', X1 - 50, 885, { size: 24, color: C.soft, align: 'right' }); } g.restore(); }
    const q = on(T, t.messy + .2, .6); if (q > 0) { g.save(); g.globalAlpha = q; panel(g, X0, 440, w, 460, { fill: '#F6F3EA' }); text(g, 'Zoomed in: the moment the sound crosses the threshold', X0 + 30, 488, { size: 28, weight: 600 });
      const M = slow.length, m = Math.floor(M * clamp((T - t.hyst + 1.2) / (t.mill - t.hyst + 1.6))), px = i => X0 + 40 + i / M * (w - 80), y = 720, h = 260; line(g, slow.slice(0, m).map((s, i) => [px(i), y - s * h]), C.soft, 2.5); line(g, [[X0 + 40, y - .42 * h], [X1 - 40, y - .42 * h]], C.hit, 4, 1, [14, 10]);
      const pts = []; let last = 0; for (let i = 0; i < m; i++) { if (out[i] !== last) pts.push([px(i), 865 - last * 80]); pts.push([px(i), 865 - out[i] * 80]); last = out[i]; } line(g, pts, C.ink, 3); text(g, 'D0', X0 + 40, 840, { size: 28, weight: 600 });
      const st = on(T, t.storm, .4); panel(g, px(first) + 14, 770, X1 - 50 - px(first), 108, { fill: 'rgba(210,87,30,.14)', a: st }); label(g, 'the storm', (px(first) + X1) / 2, 748, st, { bg: C.hit }); const f = on(T, t.first, .4); line(g, [[px(first), 650], [px(first), 872]], C.blue, 6, f); label(g, 'first edge', px(first) - 95, 748, f, { bg: C.blue });
      text(g, '> 1,000,000', 1080, 410, { size: 48, font: MONO, weight: 500, color: C.hit, alpha: on(T, t.mill, .3) }); text(g, 'switches per second', 1420, 410, { size: 28, color: C.soft, alpha: on(T, t.mill, .3) }); g.restore(); }
    } };
}
