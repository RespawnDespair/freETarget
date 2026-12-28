import test from 'node:test';
import assert from 'node:assert/strict';
import { convex, findFigure, printed, simplify, straighten } from '../../web/photo_math.js';
import { distanceTo } from '../../web/scoring.js';

const MM = 4, SIZE = 140;                                                    // a photo of 560 px of a card of 140 mm
const flat = (l) => l.flat();
const inside = (l, x, y) => distanceTo(flat(l), x, y) === 0;
const star = Array.from({ length: 10 }, (_, i) => { const r = i % 2 ? 9 : 20, a = (i * Math.PI) / 5; return [50 + r * Math.sin(a), 45 - r * Math.cos(a)]; });
const PLANE = [[30, 90], [70, 86], [72, 70], [80, 70], [82, 85], [120, 90], [120, 98], [82, 100], [80, 118], [90, 122], [90, 127], [62, 127], [62, 122], [72, 118], [70, 100], [30, 98]];

// colour(x, y) in mm gives [r, g, b]
function picture(colour, width = SIZE * MM, height = SIZE * MM, scale = MM) {
  const data = new Uint8ClampedArray(width * height * 4);
  let seed = 7;
  for (let y = 0, i = 0; y < height; y++) for (let x = 0; x < width; x++, i += 4) {
    seed = (seed * 16807) % 2147483647;
    const noise = (seed % 13) - 6, c = colour((x + 0.5) / scale, (y + 0.5) / scale);
    for (let k = 0; k < 3; k++) data[i + k] = c[k] + noise;
    data[i + 3] = 255;
  }
  return { data, width, height };
}
// red figures with a black edge and a black number, warm light and a strong shadow to one side
const card = (x, y) => {
  const light = 1 - 0.45 * (x / SIZE) - 0.1 * (y / SIZE);
  let c = [250, 240, 220];
  for (const f of [star, PLANE]) { const d = distanceTo(flat(f), x, y); if (d === 0) c = [215, 50, 35]; else if (d < 0.8) c = [25, 22, 20]; }
  if (Math.abs(x - 50) < 1 && Math.abs(y - 45) < 3) c = [20, 20, 20];        // the number
  if (Math.abs(y - 100 - (x - 20) / 4) < 0.2 && x < 32) c = [20, 20, 20];    // a thin line that touches the plane
  return c.map((v) => v * light);
};
// The largest distance between two outlines, both ways.
const apart = (a, b) => {
  const walk = (l) => l.flatMap((p, i) => { const q = l[(i + 1) % l.length]; return [0, 0.25, 0.5, 0.75].map((f) => [p[0] + (q[0] - p[0]) * f, p[1] + (q[1] - p[1]) * f]); });
  const edge = (l, [x, y]) => Math.min(...l.map((p, i) => { const q = l[(i + 1) % l.length], dx = q[0] - p[0], dy = q[1] - p[1], f = Math.max(0, Math.min(1, ((x - p[0]) * dx + (y - p[1]) * dy) / (dx * dx + dy * dy || 1))); return Math.hypot(x - p[0] - f * dx, y - p[1] - f * dy); }));
  return Math.max(...walk(a).map((p) => edge(b, p)), ...walk(b).map((p) => edge(a, p)));
};
const mm = (l) => l.map(([x, y]) => [x / MM, y / MM]);

test('a photo taken at an angle becomes straight', () => {
  const dot = (x, y) => (Math.hypot(x - 35, y - 105) < 3 ? [20, 20, 20] : [240, 240, 240]);
  // the card as a camera sees it: found by turning the straightening around
  const corners = [[60, 40], [420, 70], [470, 500], [20, 440]], straight = picture(dot);
  const seen = straighten(straight, unlike(corners, SIZE * MM), 500, 520);
  const back = straighten(seen, corners, SIZE * MM, SIZE * MM);
  let sx = 0, sy = 0, n = 0;
  for (let y = 0; y < back.height; y++) for (let x = 0; x < back.width; x++) if (back.data[(y * back.width + x) * 4] < 120) { sx += x + 0.5; sy += y + 0.5; n++; }
  assert.ok(Math.hypot(sx / n / MM - 35, sy / n / MM - 105) < 0.3, `${sx / n / MM}, ${sy / n / MM}`);
  assert.ok(Math.abs(Math.sqrt(n / Math.PI) / MM - 3) < 0.2);
});
// where the corners of a 500 x 520 picture lie on the card, when its corners are seen at these places
function unlike(corners, size) {
  const solve = (m, v) => { const n = v.length; for (let i = 0; i < n; i++) { let p = i; for (let r = i; r < n; r++) if (Math.abs(m[r][i]) > Math.abs(m[p][i])) p = r; [m[i], m[p]] = [m[p], m[i]]; [v[i], v[p]] = [v[p], v[i]];
    for (let r = 0; r < n; r++) if (r !== i) { const f = m[r][i] / m[i][i]; for (let c = i; c < n; c++) m[r][c] -= f * m[i][c]; v[r] -= f * v[i]; } } return v.map((x, i) => x / m[i][i]); };
  const to = [[0, 0], [size, 0], [size, size], [0, size]], m = [], v = [];
  corners.forEach(([x, y], i) => { const [u, w] = to[i]; m.push([x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -w * x, -w * y]); v.push(u, w); });
  const k = solve(m, v);
  return [[0, 0], [500, 0], [500, 520], [0, 520]].map(([x, y]) => { const d = k[6] * x + k[7] * y + 1; return [(k[0] * x + k[1] * y + k[2]) / d, (k[3] * x + k[4] * y + k[5]) / d]; });
}

