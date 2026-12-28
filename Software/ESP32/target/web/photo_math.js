// Arithmetic on a photo of a card: straighten it, tell print from paper, and find the outline of a figure.
// A picture is { data, width, height } with four bytes per pixel, as a canvas gives it. Points are [x, y] in pixels.

// Gaussian elimination.
function solve(m, v) {
  const n = v.length;
  for (let i = 0; i < n; i++) {
    let p = i;
    for (let r = i + 1; r < n; r++) if (Math.abs(m[r][i]) > Math.abs(m[p][i])) p = r;
    if (Math.abs(m[p][i]) < 1e-12) return null;
    [m[i], m[p]] = [m[p], m[i]]; [v[i], v[p]] = [v[p], v[i]];
    for (let r = 0; r < n; r++) {
      if (r === i) continue;
      const f = m[r][i] / m[i][i];
      for (let c = i; c < n; c++) m[r][c] -= f * m[i][c];
      v[r] -= f * v[i];
    }
  }
  return v.map((x, i) => x / m[i][i]);
}

// corners: where the top left, top right, bottom right and bottom left corner of the paper are. Null when they make no card.
export function straighten(photo, corners, width, height) {
  const from = [[0, 0], [width, 0], [width, height], [0, height]], m = [], v = [];
  corners.forEach(([u, w], i) => {
    const [x, y] = from[i];
    m.push([x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -w * x, -w * y]);
    v.push(u, w);
  });
  const k = solve(m, v);
  if (!k) return null;
  const data = new Uint8ClampedArray(width * height * 4), src = photo.data, W = photo.width, H = photo.height;
  for (let y = 0, o = 0; y < height; y++) {
    for (let x = 0; x < width; x++, o += 4) {
      const a = x + 0.5, b = y + 0.5, d = k[6] * a + k[7] * b + 1;
      const u = Math.min(W - 1.001, Math.max(0, (k[0] * a + k[1] * b + k[2]) / d - 0.5)), w = Math.min(H - 1.001, Math.max(0, (k[3] * a + k[4] * b + k[5]) / d - 0.5));
      const x0 = Math.floor(u), y0 = Math.floor(w), fx = u - x0, fy = w - y0, i = (y0 * W + x0) * 4, right = W > 1 ? 4 : 0, down = H > 1 ? W * 4 : 0;
      for (let c = 0; c < 3; c++) {
        data[o + c] = (src[i + c] * (1 - fx) + src[i + right + c] * fx) * (1 - fy) + (src[i + down + c] * (1 - fx) + src[i + down + right + c] * fx) * fy;
      }
      data[o + 3] = 255;
    }
  }
  return { data, width, height };
}

// The colour of bare paper everywhere on the card, as a smooth surface: light falls unevenly on a card.
function paper({ data, width, height }) {
  const N = 12, samples = [];
  for (let gy = 0; gy < N; gy++) {
    for (let gx = 0; gx < N; gx++) {
      const cell = [];
      for (let j = 0; j < 12; j++) {
        for (let i = 0; i < 12; i++) {
          const x = Math.floor(((gx + (i + 0.5) / 12) / N) * width), y = Math.floor(((gy + (j + 0.5) / 12) / N) * height), o = (y * width + x) * 4;
          cell.push([data[o], data[o + 1], data[o + 2]]);
        }
      }
      cell.sort((a, b) => Math.min(...a) - Math.min(...b));             // paper is the brightest in every colour
      samples.push({ x: (gx + 0.5) / N, y: (gy + 0.5) / N, c: cell[Math.floor(cell.length * 0.85)] });
    }
  }
  const terms = (x, y) => [1, x, y, x * x, x * y, y * y];
  const fit = (list, c) => {
    const m = Array.from({ length: 6 }, (_, i) => Array.from({ length: 6 }, (_, j) => (i === j ? 1e-4 : 0))), v = Array(6).fill(0);
    for (const s of list) { const q = terms(s.x, s.y); for (let i = 0; i < 6; i++) { v[i] += q[i] * s.c[c]; for (let j = 0; j < 6; j++) m[i][j] += q[i] * q[j]; } }
    return solve(m, v);
  };
  const value = (k, x, y) => Math.max(20, terms(x, y).reduce((sum, q, i) => sum + q * k[i], 0));
  let use = samples, k = [0, 1, 2].map((c) => fit(use, c));
  for (let round = 0; round < 12; round++) {                            // drop what is darker than its surroundings: that is print
    const next = samples.filter((s) => [0, 1, 2].every((c) => s.c[c] > 0.9 * value(k[c], s.x, s.y)));
    if (next.length < 12) break;
    use = next;
    k = [0, 1, 2].map((c) => fit(use, c));
  }
  return (c, x, y) => value(k[c], x / width, y / height);
}

