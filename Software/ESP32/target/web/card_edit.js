// Making or changing a ring card: sizes in, and a picture that changes along.
import { act } from './api.js';
import { drawCard, svgNode } from './card_view.js';
import { buildCard, layout, outside, partsOf, ringsBetween } from './make_card.js';
import { loadPhoto, sendPhoto, toCanvas } from './photos.js';
import { photoStep } from './photo.js';
import { checkCard } from './scoring.js';
import { button, field, fill, h, lang, number, parse, t, toast } from './ui.js';

const EXAMPLE = { width: 140, height: 140, outer_points: 1, outer: 105, inner_points: 10, inner: 10 };       // drawn until the real size is filled in
const SVG = 'http://www.w3.org/2000/svg';
let start = null;

// Without a card: a new one.
export function openCard(app, card) {
  start = card ?? null;
  app.go('edit');
}

export async function saveCardFile(app, card) {
  const { id, photo, ...rest } = card, picture = photo ? await loadPhoto(photo) : null;
  if (picture) rest.photo = picture;                                    // in the file itself, for someone else
  const url = URL.createObjectURL(new Blob([JSON.stringify(rest, null, 1)], { type: 'application/json' }));
  h('a', { href: url, download: `${app.cardName(card).replace(/[^\p{L}\p{N}]+/gu, '-') || id}.json` }).click();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}

export async function readCardFile(app, file) {
  let card = null;
  try { card = JSON.parse(await file.text()); } catch { /* not a card: said below */ }
  if (checkCard(card).length) { toast(t('error_bad_card')); return; }
  const picture = card.photo;
  delete card.photo;
  if (typeof picture === 'string' && picture.startsWith('data:image/')) {
    let canvas = null;
    try { canvas = await toCanvas(picture, 900); } catch { /* the card is still good without it */ }
    const sent = canvas ? await sendPhoto(canvas) : {};
    if (sent.error) { toast(t('error_' + sent.error)); return; }
    if (sent.id) card.photo = sent.id;
  }
  if (await app.act('card_add', { card })) toast(t('saved')); else if (card.photo) act('photo_remove', { id: card.photo });
}

