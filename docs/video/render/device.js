// A phone or tablet showing pictures of the real page. layers: [[image, opacity], ...]
import { on } from './lib.js';
export function device(g, x, y, w, layers, { a = 1, h = null, bezel = 13, r = 46, off = 0 } = {}) {
  if (a <= 0) return; const im = layers[0][0], H = h ?? w * im.height / im.width; g.save(); g.globalAlpha *= a; g.shadowColor = 'rgba(0,0,0,.38)'; g.shadowBlur = 44; g.shadowOffsetY = 16; g.fillStyle = '#111315'; g.beginPath(); g.roundRect(x - bezel, y - bezel, w + 2 * bezel, H + 2 * bezel, r + bezel); g.fill(); g.shadowColor = 'transparent';
  g.beginPath(); g.roundRect(x, y, w, H, r); g.clip(); for (const [i, o] of layers) if (o > 0 && i) { g.globalAlpha = a * o; g.drawImage(i, x, y, w, H); } if (off > 0) { g.globalAlpha = a * off; g.fillStyle = '#060708'; g.fillRect(x, y, w, H); } g.restore();
}
/** Finger tap at (x, y): grows from t - .3 and fades after t. */
export function tap(g, x, y, T, t) { const u = (T - t + .35) / .8; if (u <= 0 || u >= 1) return; g.save(); g.globalAlpha = Math.min(1, u * 4) * (1 - Math.max(0, u - .45) / .55); g.fillStyle = 'rgba(31,143,255,.35)'; g.strokeStyle = '#1F8FFF'; g.lineWidth = 5; g.beginPath(); g.arc(x, y, u < .45 ? 44 - 20 * u / .45 : 24 + 50 * (u - .45) / .55, 0, 7); g.fill(); g.stroke(); g.restore(); }
