import test from 'node:test';
import assert from 'node:assert/strict';
import { buildFigures, figuresOf, labelPlace, ready } from '../../web/figures.js';
import { outside } from '../../web/make_card.js';
import { checkCard, distanceTo, evaluate, score, shiftCard } from '../../web/scoring.js';

const block = (x, y, w, h, points) => ({ points, outline: [[x, y], [x + w, y], [x + w, y + h], [x, y + h]] });
const L = { points: 7, outline: [[20, 20], [50, 20], [50, 26], [26, 26], [26, 50], [20, 50]] };         // from the left and the top edge
const make = (...figures) => buildFigures({ name: 'Planes', width: 140, height: 120, figures });
const at = (left, top) => ({ x: left - 70, y: 60 - top });
const points = (card, left, top, calibre = 4.5) => score(card, at(left, top), calibre).points;

test('distance to an outline', () => {
  const square = [-10, -10, 10, -10, 10, 10, -10, 10];
  assert.equal(distanceTo(square, 0, 0), 0); assert.equal(distanceTo(square, 13, 0), 3); assert.equal(distanceTo(square, 13, 14), 5);
});

test('the edge of the hole must touch the figure', () => {
  const card = make(L);
  assert.equal(points(card, 23, 40), 7); assert.equal(points(card, 17.8, 40), 7); assert.equal(points(card, 17.7, 40), 0);
  assert.equal(points(card, 40, 40), 0, 'in the hollow of the L');
  assert.equal(points(card, 28.2, 40), 7); assert.equal(points(card, 28.2, 40, 4), 0);
});

test('two figures', () => {
  const big = block(10, 10, 80, 80, 3), small = block(92, 40, 6, 6, 9), card = make(big, small);
  assert.equal(points(card, 88, 43), 3, 'nearer to the middle of the small one, but in the large one');
  assert.equal(points(card, 91, 43), 9, 'touches both: the highest'); assert.equal(points(card, 95, 43), 9); assert.equal(points(card, 120, 100), 0);
});

test('rings and a figure on one card', () => {
  const card = { ...make(block(100, 50, 20, 20, 5)) };
  card.targets = [{ x: -30, y: 0, rings: [{ points: 1, diameter: 40 }, { points: 10, diameter: 5 }] }, ...card.targets];
  assert.deepEqual(checkCard(card), []);
  assert.equal(points(card, 40, 60), 10); assert.equal(points(card, 110, 60), 5); assert.equal(points(card, 80, 60), 0);
});

test('there and back again', () => {
  const figures = [L, block(80, 70, 30, 10.5, 5)], card = make(...figures);
  assert.deepEqual(checkCard(card), []); assert.deepEqual(card.name, { en: 'Planes', nl: 'Planes' });
  assert.deepEqual(figuresOf(card, 'en'), { name: 'Planes', width: 140, height: 120, figures });
  assert.equal(figuresOf({ ...card, targets: [{ x: 0, y: 0, rings: [{ points: 1, diameter: 5 }] }] }, 'en'), null);
  const moved = shiftCard(card, { left: 72, right: 68, top: 60, bottom: 60 }); assert.notEqual(moved.targets[0].x, card.targets[0].x); assert.deepEqual(moved.targets[0].outline, card.targets[0].outline);
  assert.equal(evaluate({ card, calibre: 4.5, dx: 0, dy: 0, shots: [{ ...at(23, 40), outcome: 'hit', counted: true, removed: false }, { ...at(130, 5), outcome: 'hit', counted: true, removed: false }] }).total, 7);
});

test('mistakes in a file', () => {
  const change = (fn) => { const c = make(L); fn(c.targets[0]); return checkCard(c); };
  assert.deepEqual(change((x) => { x.points = 0; }), ['points']); assert.deepEqual(change((x) => { x.outline.length = 4; }), ['outline']);
  assert.deepEqual(change((x) => { x.outline.pop(); }), ['outline']); assert.deepEqual(change((x) => { x.outline[2] = 'a'; }), ['outline']);
  assert.deepEqual(change((x) => { delete x.outline; }), ['no_rings']);
});

test('the number stands inside the figure, also in a hollow one', () => {
  const o = make(L).targets[0].outline, p = labelPlace(o);
  assert.equal(distanceTo(o, p.x, p.y), 0); assert.ok(p.room > 2.5 && p.room < 4.5, String(p.room));
});

test('outside the opening', () => {
  assert.equal(outside(make(block(10, 10, 40, 40, 1)), 130, false), false); assert.equal(outside(make(block(3, 10, 40, 40, 1)), 130, false), true);
  assert.equal(outside(make(block(10, 5, 40, 40, 1)), 130, true), true);
});

test('what is still missing', () => {
  assert.equal(ready([]), 'none'); assert.equal(ready([{ ...L, points: NaN }]), 'points'); assert.equal(ready([{ ...L, points: 1.5 }]), 'points'); assert.equal(ready([L]), null);
});