export function showCardEdit(app, main) {
  const card = start, parts = card && partsOf(card, lang()), inputs = {}, between = new Map();
  const known = parts ? [...parts.measured] : [], first = known[0], last = known.at(-1);
  let targets = parts?.targets ?? layout(1, EXAMPLE.width, EXAMPLE.height), moved = !!parts, chosen = 0, held = null, photo = null;
  for (const [points, diameter] of known.slice(1, -1)) between.set(points, number(diameter, 2));

  const input = (key, value, example) => {
    inputs[key] = h('input', { ...(key === 'name' ? { maxlength: 40 } : { inputmode: 'decimal' }), autocomplete: 'off', 'data-key': key, value: value == null ? '' : typeof value === 'number' ? number(value, 2) : value,
      placeholder: example ?? '', oninput: draw });
    return inputs[key];
  };
  const svg = document.createElementNS(SVG, 'svg'), rings = h('div', { class: 'grid' }), numbers = h('div', { class: 'row numbers' }), place = h('div', { class: 'grid' }), warn = h('p', { class: 'warning', hidden: true }), wrong = h('p', { class: 'warning', role: 'alert', hidden: true });
  svg.setAttribute('font-family', 'system-ui, sans-serif');
  svg.setAttribute('role', 'img');
  svg.setAttribute('aria-label', t('card_example'));

  // What is filled in, with the example for what is not.
  function read() {
    const v = {}, missing = [], bad = [];
    for (const [key, example] of Object.entries(EXAMPLE)) {
      const empty = inputs[key].value.trim() === '', n = parse(inputs[key].value);
      if (empty) missing.push(key); else if (!(n > 0)) bad.push(key);
      v[key] = n > 0 ? n : example;
    }
    if (!inputs.name.value.trim()) missing.push('name');
    const black = inputs.black.value.trim() === '' ? 0 : parse(inputs.black.value);
    if (!(black >= 0)) bad.push('black');
    const from = v.outer_points, to = v.inner_points, whole = Number.isInteger(from) && Number.isInteger(to) && to > from && to - from < 20 && to <= 100;
    const measured = new Map(whole ? [[from, v.outer], [to, v.inner]] : [[1, v.outer]]);
    for (const [points, text] of between) {
      if (text.trim() === '' || points <= from || points >= to) continue;
      const n = parse(text);
      if (n > 0) measured.set(points, n); else bad.push('between');
    }
    const list = ringsBetween(measured), smaller = list.every((r, i) => i === 0 || r.diameter < list[i - 1].diameter);
    return { missing, bad, whole, smaller, list, from, to, parts: { name: inputs.name.value.trim(), width: v.width, height: v.height, black: black || 0, white: parts?.white, measured, targets } };
  }

  function draw() {
    let r = read();
    const { width, height } = r.parts;
    if (!moved) { targets = layout(targets.length, width, height); r = read(); }
    const c = buildCard(r.parts);
    svg.setAttribute('viewBox', `${-width / 2} ${-height / 2} ${width} ${height}`);
    drawCard(svg, c, [], { calibre: 1, px: svg.clientWidth || 260 });
    if (photo) {                                                        // lines over the photo, to compare them with the print
      const mm = width / (svg.clientWidth || 260);
      svg.replaceChildren(svgNode('image', { href: photo.url, x: -width / 2, y: -height / 2, width, height, preserveAspectRatio: 'none' }),
        ...c.targets.flatMap((x) => x.rings.map((ring) => svgNode('circle', { cx: x.x, cy: -x.y, r: ring.diameter / 2, fill: 'none', stroke: '#1f8fff', 'stroke-width': 1.5 * mm }))));
    }
    if (targets.length > 1) {
      const ring = document.createElementNS(SVG, 'circle'), mm = width / (svg.clientWidth || 260);
      for (const [k, value] of Object.entries({ cx: c.targets[chosen].x, cy: -c.targets[chosen].y, r: r.list[0].diameter / 2 + 2 * mm, fill: 'none', stroke: '#1f8fff', 'stroke-width': 2.5 * mm })) ring.setAttribute(k, value);
      svg.append(ring);
    }
    const { OPENING, ROUND } = app.state?.settings ?? {};
    warn.textContent = t('card_outside');
    warn.hidden = !OPENING || !outside(c, OPENING, ROUND);
    wrong.hidden = true;

    // the rings in between: only rebuilt when there are others, so a field stays under your fingers
    const keys = r.whole ? r.list.slice(1, -1).map((x) => x.points) : [];
    if (rings.dataset.keys !== keys.join()) {
      rings.dataset.keys = keys.join();
      fill(rings, keys.map((p) => field(t('ring_n', { n: p }), h('input', { inputmode: 'decimal', autocomplete: 'off', 'data-key': `ring${p}`, value: between.get(p) ?? '', oninput: (e) => { between.set(p, e.target.value); draw(); } }))));
    }
    for (const x of r.list) { const i = rings.querySelector(`[data-key="ring${x.points}"]`); if (i) i.placeholder = number(x.diameter, 1); }
    fill(numbers, targets.length > 1 && targets.map((_, i) => button(String(i + 1), () => { chosen = i; draw(); }, { 'aria-pressed': String(i === chosen), 'aria-label': t('target_n', { n: i + 1 }), 'data-key': `target${i}` })));
    for (const key of ['left', 'top']) if (document.activeElement !== inputs[key]) inputs[key].value = number(targets[chosen][key], 2);
  }

  function put(key, value) {
    targets = targets.map((x, i) => (i === chosen ? { ...x, [key]: value } : x));
    moved = true;
  }
  const at = (e) => {
    const b = svg.getBoundingClientRect(), { width, height } = read().parts;
    return { left: ((e.clientX - b.left) / b.width) * width, top: ((e.clientY - b.top) / b.height) * height, width, height };
  };
  svg.addEventListener('pointerdown', (e) => {
    const p = at(e), away = (x) => Math.hypot(x.left - p.left, x.top - p.top);
    chosen = targets.reduce((best, x, i) => (away(x) < away(targets[best]) ? i : best), 0);
    held = { left: targets[chosen].left - p.left, top: targets[chosen].top - p.top };
    svg.setPointerCapture(e.pointerId);
    draw();
  });
  svg.addEventListener('pointermove', (e) => {
    if (!held) return;
    const p = at(e), step = (v, most) => Math.min(most, Math.max(0, Math.round(v * 2) / 2));
    put('left', step(p.left + held.left, p.width));
    put('top', step(p.top + held.top, p.height));
    draw();
  });
  for (const e of ['pointerup', 'pointercancel']) svg.addEventListener(e, () => { held = null; });

  const size = () => { const r = read(); return r.missing.concat(r.bad).some((k) => k === 'width' || k === 'height') ? null : { width: r.parts.width, height: r.parts.height }; };
  const under = h('details', {}, h('summary', {}, t('photo_under')), h('p', { class: 'hint' }, t('photo_under_hint')),
    photoStep({ size, done: (p) => { photo = p; svg.classList.add('large'); draw(); svg.scrollIntoView({ block: 'center' }); } }));

  const count = h('select', { 'data-key': 'count', onchange: () => {
    const { width, height } = read().parts;
    targets = layout(Number(count.value), width, height); moved = false; chosen = 0;
    draw();
  } }, Array.from({ length: 9 }, (_, i) => h('option', { value: i + 1, selected: i + 1 === targets.length }, i + 1)));
  for (const key of ['left', 'top']) {
    inputs[key] = h('input', { inputmode: 'decimal', autocomplete: 'off', 'data-key': key, onfocus: (e) => e.target.select(), oninput: (e) => { const v = parse(e.target.value); if (v >= 0) { put(key, v); draw(); } } });
  }
  fill(place, field(t('from_left'), inputs.left), field(t('from_top'), inputs.top));

  const save = button(t('save'), async () => {
    const r = read(), say = (text) => { wrong.textContent = text; wrong.hidden = false; };
    if (r.bad.length || (!r.missing.length && !r.whole)) { say(r.bad.length ? t('error_bad_value') : t('card_points')); return; }
    if (r.missing.length) { say(t('card_missing')); inputs[r.missing[0]].focus(); return; }
    if (!r.smaller) { say(t('card_smaller')); return; }
    const made = buildCard({ ...r.parts, name: parts && r.parts.name === parts.name ? card.name : r.parts.name });
    save.disabled = true;
    const error = card ? await act('card_edit', { id: card.id, card: made }) : await act('card_add', { card: made });
    save.disabled = false;
    if (error) { say(t('error_' + error)); return; }
    toast(t('saved'));
    app.go('settings');
  }, { class: 'main' });

  main.append(h('div', { class: 'example' }, svg), h('p', { class: 'hint' }, t('card_example_hint')), warn, under,
    h('section', {}, field(t('name'), input('name', parts?.name)), h('div', { class: 'grid' }, field(t('paper_width'), input('width', parts?.width, EXAMPLE.width)), field(t('paper_height'), input('height', parts?.height, EXAMPLE.height)))),
    h('section', {}, h('h2', {}, t('rings')), h('p', { class: 'hint' }, t('rings_hint')),
      h('div', { class: 'grid' }, field(t('outer_points'), input('outer_points', first?.[0], EXAMPLE.outer_points)), field(t('outer'), input('outer', first?.[1], EXAMPLE.outer)),
        field(t('inner_points'), input('inner_points', last?.[0], EXAMPLE.inner_points)), field(t('inner'), input('inner', last?.[1], EXAMPLE.inner))),
      field(t('black'), input('black', parts?.black), t('black_hint')),
      h('details', {}, h('summary', {}, t('rings_between')), h('p', { class: 'hint' }, t('rings_between_hint')), rings)),
    h('section', {}, h('h2', {}, t('targets')), field(t('target_count'), count), h('p', { class: 'hint' }, t('targets_hint')), numbers, place),
    wrong, save);
  draw();
  return { update() {} };
}
