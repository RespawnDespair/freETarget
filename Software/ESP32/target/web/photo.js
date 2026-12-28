// Choosing a photo of a card and putting its corners on the corners of the paper. The photo stays on the phone.
import { svgNode } from './card_view.js';
import { convex, straighten } from './photo_math.js';
import { kindOf } from './photo_kind.js';
import { paint, toCanvas } from './photos.js';
import { button, fill, h, number, t } from './ui.js';

const LONGEST = 1600;                                                   // pixels: plenty for 0.2 mm, and quick enough on an old phone

// { canvas } or { problem }: what to tell.
async function load(file) {
  const url = URL.createObjectURL(file);
  try {
    return { canvas: await toCanvas(url, LONGEST) };
  } catch {
    try { return { canvas: paintBitmap(await createImageBitmap(file)) }; } catch { /* neither way: find out why */ }
    let kind = 'empty';
    try { kind = kindOf(new Uint8Array(await file.slice(0, 16).arrayBuffer())); } catch { /* cannot even be read */ }
    if (kind === 'empty') return { problem: t('photo_empty') };
    if (kind === 'heic') return { problem: t('photo_heic') };
    return { problem: t('photo_unreadable', { kind: kind === 'other' ? '?' : kind.toUpperCase(), size: number(file.size / 1e6, 1) }) };
  } finally { URL.revokeObjectURL(url); }
}
const paintBitmap = (b) => { const f = Math.min(1, LONGEST / Math.max(b.width, b.height)); return paint(b, Math.round(b.width * f), Math.round(b.height * f)); };

// size(): { width, height } of the paper in mm, or null when it is not filled in.
// done({ picture, canvas, url }): the straight card, to calculate with, to keep and to show.
export function photoStep({ size, done }) {
  const place = h('div', { class: 'photo-step' }), problem = h('p', { class: 'warning', role: 'alert', hidden: true });
  const computer = matchMedia('(pointer: fine)').matches;
  // Only a phone needs to know that it is about photos: then it offers the camera. On a computer it could make good files impossible to choose.
  const input = h('input', { type: 'file', accept: computer ? null : 'image/*', onchange: () => {
    const file = input.files[0];
    input.value = '';                                                   // the same photo can be chosen again
    take(file);
  } });
  const tell = (text) => { problem.textContent = text ?? ''; problem.hidden = !text; };
  const choose = () => input.click();
  const show = (...nodes) => fill(place, ...nodes, computer && h('p', { class: 'hint' }, t('photo_drop')), problem);
  async function take(file) {
    if (!file) return;
    const photo = await load(file);
    tell(photo.problem);
    if (photo.canvas) corners(photo.canvas);
  }
  place.addEventListener('dragover', (e) => e.preventDefault());
  place.addEventListener('drop', (e) => { e.preventDefault(); take(e.dataTransfer.files[0]); });

  function corners(photo) {
    const W = photo.width, H = photo.height, at = [[0.1, 0.1], [0.9, 0.1], [0.9, 0.9], [0.1, 0.9]].map(([x, y]) => [x * W, y * H]);
    const svg = svgNode('svg', { viewBox: `0 0 ${W} ${H}`, role: 'img', 'aria-label': t('photo_corners') }), loupe = h('canvas', { class: 'loupe', width: 220, height: 220, hidden: true });
    let held = -1, from = null;

    function draw() {
      const px = W / (svg.clientWidth || 340);
      svg.replaceChildren(svgNode('polygon', { points: at.join(' '), fill: 'none', stroke: '#1f8fff', 'stroke-width': 2 * px }),
        ...at.map(([cx, cy], i) => svgNode('circle', { cx, cy, r: 11 * px, fill: i === held ? 'none' : 'rgb(31 143 255 / 0.35)', stroke: '#ffffff', 'stroke-width': 2.5 * px })));
      loupe.hidden = held < 0;
      if (held < 0) return;
      const [x, y] = at[held], c = loupe.getContext('2d'), r = 22 * px;   // what your finger covers, three times as large
      loupe.style[x < W / 2 ? 'right' : 'left'] = '6px'; loupe.style[x < W / 2 ? 'left' : 'right'] = 'auto';
      c.fillStyle = '#16181a'; c.fillRect(0, 0, 220, 220);
      c.drawImage(photo, x - r, y - r, 2 * r, 2 * r, 0, 0, 220, 220);
      c.strokeStyle = '#1f8fff'; c.lineWidth = 2; c.beginPath(); c.moveTo(110, 0); c.lineTo(110, 220); c.moveTo(0, 110); c.lineTo(220, 110); c.stroke();
    }
    const point = (e) => { const b = svg.getBoundingClientRect(); return [((e.clientX - b.left) / b.width) * W, ((e.clientY - b.top) / b.height) * H]; };
    const put = ([x, y]) => { at[held] = [Math.max(0, Math.min(W, x)), Math.max(0, Math.min(H, y))]; draw(); };
    svg.addEventListener('pointerdown', (e) => {
      const p = point(e), away = (q) => Math.hypot(q[0] - p[0], q[1] - p[1]);
      held = at.reduce((best, q, i) => (away(q) < away(at[best]) ? i : best), 0);
      from = away(at[held]) < 30 * (W / svg.clientWidth) ? [at[held][0] - p[0], at[held][1] - p[1]] : [0, 0];       // on it: drag. Beside it: it comes to your finger
      svg.setPointerCapture(e.pointerId);
      put([p[0] + from[0], p[1] + from[1]]);
    });
    svg.addEventListener('pointermove', (e) => { if (held >= 0) { const p = point(e); put([p[0] + from[0], p[1] + from[1]]); } });
    for (const e of ['pointerup', 'pointercancel']) svg.addEventListener(e, () => { held = -1; draw(); });

    show(h('p', { class: 'hint' }, t('photo_corners')), h('div', { class: 'photo', style: `aspect-ratio: ${W} / ${H}; width: min(100%, calc(60dvh * ${W / H}))` }, photo, svg, loupe),
      h('div', { class: 'grid' }, button(t('photo_ready'), finish, { class: 'main' }), button(t('photo_other'), choose)));
    draw();

    function finish() {
      const s = size();
      if (!s) { tell(t('photo_size_first')); return; }
      if (!convex(at)) { tell(t('photo_crossed')); return; }
      tell();
      const mm = Math.min(6, 900 / Math.max(s.width, s.height)), w = Math.round(s.width * mm), hh = Math.round(s.height * mm);
      const picture = straighten(photo.getContext('2d').getImageData(0, 0, W, H), at, w, hh), canvas = h('canvas', { width: w, height: hh });
      canvas.getContext('2d').putImageData(new ImageData(picture.data, w, hh), 0, 0);
      show(button(t('photo_other'), choose));
      done({ picture, canvas, url: canvas.toDataURL('image/jpeg', 0.85) });
    }
  }
  show(button(t('photo_choose'), choose));
  return place;
}
