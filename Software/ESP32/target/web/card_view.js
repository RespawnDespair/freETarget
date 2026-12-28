// Draws a card with its shots, and lets fingers zoom and move it.
// A view: size of the card in mm, width on the screen in px, zoom, and the card position in the middle of the screen.
import { labelPlace } from './figures.js';
import { loadPhoto, photoNow } from './photos.js';

const SVG = 'http://www.w3.org/2000/svg';
const MAX_ZOOM = 8;

const scale = (v) => (v.px / v.width) * v.zoom;

export const toScreen = (v, p) => ({
  x: v.px / 2 + (p.x - v.x) * scale(v),
  y: (v.px * v.height) / v.width / 2 - (p.y - v.y) * scale(v),
});

export const toCard = (v, s) => ({
  x: v.x + (s.x - v.px / 2) / scale(v),
  y: v.y - (s.y - (v.px * v.height) / v.width / 2) / scale(v),
});

export function viewBox(v) {
  const w = v.width / v.zoom, h = v.height / v.zoom;
  return `${v.x - w / 2} ${-v.y - h / 2} ${w} ${h}`;
}

function onCard(v) {
  const x = (v.width - v.width / v.zoom) / 2, y = (v.height - v.height / v.zoom) / 2;
  return { ...v, x: Math.min(x, Math.max(-x, v.x)) + 0, y: Math.min(y, Math.max(-y, v.y)) + 0 };
}

export function zoomAt(v, finger, factor) {
  const zoom = Math.min(MAX_ZOOM, Math.max(1, v.zoom * factor));
  const fixed = toCard(v, finger), moved = toCard({ ...v, zoom }, finger);
  return onCard({ ...v, zoom, x: v.x + fixed.x - moved.x, y: v.y + fixed.y - moved.y });
}

export const shooterLabel = (shooter, t) => shooter.name || t('shooter_number', { n: shooter.id });

export function svgNode(name, attributes, text) {
  const e = document.createElementNS(SVG, name);
  for (const [k, value] of Object.entries(attributes)) e.setAttribute(k, value);
  if (text !== undefined) e.textContent = text;
  return e;
}

const el = svgNode;

// Colours are attributes, not CSS, because the same drawing is also saved as a picture.
const PAPER = '#fdfdfb', INK = '#16181a', LAST = '#ff6a13', EARLIER = '#1f8fff';

// A figure: grey, so the colours of the shots stand out on it.
function drawFigure(t, mm, numbers, photo) {
  const xy = (_, i) => i % 2 === 0, line = Math.max(0.25, 0.8 * mm);
  const out = [el('polygon', { points: t.outline.map((v, i) => (xy(v, i) ? t.x + v : -t.y - v)).join(' '), fill: photo ? 'none' : '#c3c9cc', 'fill-rule': 'evenodd', stroke: INK, 'stroke-width': line, ...(photo && { 'stroke-opacity': 0.55 }), 'stroke-linejoin': 'round' })];
  if (numbers && !photo) {
    const p = labelPlace(t.outline), size = Math.min(5, Math.max(2, p.room * 1.1));
    out.push(el('text', { x: t.x + p.x, y: -t.y - p.y + size * 0.36, 'font-size': size, 'text-anchor': 'middle', fill: INK, opacity: 0.75 }, t.points));
  }
  return out;
}

function drawTarget(t, mm, numbers, photo) {
  if (t.outline) return drawFigure(t, mm, numbers, photo);
  const line = Math.max(0.25, 0.6 * mm);        // still visible in a small picture
  const out = [];
  const rings = [...t.rings].sort((a, b) => b.diameter - a.diameter);
  const centre = { cx: t.x, cy: -t.y };
  if (t.black) out.push(el('circle', { ...centre, r: t.black / 2, fill: INK }));
  if (t.white) out.push(el('circle', { ...centre, r: t.white / 2, fill: PAPER }));
  rings.forEach((ring, i) => {
    const inBlack = t.black && ring.diameter < t.black;
    out.push(el('circle', { ...centre, r: ring.diameter / 2, fill: 'none', stroke: inBlack ? PAPER : INK, 'stroke-width': line }));
    const inner = rings[i + 1]?.diameter ?? 0, band = (ring.diameter - inner) / 2;
    if (numbers && !inBlack && ring.diameter !== t.black && band >= 2.2) {
      const r = (ring.diameter + inner) / 4, size = Math.min(3.4, band * 0.75);
      for (const [x, y] of [[-r, 0], [r, 0], [0, -r], [0, r]]) {
        out.push(el('text', { x: t.x + x, y: -t.y + y + size * 0.36, 'font-size': size, 'text-anchor': 'middle', fill: INK, opacity: 0.75 }, ring.points));
      }
    }
  });
  return out;
}

const newest = new WeakMap();

