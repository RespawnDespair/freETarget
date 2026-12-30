export const W = 1920, HH = 1080;
export const C = { paper: '#ECE8DF', paper2: '#E0DBCF', line: '#BDB6A6', ink: '#1E2023', soft: '#6B675E', wave: '#D2571E', blue: '#2563A8', green: '#1B7F5F', plum: '#8A3B7A', hit: '#D2571E' };
export const SANS = '"IBM Plex Sans"', MONO = '"IBM Plex Mono"';
export const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
export const lerp = (a, b, k) => a + (b - a) * k;
export const smooth = k => { k = clamp(k); return k * k * (3 - 2 * k); };
export const outCubic = k => 1 - (1 - clamp(k)) ** 3;
/** 0 before a, 1 after a+d, eased. */
export const on = (t, a, d = .5) => outCubic((t - a) / d);
/** Fades in at a and out at b. */
export const win = (t, a, b, d = .4) => on(t, a, d) * (1 - smooth((t - b) / d));
export function text(g, s, x, y, { size = 32, weight = 400, font = SANS, color = C.ink, align = 'left', alpha = 1, base = 'alphabetic', spacing = 0 } = {}) {
  if (alpha <= 0) return;
  g.save(); g.globalAlpha *= alpha; g.font = `${weight} ${size}px ${font}`; g.fillStyle = color; g.textAlign = align; g.textBaseline = base; g.letterSpacing = spacing + 'px'; g.fillText(s, x, y); g.restore();
}
export function tag(g, label, alpha = 1, dark = false) {
  g.save(); g.globalAlpha = alpha; g.font = `600 20px ${SANS}`; g.letterSpacing = '1px';
  const w = g.measureText(label).width + 36; g.fillStyle = dark ? 'rgba(20,22,24,.72)' : C.ink; g.beginPath(); g.roundRect(60, 52, w, 40, 6); g.fill();
  g.fillStyle = '#fff'; g.textBaseline = 'middle'; g.fillText(label, 78, 73); g.restore();
}
/** Splits timed words into subtitle blocks of at most two lines, breaking at sentence ends. */
export function cues(words, max = 46) {
  const len = ws => ws.map(w => w[0]).join(' ').length, fits = ws => { const l = balance(ws.map(w => w[0]), max); return Math.max(...l.map(x => x.length)) <= max; };
  const sentences = [[]]; for (const w of words) { sentences.at(-1).push(w); if (/[.?!]$/.test(w[0])) sentences.push([]); }
  const split = ws => { if (fits(ws)) return [ws]; const half = len(ws) / 2; let best = null;
    for (let i = 2; i < ws.length - 1; i++) { const c = Math.abs(len(ws.slice(0, i)) - half) - (/[,:]$/.test(ws[i - 1][0]) ? 22 : 0); if (!best || c < best[0]) best = [c, i]; }
    return [...split(ws.slice(0, best[1])), ...split(ws.slice(best[1]))]; };
  const blocks = []; for (const s of sentences.filter(x => x.length)) { const p = blocks.at(-1); if (p && len(p) + len(s) < 62 && s[0][1] - p.at(-1)[2] < .7 && fits([...p, ...s])) p.push(...s); else blocks.push(...split(s)); }
  const out = blocks.map(b => ({ a: b[0][1], b: b.at(-1)[2], lines: balance(b.map(w => w[0]), max) }));
  out.forEach((c, i) => { c.b = Math.min(c.b + .6, out[i + 1]?.a ?? c.b + .6); });
  return out;
}
function balance(ws, max) {
  const s = ws.join(' '); if (s.length <= max) return [s];
  let best = null; for (let i = 1; i < ws.length; i++) { const a = ws.slice(0, i).join(' '), b = ws.slice(i).join(' '), m = Math.max(a.length, b.length); if (!best || m < best[0]) best = [m, a, b]; }
  return best.slice(1);
}
export function subtitles(g, list, t) {
  const c = list.find(c => t >= c.a - .05 && t < c.b); if (!c) return;
  g.save(); g.font = `500 36px ${SANS}`; const w = Math.max(...c.lines.map(l => g.measureText(l).width)) + 56, h = c.lines.length * 48 + 24;
  g.fillStyle = 'rgba(20,22,24,.82)'; g.beginPath(); g.roundRect(W / 2 - w / 2, 1040 - h, w, h, 8); g.fill();
  g.fillStyle = '#fff'; g.textAlign = 'center'; g.textBaseline = 'middle'; c.lines.forEach((l, i) => g.fillText(l, W / 2, 1040 - h + 12 + 24 + i * 48)); g.restore();
}
/** Jelle's own card: rings in mm, drawn at k px per mm around the current origin. */
export const RINGS = [105, 95.7, 86.4, 77.1, 67.8, 58.6, 49.3, 40, 30.7, 21.4, 12.7, 4.4];
export function drawCard(g, k, { paper = true, size = 140, numbers = true, ink = '#17181A', bg = '#F6F3EA' } = {}) {
  g.save();
  if (paper) { g.fillStyle = bg; g.fillRect(-size / 2 * k, -size / 2 * k, size * k, size * k); }
  g.strokeStyle = ink; g.lineWidth = .45 * k;
  for (let i = 0; i < 9; i++) { g.beginPath(); g.arc(0, 0, RINGS[i] / 2 * k, 0, 7); g.stroke(); }
  g.fillStyle = ink; g.beginPath(); g.arc(0, 0, 10.7 * k, 0, 7); g.fill();
  g.strokeStyle = bg; g.beginPath(); g.arc(0, 0, 6.35 * k, 0, 7); g.stroke();
  g.fillStyle = bg; g.beginPath(); g.arc(0, 0, 2.2 * k, 0, 7); g.fill();
  if (numbers) { g.font = `500 ${2.7 * k}px ${SANS}`; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillStyle = ink;
    for (let i = 0; i < 9; i++) { const r = (RINGS[i] + RINGS[i + 1]) / 4 * k; for (const [x, y] of [[r, 0], [-r, 0], [0, r], [0, -r]]) g.fillText(i + 1, x, y); } }
  g.restore();
}
export const score = (x, y) => { const r = Math.hypot(x, y) - 2.25; let n = 0; RINGS.forEach((d, i) => { if (r <= d / 2) n = i + 1; }); return n; };
/** Times of spoken words: v.at('first edge') is when that phrase starts, v.end('first edge') when it ends. nth counts from 0. */
export function cue(vo) {
  const key = s => s.toLowerCase().replace(/[^a-z0-9]/g, ''), W = vo.words.map(w => key(w[0]));
  const find = (s, nth = 0) => { const k = s.split(/\s+/).map(key); for (let i = 0; i <= W.length - k.length; i++) if (k.every((x, j) => W[i + j] === x) && !nth--) return [i, i + k.length - 1]; throw new Error('not in the script: ' + s); };
  return { at: (s, nth) => vo.words[find(s, nth)[0]][1], end: (s, nth) => vo.words[find(s, nth)[1]][2], total: vo.end };
}
/** Panel, label and arrow in the house style; a is the opacity. */
export function panel(g, x, y, w, h, { fill = '#F6F3EA', stroke, r = 10, a = 1, lw = 3 } = {}) { if (a <= 0) return; g.save(); g.globalAlpha *= a; g.beginPath(); g.roundRect(x, y, w, h, r); if (fill) { g.fillStyle = fill; g.fill(); } if (stroke) { g.strokeStyle = stroke; g.lineWidth = lw; g.stroke(); } g.restore(); }
export function label(g, s, x, y, a = 1, { bg = C.ink, color = '#fff', size = 30, align = 'center' } = {}) { if (a <= 0) return 0; g.save(); g.globalAlpha *= a; g.font = `600 ${size}px ${SANS}`; const w = g.measureText(s).width + size, h = size * 1.6, x0 = align === 'center' ? x - w / 2 : align === 'right' ? x - w : x; g.fillStyle = bg; g.beginPath(); g.roundRect(x0, y - h / 2, w, h, 6); g.fill(); g.fillStyle = color; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(s, x0 + w / 2, y + 1); g.restore(); return w; }
/** Arrow that grows with a from 0 to 1. */
export function arrow(g, x0, y0, x1, y1, a = 1, color = C.ink, lw = 4, head = 14) { if (a <= 0) return; const x = lerp(x0, x1, a), y = lerp(y0, y1, a), q = Math.atan2(y1 - y0, x1 - x0); g.save(); g.strokeStyle = g.fillStyle = color; g.lineWidth = lw; g.beginPath(); g.moveTo(x0, y0); g.lineTo(x - Math.cos(q) * head * .8, y - Math.sin(q) * head * .8); g.stroke(); if (head) { g.beginPath(); g.moveTo(x, y); g.lineTo(x - head * 1.5 * Math.cos(q - .42), y - head * 1.5 * Math.sin(q - .42)); g.lineTo(x - head * 1.5 * Math.cos(q + .42), y - head * 1.5 * Math.sin(q + .42)); g.fill(); } g.restore(); }
export function line(g, pts, color = C.ink, lw = 4, a = 1, dash) { if (a <= 0 || pts.length < 2) return; g.save(); g.globalAlpha *= a; g.strokeStyle = color; g.lineWidth = lw; if (dash) g.setLineDash(dash); g.beginPath(); pts.forEach(([x, y], i) => i ? g.lineTo(x, y) : g.moveTo(x, y)); g.stroke(); g.restore(); }
export function dot(g, x, y, r, { fill, stroke, lw = 4, a = 1 } = {}) { if (a <= 0 || r <= 0) return; g.save(); g.globalAlpha *= a; g.beginPath(); g.arc(x, y, r, 0, 7); if (fill) { g.fillStyle = fill; g.fill(); } if (stroke) { g.strokeStyle = stroke; g.lineWidth = lw; g.stroke(); } g.restore(); }
export const pictures = async o => Object.fromEntries(await Promise.all(Object.entries(o).map(async ([k, src]) => { const i = new Image(); i.src = src; await i.decode(); return [k, i]; })));
export const paper = g => { g.fillStyle = C.paper; g.fillRect(0, 0, W, HH); };
/** Chapter name, top right. */
export const chapter = (g, s, color = C.soft) => { g.save(); if (color === '#fff') { g.shadowColor = 'rgba(0,0,0,.65)'; g.shadowBlur = 12; } text(g, s, W - 60, 82, { size: 28, weight: 500, color, align: 'right' }); g.restore(); };
/** Deterministic noise. */
export const random = seed => () => (seed = (seed * 16807) % 2147483647) / 2147483647;