const mask = printed(picture(card), MM);
test('a tap finds the whole figure, also in poor light', () => {
  for (const [figure, x, y] of [[star, 44, 50], [star, 50, 45], [PLANE, 76, 95]]) {        // the second one is on the number
    const found = findFigure(mask, x * MM, y * MM, MM);
    assert.ok(found && found.length >= 6 && found.length <= 32, `${found?.length} points`);
    assert.ok(apart(mm(found), figure) < 1.6, `${apart(mm(found), figure)} mm off`);       // 0.8 of it is the black edge
  }
  assert.ok(!inside(mm(findFigure(mask, 76 * MM, 95 * MM, MM)), 24, 101), 'the thin line does not belong to it');
});

test('no figure there', () => {
  assert.equal(findFigure(mask, 125 * MM, 20 * MM, MM), null);                             // paper
  assert.equal(findFigure(printed(picture(() => [240, 240, 240]), MM), 200, 200, MM), null);
  const speck = printed(picture((x, y) => (Math.hypot(x - 70, y - 70) < 0.9 ? [0, 0, 0] : [240, 240, 240])), MM);
  assert.equal(findFigure(speck, 70 * MM, 70 * MM, MM), null);
});

test('large figures that cover much of the card', () => {
  const discs = (x, y) => ([[40, 40], [100, 42], [42, 100], [100, 100]].some(([a, b]) => Math.hypot(x - a, y - b) < 27) ? [215, 60, 40] : [245, 245, 240]).map((v) => v * (1 - 0.3 * (y / SIZE)));
  const found = mm(findFigure(printed(picture(discs), MM), 100 * MM, 100 * MM, MM));
  for (const [x, y] of found) assert.ok(Math.abs(Math.hypot(x - 100, y - 100) - 27) < 0.8, `${x}, ${y}`);
});

test('fewer points, nearly the same line', () => {
  const circle = Array.from({ length: 400 }, (_, i) => [100 * Math.cos((i * Math.PI) / 200), 100 * Math.sin((i * Math.PI) / 200)]);
  const less = simplify(circle, 1);
  assert.ok(less.length < 40 && less.length > 12); assert.ok(apart(less, circle) <= 1.01);
  const square = [[0, 0], [5, 0], [10, 0], [10, 10], [0, 10]];
  assert.deepEqual(simplify(square, 0.5).length, 4);
});

test('corners that make a card', () => {
  assert.equal(convex([[0, 0], [10, 1], [11, 9], [1, 10]]), true);
  assert.equal(convex([[0, 0], [10, 1], [1, 10], [11, 9]]), false, 'crossed');
  assert.equal(convex([[0, 0], [10, 0], [2, 2], [0, 10]]), false, 'a dent'); assert.equal(convex([[0, 0], [5, 0], [10, 0], [15, 0]]), false);
});

test('white rings inside a figure belong to it, a frame around the card does not hide the rest', () => {
  const rings = (x, y) => { const r = Math.hypot(x - 70, y - 70); return r > 22 || Math.abs(r - 15) < 0.6 || Math.abs(r - 8) < 0.6 || r < 2 ? [245, 245, 245] : r > 16 ? [215, 50, 35] : [20, 20, 20]; };
  const frame = (x, y) => (Math.abs(Math.max(Math.abs(x - 70), Math.abs(y - 70)) - 62) < 1 ? [20, 20, 20] : rings(x, y));
  for (const colour of [rings, frame]) {
    const m = printed(picture(colour), MM);
    for (const [x, y] of [[70, 66], [70, 75], [70, 52]]) {
      const found = mm(findFigure(m, x * MM, y * MM, MM));
      for (const [a, b] of found) assert.ok(Math.abs(Math.hypot(a - 70, b - 70) - 22) < 0.8, `${a}, ${b}`);
    }
  }
});
