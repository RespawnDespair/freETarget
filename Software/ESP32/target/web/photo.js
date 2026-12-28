// Choosing a photo of a card and putting its corners on the corners of the paper. The photo stays on the phone.
import { svgNode } from './card_view.js';
import { convex, straighten } from './photo_math.js';
import { button, fill, h, t, toast } from './ui.js';

const LONGEST = 1600;                                                   // pixels: plenty for 0.2 mm, and quick enough on an old phone

async function load(file) {
  const url = URL.createObjectURL(file), img = new Image();
  try {
    img.src = url;
    await img.decode();
    const f = Math.min(1, LONGEST / Math.max(img.naturalWidth, img.naturalHeight));
    const canvas = h('canvas', { width: Math.round(img.naturalWidth * f), height: Math.round(img.naturalHeight * f) });
    canvas.getContext('2d', { willReadFrequently: true }).drawImage(img, 0, 0, canvas.width, canvas.height);
    return canvas;
  } finally { URL.revokeObjectURL(url); }
}

// size(): { width, height } of the paper in mm, or null when it is not filled in.
// done({ picture, url }): the straight card, to calculate with and to show.
export function photoStep({ size, done }) {
  const place = h('div', { class: 'photo-step' });
  const input = h('input', { type: 'file', accept: 'image/*', onchange: async () => {
    const file = input.files[0];
    input.value = '';                                                   // the same photo can be chosen again
    if (!file) return;
    try { corners(await load(file)); } catch { toast(t('photo_unreadable')); }
  } });
  const choose = () => (size() ? input.click() : toast(t('photo_size_first')));
  const start = () => fill(place, button(t('photo_choose'), choose));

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

    fill(place, h('p', { class: 'hint' }, t('photo_corners')), h('div', { class: 'photo', style: `aspect-ratio: ${W} / ${H}; width: min(100%, calc(60dvh * ${W / H}))` }, photo, svg, loupe),
      h('div', { class: 'grid' }, button(t('photo_ready'), finish, { class: 'main' }), button(t('photo_other'), choose)));
    draw();

    function finish() {
      const s = size();
      if (!s) { toast(t('photo_size_first')); return; }
      if (!convex(at)) { toast(t('photo_crossed')); return; }
      const mm = Math.min(6, 900 / Math.max(s.width, s.height)), w = Math.round(s.width * mm), hh = Math.round(s.height * mm);
      const picture = straighten(photo.getContext('2d').getImageData(0, 0, W, H), at, w, hh), canvas = h('canvas', { width: w, height: hh });
      canvas.getContext('2d').putImageData(new ImageData(picture.data, w, hh), 0, 0);
      fill(place, button(t('photo_other'), choose));
      done({ picture, url: canvas.toDataURL('image/jpeg', 0.85) });
    }
  }
  start();
  return place;
}