// 1 where something is printed. Lines thinner than about 1 mm are left out. mm: pixels per mm.
export function printed(picture, mm) {
  const { data, width, height } = picture, bare = paper(picture), dark = new Uint8Array(width * height), histogram = new Float64Array(256);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x += 16) {
      const p = [0, 1, 2].map((c) => bare(c, x + 8, y));
      for (let i = x; i < Math.min(width, x + 16); i++) {
        const o = (y * width + i) * 4, d = 1 - Math.min(data[o] / p[0], data[o + 1] / p[1], data[o + 2] / p[2]);
        histogram[dark[y * width + i] = Math.max(0, Math.min(255, Math.round(d * 255)))]++;
      }
    }
  }
  const limit = Math.min(0.45, Math.max(0.22, between(histogram) / 255)) * 255, mask = new Uint8Array(width * height), edge = Math.ceil(0.7 * mm);
  for (let y = edge; y < height - edge; y++) for (let x = edge; x < width - edge; x++) mask[y * width + x] = dark[y * width + x] > limit ? 1 : 0;
  const r = Math.max(1, Math.round(0.45 * mm));
  return { mask: fillHoles(grow(grow(mask, width, height, r, true), width, height, r, false), width, height), width, height };
}

// Paper with print all around it, such as a white ring, belongs to the figure. Not when it is large: then the print is a frame around the card.
function fillHoles(mask, width, height) {
  const seen = Uint8Array.from(mask);
  for (let start = 0; start < mask.length; start++) {
    if (seen[start]) continue;
    const area = [start];
    let edge = false;
    seen[start] = 1;
    for (let n = 0; n < area.length; n++) {
      const p = area[n], i = p % width;
      if (i === 0 || i === width - 1 || p < width || p >= mask.length - width) edge = true;
      for (const [q, ok] of [[p - 1, i > 0], [p + 1, i < width - 1], [p - width, p >= width], [p + width, p < mask.length - width]]) if (ok && !seen[q]) { seen[q] = 1; area.push(q); }
    }
    if (!edge && area.length < 0.15 * mask.length) for (const p of area) mask[p] = 1;
  }
  return mask;
}

// Otsu: the value that divides the pixels best in two groups.
function between(histogram) {
  let all = 0, sum = 0, below = 0, sumBelow = 0, best = 0, at = 0;
  histogram.forEach((n, i) => { all += n; sum += n * i; });
  histogram.forEach((n, i) => {
    below += n; sumBelow += n * i;
    if (!below || below === all) return;
    const d = sumBelow / below - (sum - sumBelow) / (all - below), v = below * (all - below) * d * d;
    if (v > best) [best, at] = [v, i];
  });
  return at;
}

// shrink: only what has print all around it at a distance r stays. Otherwise: everything within r of print is added.
function grow(mask, width, height, r, shrink) {
  const sum = new Uint32Array((width + 1) * (height + 1)), out = new Uint8Array(mask.length), row = width + 1;
  for (let y = 0; y < height; y++) for (let x = 0, line = 0; x < width; x++) { line += mask[y * width + x]; sum[(y + 1) * row + x + 1] = sum[y * row + x + 1] + line; }
  for (let y = 0; y < height; y++) {
    const y0 = Math.max(0, y - r), y1 = Math.min(height, y + r + 1);
    for (let x = 0; x < width; x++) {
      const x0 = Math.max(0, x - r), x1 = Math.min(width, x + r + 1), n = sum[y1 * row + x1] - sum[y0 * row + x1] - sum[y1 * row + x0] + sum[y0 * row + x0];
      out[y * width + x] = shrink ? n === (y1 - y0) * (x1 - x0) : n > 0;
    }
  }
  return out;
}

