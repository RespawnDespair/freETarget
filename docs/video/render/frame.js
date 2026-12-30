// The test frame seen from the front, to scale.
import { C, drawCard } from './lib.js';
import { MICS } from './tdoa.js';
export function mic(g, P, k, n, lit) {
  const [x, y] = P(...MICS[n]), a = Math.atan2(-MICS[n][1], MICS[n][0]);
  g.save(); g.translate(x, y); g.rotate(a); const s = k;
  g.fillStyle = '#8E2A2D'; g.beginPath(); g.roundRect(1 * s, -7.5 * s, 35.5 * s, 15 * s, 1 * s); g.fill();
  g.fillStyle = '#22409A'; g.fillRect(16 * s, -5.5 * s, 9 * s, 5 * s); g.fillStyle = '#1b1b1d'; g.fillRect(14 * s, 1.5 * s, 6 * s, 4 * s); g.fillStyle = '#C9A544'; for (let i = 0; i < 4; i++) g.fillRect(33 * s, (-4.6 + i * 2.54) * s, 6 * s, .8 * s);
  g.fillStyle = '#B4B7BB'; g.strokeStyle = C.ink; g.lineWidth = 1.5; g.beginPath(); g.roundRect(-3.5 * s, -4.9 * s, 7 * s, 9.8 * s, 1.5 * s); g.fill(); g.stroke();
  g.restore();
  if (lit > 0) { g.save(); g.globalAlpha = lit; g.strokeStyle = C.wave; g.lineWidth = 6; g.beginPath(); g.arc(x, y, 8.5 * s, 0, 7); g.stroke(); g.restore(); }
}
/** Frame with its card around screen point (ox, oy) at s px per mm. */
export function frame(g, ox, oy, s, card = 1, holes) {
  g.save(); g.translate(ox, oy);
  g.strokeStyle = '#C9C6BE'; g.lineWidth = 22 * s; for (const [x, y] of Object.values(MICS)) { g.beginPath(); g.moveTo(x * .8 * s, -y * .8 * s); g.lineTo(x * 1.27 * s, -y * 1.27 * s); g.stroke(); }
  g.fillStyle = '#C9C6BE'; g.beginPath(); g.roundRect(-85 * s, -85 * s, 170 * s, 170 * s, 5 * s); g.roundRect(-65 * s, -65 * s, 130 * s, 130 * s, 2 * s); g.fill('evenodd');
  g.fillStyle = '#F6F3EA'; g.fillRect(-65 * s, -65 * s, 130 * s, 130 * s);
  g.save(); g.beginPath(); g.rect(-65 * s, -65 * s, 130 * s, 130 * s); g.clip(); g.globalAlpha *= card; drawCard(g, s, { paper: false }); g.restore(); holes?.(); g.restore();
}
