// Same maths as Software/ESP32/shot_test/shot_analysis.py: positions in mm, x right, y up.
const A = 130 / Math.SQRT2;
export const MICS = { N: [-A, A], E: [A, A], S: [A, -A], W: [-A, -A] };
export const NAMES = ['N', 'E', 'S', 'W'], Z = 13;
export const speed = T => (331.3 + .606 * T) / 1000;
export const dist = (x, y, n) => Math.hypot(x - MICS[n][0], y - MICS[n][1], Z);
export function cost(times, c, x, y) { const e = NAMES.map(n => times[n] * c - dist(x, y, n)), m = e.reduce((a, b) => a + b) / 4; return e.reduce((a, v) => a + (v - m) ** 2, 0); }
/** The pattern search, returning every step it takes. */
export function search(times, c) {
  let x = 0, y = 0, step = 64, best = cost(times, c, 0, 0); const log = [];
  while (step > .01) {
    let b = null; for (const i of [-1, 0, 1]) for (const j of [-1, 0, 1]) { const o = [cost(times, c, x + i * step, y + j * step), x + i * step, y + j * step]; if (!b || o[0] < b[0]) b = o; }
    const move = b[0] < best - 1e-12 && Math.max(Math.abs(b[1]), Math.abs(b[2])) < 400;
    log.push({ x, y, step, move, nx: move ? b[1] : x, ny: move ? b[2] : y, res: Math.sqrt(best / 4) });
    if (move) [best, x, y] = b; else step /= 2;
  }
  return { x, y, res: Math.sqrt(best / 4), log };
}
/** Curve of points where the path to mic a is `delta` mm longer than to mic b. */
export function curve(a, b, delta, half = 105) {
  const [ax, ay] = MICS[a], [bx, by] = MICS[b], mx = (ax + bx) / 2, my = (ay + by) / 2, L = Math.hypot(bx - ax, by - ay), ux = (bx - ax) / L, uy = (by - ay) / L, pts = [];
  for (let s = -200; s <= 200; s += .5) {
    const f = u => { const x = mx + ux * u - uy * s, y = my + uy * u + ux * s; return dist(x, y, a) - dist(x, y, b) - delta; };
    let lo = -300, hi = 300; if (f(lo) > 0 || f(hi) < 0) continue;
    for (let i = 0; i < 50; i++) { const m = (lo + hi) / 2; f(m) < 0 ? lo = m : hi = m; }
    const x = mx + ux * lo - uy * s, y = my + uy * lo + ux * s; if (Math.abs(x) <= half && Math.abs(y) <= half) pts.push([x, y]);
  }
  return pts;
}