// The outline of the print at x, y, or null. most: the largest number of points.
export function findFigure({ mask, width, height }, x, y, mm, most = 32) {
  let start = -1, near = (2 * mm) ** 2;                                 // a finger is not exact
  const reach = Math.ceil(2 * mm);
  for (let j = Math.max(0, Math.floor(y) - reach); j < Math.min(height, y + reach); j++) {
    for (let i = Math.max(0, Math.floor(x) - reach); i < Math.min(width, x + reach); i++) {
      const d = (i + 0.5 - x) ** 2 + (j + 0.5 - y) ** 2;
      if (mask[j * width + i] && d < near) [near, start] = [d, j * width + i];
    }
  }
  if (start < 0) return null;
  const mine = new Uint8Array(mask.length), todo = [start];
  let size = 0, first = start;
  mine[start] = 1;
  while (todo.length) {
    const p = todo.pop(), i = p % width;
    size++;
    if (p < first) first = p;
    for (const [q, ok] of [[p - 1, i > 0], [p + 1, i < width - 1], [p - width, p >= width], [p + width, p < mask.length - width]]) if (ok && mask[q] && !mine[q]) { mine[q] = 1; todo.push(q); }
  }
  if (size < 10 * mm * mm || size > 0.7 * mask.length) return null;     // a speck, or the photo is not of a card like this
  const line = around(mine, width, height, first);
  let step = 0.35 * mm, out = simplify(line, step);
  while (out.length > most) out = simplify(line, step *= 1.25);
  return out.length < 3 ? null : out;
}

// Walks along the outside with the figure on the right hand. first: its topmost, then leftmost pixel.
function around(mine, width, height, first) {
  const x0 = first % width, y0 = Math.floor(first / width), DX = [1, 0, -1, 0], DY = [0, 1, 0, -1], line = [];
  const is = (x, y) => x >= 0 && y >= 0 && x < width && y < height && mine[y * width + x] === 1;
  // the pixels ahead, on the left and on the right, seen from a corner between four pixels
  const LEFT = [[0, -1], [0, 0], [-1, 0], [-1, -1]], RIGHT = [[0, 0], [-1, 0], [-1, -1], [0, -1]];
  let x = x0, y = y0, d = 0;
  do {
    line.push([x, y]);
    x += DX[d]; y += DY[d];
    const left = is(x + LEFT[d][0], y + LEFT[d][1]), right = is(x + RIGHT[d][0], y + RIGHT[d][1]);
    if (!right) d = (d + 1) % 4; else if (left) d = (d + 3) % 4;
  } while ((x !== x0 || y !== y0 || d !== 0) && line.length < 8 * mine.length);
  return line;
}

// Fewer points, with every point of the old closed line at most `off` away from the new one.
export function simplify(line, off) {
  const n = line.length;
  if (n < 4) return line;
  const far = (from) => line.reduce((best, p, i) => (Math.hypot(p[0] - line[from][0], p[1] - line[from][1]) > Math.hypot(line[best][0] - line[from][0], line[best][1] - line[from][1]) ? i : best), from);
  const a = far(0), b = far(a), keep = new Set([a, b]);                 // two real corners to start from
  const split = (from, to) => {
    const p = line[from % n], q = line[to % n], dx = q[0] - p[0], dy = q[1] - p[1], length = dx * dx + dy * dy;
    let worst = off, at = -1;
    for (let i = from + 1; i < to; i++) {
      const [x, y] = line[i % n], f = length ? Math.max(0, Math.min(1, ((x - p[0]) * dx + (y - p[1]) * dy) / length)) : 0, d = Math.hypot(x - p[0] - f * dx, y - p[1] - f * dy);
      if (d > worst) [worst, at] = [d, i];
    }
    if (at >= 0) { keep.add(at % n); split(from, at); split(at, to); }
  };
  const [lo, hi] = [Math.min(a, b), Math.max(a, b)];
  split(lo, hi);
  split(hi, lo + n);
  return [...keep].sort((p, q) => p - q).map((i) => line[i]);
}

// Four corners, clockwise from the top left, without a dent or crossed sides.
export const convex = (c) => c.every((p, i) => { const q = c[(i + 1) % 4], r = c[(i + 2) % 4]; return (q[0] - p[0]) * (r[1] - q[1]) - (q[1] - p[1]) * (r[0] - q[0]) > 1; });
