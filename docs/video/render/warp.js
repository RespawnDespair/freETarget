// Scenes 1 and 3 are timed on the words of the reference voice. For another voice, map its time to the reference
// time at every phrase start, with a smooth monotone curve in between so camera moves do not jerk.
// The texts may differ in the middle: only the words they share at the start and at the end are used.
export function warp(vo, ref) {
  if (vo === ref) return { to: t => t, back: t => t };
  const A = vo.words, B = ref.words, P = [[0, 0]], key = w => w[0].toLowerCase().replace(/[^a-z0-9]/g, ''), start = (X, i) => i > 0 && /[.,:?!]$/.test(X[i - 1][0]);
  let p = 0; while (p < Math.min(A.length, B.length) && key(A[p]) === key(B[p])) p++;
  let q = 0; while (q < Math.min(A.length, B.length) - p && key(A[A.length - 1 - q]) === key(B[B.length - 1 - q])) q++;
  A.forEach((w, i) => { const j = i < p ? i : i >= A.length - q ? i - A.length + B.length : -1; if (j > 0 && start(A, i) && start(B, j)) P.push([w[1], B[j][1]]); }); P.push([vo.end, ref.end]);
  const n = P.length, d = []; for (let i = 0; i < n - 1; i++) d.push((P[i + 1][1] - P[i][1]) / (P[i + 1][0] - P[i][0]));
  const m = P.map((_, i) => i === 0 || i === n - 1 ? 1 : 2 / (1 / d[i - 1] + 1 / d[i])); m[0] = Math.min(1, 3 * d[0]); m[n - 1] = Math.min(1, 3 * d[n - 2]);
  const to = t => { if (t <= 0) return t; if (t >= vo.end) return ref.end + t - vo.end; let i = 0; while (t >= P[i + 1][0]) i++; const h = P[i + 1][0] - P[i][0], u = (t - P[i][0]) / h, a = u * u, b = a * u; return (2 * b - 3 * a + 1) * P[i][1] + (b - 2 * a + u) * h * m[i] + (3 * a - 2 * b) * P[i + 1][1] + (b - a) * h * m[i + 1]; };
  const back = r => { if (r <= 0) return r; if (r >= ref.end) return vo.end + r - ref.end; let a = 0, b = vo.end; for (let i = 0; i < 40; i++) { const c = (a + b) / 2; to(c) < r ? a = c : b = c; } return (a + b) / 2; };
  return { to, back };
}