// over: the photo is already there, underneath; only what lies on it is drawn.
export function drawCard(svg, card, shots, options) {
  const { calibre, zoom = 1, px = 360, labels, over = false } = options, turn = {};
  const id = card.photo && card.targets.every((x) => x.outline) ? card.photo : 0, photo = id ? photoNow(id) : null;
  newest.set(svg, turn);
  if (id && photo === undefined) loadPhoto(id).then((url) => { if (url && newest.get(svg) === turn) drawCard(svg, card, shots, options); });       // the figures until then
  const w = card.width, h = card.height, mm = w / px / zoom;       // mm: one screen pixel
  const shown = shots.filter((s) => !s.removed && s.outcome !== 'none');
  const last = shots.filter((s) => !s.removed).at(-1);              // may be one without a position: then nothing is highlighted
  const names = labels ?? (shown.length <= 10 || zoom > 1.5);
  const nodes = [...(over ? [] : [el('rect', { x: -w / 2, y: -h / 2, width: w, height: h, fill: PAPER })]), ...(photo && !over ? [el('image', { href: photo, x: -w / 2, y: -h / 2, width: w, height: h, preserveAspectRatio: 'none' })] : []),
    ...(photo && px < 200 ? [] : card.targets.flatMap((t) => drawTarget(t, mm, px >= 200, photo)))];
  for (const s of shown) {
    const colour = s === last ? LAST : EARLIER, sure = s.outcome !== 'uncertain' || s.counted;
    nodes.push(el('circle', { cx: s.x, cy: -s.y, r: calibre / 2, fill: sure ? colour : PAPER, 'fill-opacity': sure ? 0.92 : 0.6,
      stroke: sure ? '#ffffff' : colour, 'stroke-width': (sure ? 1.5 : 2.5) * mm }));
    if (!sure) nodes.push(el('text', { x: s.x, y: -s.y + calibre * 0.27, 'font-size': calibre * 0.8, 'font-weight': 700, 'text-anchor': 'middle', fill: INK }, '?'));
  }
  for (const s of names ? shown : shown.slice(-1)) {
    nodes.push(el('text', { x: s.x + calibre / 2 + 2 * mm, y: -s.y - calibre / 2 + 3 * mm, 'font-size': 13 * mm, 'font-weight': 700, fill: INK,
      stroke: '#ffffff', 'stroke-width': 3.5 * mm, 'stroke-linejoin': 'round', 'paint-order': 'stroke' }, s.n));
  }
  svg.replaceChildren(...nodes);
}

// A small picture of an empty card, for choosing one.
export function cardPicture(card, px = 84) {
  const svg = el('svg', { class: 'sample', viewBox: `${-card.width / 2} ${-card.height / 2} ${card.width} ${card.height}`, 'aria-hidden': 'true' });
  drawCard(svg, card, [], { calibre: 1, px });
  return svg;
}

// onTap(shot) for a tap on or near a dot, onDrag(dx, dy) in mm instead of moving the view.
export function createCardView({ onTap, onDrag, onZoom } = {}) {
  const svg = el('svg', { class: 'card', 'font-family': 'system-ui, sans-serif', role: 'img' });
  let view = { width: 1, height: 1, px: 1, zoom: 1, x: 0, y: 0 }, shown = null;
  const fingers = new Map();
  let travelled = 0, spread = 0;

  const at = (e) => { const b = svg.getBoundingClientRect(); return { x: e.clientX - b.left, y: e.clientY - b.top }; };
  const middle = () => { const f = [...fingers.values()]; return { x: f.reduce((a, p) => a + p.x, 0) / f.length, y: f.reduce((a, p) => a + p.y, 0) / f.length }; };
  const distance = () => { const [a, b] = [...fingers.values()]; return Math.hypot(a.x - b.x, a.y - b.y); };

  function draw() {
    if (!shown) return;
    view.px = svg.clientWidth || view.px;
    svg.setAttribute('viewBox', viewBox(view));
    svg.style.touchAction = view.zoom > 1 || onDrag ? 'none' : 'pan-y';
    drawCard(svg, shown.card, shown.shots, { calibre: shown.calibre, zoom: view.zoom, px: view.px });
  }
  function change(next) {
    const was = view.zoom;
    view = next;
    draw();
    if ((was > 1) !== (view.zoom > 1)) onZoom?.(view.zoom > 1);
  }

  svg.addEventListener('pointerdown', (e) => {
    fingers.set(e.pointerId, at(e));
    svg.setPointerCapture(e.pointerId);
    if (fingers.size === 1) travelled = 0;
    if (fingers.size === 2) spread = distance();
  });
  svg.addEventListener('pointermove', (e) => {
    if (!fingers.has(e.pointerId)) return;
    const before = middle();
    fingers.set(e.pointerId, at(e));
    const now = middle(), dx = now.x - before.x, dy = now.y - before.y;
    travelled += Math.hypot(dx, dy);
    if (fingers.size === 2) {
      const d = distance();
      change(zoomAt(view, now, d / spread));
      spread = d;
      travelled = 99;
    } else if (onDrag) onDrag(dx / scale(view), -dy / scale(view));
    else if (view.zoom > 1) change(onCard({ ...view, x: view.x - dx / scale(view), y: view.y + dy / scale(view) }));
  });
  const up = (e) => {
    const finger = fingers.get(e.pointerId);
    fingers.delete(e.pointerId);
    if (e.type !== 'pointerup' || !finger || fingers.size || travelled > 8 || !onTap || !shown) return;
    const near = shown.shots.filter((s) => !s.removed && s.outcome !== 'none')
      .map((s) => { const p = toScreen(view, s); return [Math.hypot(p.x - finger.x, p.y - finger.y), s]; })
      .sort((a, b) => a[0] - b[0])[0];
    if (near && near[0] < 24) onTap(near[1]);
  };
  svg.addEventListener('pointerup', up);
  svg.addEventListener('pointercancel', up);
  svg.addEventListener('wheel', (e) => { if (e.ctrlKey) { e.preventDefault(); change(zoomAt(view, at(e), Math.exp(-e.deltaY / 100))); } }, { passive: false });
  new ResizeObserver(draw).observe(svg);

  return {
    svg,
    show(card, shots, calibre, label, key) {
      if (!shown || shown.key !== key || card.width !== view.width || card.height !== view.height) {
        view = { ...view, width: card.width, height: card.height, zoom: 1, x: 0, y: 0 };
        onZoom?.(false);
      }
      shown = { card, shots, calibre, key };
      svg.style.aspectRatio = `${card.width} / ${card.height}`;
      svg.setAttribute('aria-label', label);
      draw();
    },
    whole() { change({ ...view, zoom: 1, x: 0, y: 0 }); },
  };
}
