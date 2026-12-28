// Making or changing a card with figures: tap them on a photo of the card, and give each its points.
import { act } from './api.js';
import { svgNode } from './card_view.js';
import { buildFigures, figuresOf, labelPlace, MOST_FIGURES, MOST_POINTS, ready } from './figures.js';
import { outside } from './make_card.js';
import { photoStep } from './photo.js';
import { loadPhoto, sendPhoto, toCanvas } from './photos.js';
import { findFigure, printed } from './photo_math.js';
import { distanceTo } from './scoring.js';
import { button, confirm, field, fill, h, lang, number, parse, t, toast } from './ui.js';

const LINE = '#1f8fff', CHOSEN = '#ff6a13';
let work = null;                                 // kept when you leave without saving: tapping all figures is some work

const fresh = (card) => { const p = card && figuresOf(card, lang()); return { card, name: p?.name ?? '', oldName: p?.name, width: p?.width ?? null, height: p?.height ?? null, figures: p?.figures ?? [], photo: null, mask: null }; };

// Without a card: a new one, or the one you were making.
export function openFigures(app, card) {
  if (!work || (work.card?.id ?? null) !== (card?.id ?? null)) work = fresh(card ?? null);
  app.go('figures');
}

export function showFigureEdit(app, main) {
  work ??= fresh(null);
  let chosen = -1, corner = -1, adjust = false, view = null, held = null;
  const svg = svgNode('svg', { 'font-family': 'system-ui, sans-serif', role: 'img', 'aria-label': t('card_example') });
  const frame = h('div', { class: 'example' }, svg);
  const tools = h('div', { class: 'tools' }), list = h('div', { class: 'grid' }), warn = h('p', { class: 'warning', hidden: true }, t('card_outside')), wrong = h('p', { class: 'warning', role: 'alert', hidden: true }), what = h('p', { class: 'hint' });
  const flat = (f) => f.outline.flat(), size = () => (work.width > 0 && work.height > 0 ? { width: work.width, height: work.height } : null);
  const paper = () => size() ?? { width: 140, height: 140 };

  function look() {                              // the part of the card in the picture
    const { width, height } = paper();
    view = { x: 0, y: 0, w: width, h: height };
    if (!adjust) return;
    const xs = work.figures[chosen].outline.map((p) => p[0]), ys = work.figures[chosen].outline.map((p) => p[1]);
    const w = Math.max(20, Math.max(...xs) - Math.min(...xs), ((Math.max(...ys) - Math.min(...ys)) * width) / height) * 1.3;
    view = { w, h: (w * height) / width, x: (Math.min(...xs) + Math.max(...xs) - w) / 2, y: (Math.min(...ys) + Math.max(...ys) - (w * height) / width) / 2 };
  }

  function picture() {
    const { width, height } = paper(), mm = view.w / (svg.clientWidth || 340);
    svg.setAttribute('viewBox', `${view.x} ${view.y} ${view.w} ${view.h}`);
    svg.style.aspectRatio = `${width} / ${height}`;
    svg.style.width = `min(100%, calc(60dvh * ${width / height}))`;
    svg.style.touchAction = adjust ? 'none' : 'manipulation';         // you can scroll past it, except while dragging points
    svg.replaceChildren(svgNode('rect', { x: 0, y: 0, width, height, fill: '#fdfdfb' }), ...(work.photo ? [svgNode('image', { href: work.photo.url, width, height, preserveAspectRatio: 'none' })] : []),
      ...work.figures.flatMap((f, i) => {
        const colour = i === chosen ? CHOSEN : LINE, { x, y } = labelPlace(flat(f));
        return [svgNode('polygon', { points: f.outline.join(' '), fill: colour, 'fill-opacity': adjust ? 0.08 : 0.2, stroke: colour, 'stroke-width': 2.5 * mm, 'stroke-linejoin': 'round' }),
          ...(adjust ? [] : [svgNode('circle', { cx: x, cy: y, r: 11 * mm, fill: colour }), svgNode('text', { x, y: y + 5 * mm, 'font-size': 14 * mm, 'font-weight': 700, 'text-anchor': 'middle', fill: '#16181a' }, i + 1)])];
      }),
      ...(adjust ? work.figures[chosen].outline.map(([cx, cy], i) => svgNode('circle', { cx, cy, r: (i === corner ? 9 : 6) * mm, fill: i === corner ? CHOSEN : '#ffffff', stroke: '#16181a', 'stroke-width': 1.5 * mm })) : []));
  }

  function draw() {
    if (chosen >= work.figures.length) chosen = -1;
    if (chosen < 0) adjust = false;
    frame.hidden = !work.photo && !work.figures.length;
    look();
    picture();
    const { OPENING, ROUND } = app.state?.settings ?? {};
    warn.hidden = !OPENING || !size() || !outside(buildFigures(work), OPENING, ROUND);
    wrong.hidden = true;
    what.textContent = adjust ? t('adjust_hint') : work.photo ? t('figures_tap') : work.figures.length ? t('figures_no_photo') : t('figures_start');
    if (adjust) {
      const o = work.figures[chosen].outline;
      fill(tools, button(t('point_add'), () => {
        if (o.length >= MOST_POINTS) { toast(t('point_most', { n: MOST_POINTS })); return; }
        const i = Math.max(0, corner), p = o[i], q = o[(i + 1) % o.length];
        o.splice(i + 1, 0, [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2]); corner = i + 1; draw();
      }), button(t('point_remove'), () => { o.splice(corner, 1); corner = -1; draw(); }, { disabled: corner < 0 || o.length <= 3 }), button(t('adjust_done'), () => { adjust = false; corner = -1; draw(); }, { class: 'main' }));
    } else {
      fill(tools, chosen >= 0 && button(t('adjust', { n: chosen + 1 }), () => { adjust = true; corner = -1; draw(); }), chosen >= 0 && button(t('figure_remove', { n: chosen + 1 }), () => { work.figures.splice(chosen, 1); chosen = -1; rows(); draw(); }),
        size() && button(t('figure_draw'), () => {
          const { width, height } = paper(), r = Math.min(width, height) / 8;
          add(Array.from({ length: 8 }, (_, i) => [width / 2 + r * Math.cos((i * Math.PI) / 4), height / 2 + r * Math.sin((i * Math.PI) / 4)]));
        }));
    }
  }

  // One field for the points of each figure.
  function rows() {
    fill(list, work.figures.map((f, i) => field(t('figure_points', { n: i + 1 }), h('input', { inputmode: 'numeric', autocomplete: 'off', 'data-key': `points${i}`, value: Number.isFinite(f.points) ? number(f.points, 2) : '',
      onfocus: () => { if (!adjust) { chosen = i; draw(); } }, oninput: (e) => { f.points = parse(e.target.value); } }))));
  }

  function add(outline) {
    if (work.figures.length >= MOST_FIGURES) { toast(t('figure_most', { n: MOST_FIGURES })); return; }
    work.figures.push({ points: NaN, outline });
    chosen = work.figures.length - 1;
    rows();
    draw();
  }

  function tap(x, y) {
    const hit = work.figures.findIndex((f) => distanceTo(flat(f), x, y) === 0);
    if (hit >= 0) { chosen = hit; draw(); return; }
    if (!work.photo) { toast(t('figures_start')); return; }
    const { width, height } = paper(), p = work.photo.picture, fx = p.width / width, fy = p.height / height;
    work.mask ??= printed(p, fx);
    const found = findFigure(work.mask, x * fx, y * fy, fx, MOST_POINTS);
    if (found) add(found.map(([a, b]) => [a / fx, b / fy])); else toast(t('figure_none'));
  }

  // A card that has a photo starts with it. It is smaller than a new one, but good enough to find figures on.
  if (work.card?.photo && !work.photo) {
    const mine = work;
    loadPhoto(work.card.photo).then(async (url) => {
      if (!url) return;
      const canvas = await toCanvas(url, 900);
      if (mine.photo || work !== mine) return;
      mine.photo = { url, canvas, kept: work.card.photo, picture: canvas.getContext('2d').getImageData(0, 0, canvas.width, canvas.height) };
      if (svg.isConnected) draw();
    });
  }

  const at = (e) => { const b = svg.getBoundingClientRect(); return [view.x + ((e.clientX - b.left) / b.width) * view.w, view.y + ((e.clientY - b.top) / b.height) * view.h]; };
  svg.addEventListener('click', (e) => { if (!adjust) tap(...at(e)); });
  svg.addEventListener('pointerdown', (e) => {
    if (!adjust) return;
    const p = at(e), o = work.figures[chosen].outline, away = (q) => Math.hypot(q[0] - p[0], q[1] - p[1]);
    corner = o.reduce((best, q, i) => (away(q) < away(o[best]) ? i : best), 0);
    held = [o[corner][0] - p[0], o[corner][1] - p[1]];
    svg.setPointerCapture(e.pointerId);
    picture();
  });
  svg.addEventListener('pointermove', (e) => {
    if (!held) return;
    const p = at(e), { width, height } = paper();
    work.figures[chosen].outline[corner] = [Math.max(0, Math.min(width, p[0] + held[0])), Math.max(0, Math.min(height, p[1] + held[1]))];
    picture();
  });
  for (const e of ['pointerup', 'pointercancel']) svg.addEventListener(e, () => { if (held) { held = null; draw(); } });

  // The figures lie on the photo, so they grow with it when the size of the paper was wrong.
  const sizeField = (key) => h('input', { inputmode: 'decimal', autocomplete: 'off', 'data-key': key, placeholder: 140, value: work[key] > 0 ? number(work[key], 2) : '', onchange: (e) => {
    const v = parse(e.target.value), old = work[key], k = key === 'width' ? 0 : 1;
    if (!(v >= 10 && v <= 1000)) { e.target.value = old > 0 ? number(old, 2) : ''; toast(t('error_bad_value')); return; }
    if (work.photo && old > 0) for (const f of work.figures) f.outline = f.outline.map((p) => p.map((c, i) => (i === k ? (c * v) / old : c)));
    work[key] = v;
    draw();
  } });

  const save = button(t('save'), async () => {
    const say = (text) => { wrong.textContent = text; wrong.hidden = false; }, missing = ready(work.figures);
    if (!work.name.trim() || !size()) { say(t('card_missing')); return; }
    if (missing) { say(missing === 'none' ? t('figures_none') : t('figures_points')); return; }
    const name = work.name.trim(), made = buildFigures({ ...work, name: work.card && name === work.oldName ? work.card.name : name });
    save.disabled = true;
    const sent = work.photo && !work.photo.kept ? await sendPhoto(work.photo.canvas) : { id: work.photo?.kept ?? work.card?.photo };
    if (sent.id) made.photo = sent.id;
    const error = sent.error ?? (work.card ? await act('card_edit', { id: work.card.id, card: made }) : await act('card_add', { card: made }));
    if (error && sent.id && work.photo && !work.photo.kept) act('photo_remove', { id: sent.id });       // nothing uses it now
    save.disabled = false;
    if (error) { say(t('error_' + error)); return; }
    work = null;
    toast(t('saved'));
    app.go('settings');
  }, { class: 'main' });

  main.append(h('section', {}, field(t('name'), h('input', { maxlength: 40, autocomplete: 'off', 'data-key': 'name', value: work.name, oninput: (e) => { work.name = e.target.value; } })),
    h('div', { class: 'grid' }, field(t('paper_width'), sizeField('width')), field(t('paper_height'), sizeField('height')))),
    h('section', {}, h('h2', {}, t('photo')), h('p', { class: 'hint' }, t('photo_hint')), photoStep({ size, done: (photo) => { work.photo = photo; work.mask = null; draw(); svg.scrollIntoView({ block: 'center' }); } })),
    h('section', {}, h('h2', {}, t('figures')), what, frame, warn, tools, h('p', { class: 'hint' }, t('figures_points_hint')), list),
    wrong, save, button(t('start_over'), () => confirm(t('start_over_sure'), t('start_over'), () => { work = fresh(work.card); app.go('figures'); })));
  rows();
  draw();
  return { update() {} };
}
