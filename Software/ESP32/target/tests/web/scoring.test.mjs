import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { evaluate, score, shiftCard, total } from '../../web/scoring.js';

const load = (id) => JSON.parse(readFileSync(new URL(`../../web/cards/${id}.json`, import.meta.url)));
const rings = load('rings-12-140');
const at = (d) => ({ x: 1.25 + d, y: -0.4 });

test('points at the edges of the rings', () => {
  for (const [distance, points] of [[0, 12], [4.4, 12], [4.5, 11], [8.55, 11], [8.65, 10], [12.9, 10], [13, 9], [54.7, 1], [54.8, 0], [90, 0]]) {
    assert.equal(score(rings, at(distance), 4.5).points, points, `at ${distance} mm`);
  }
});

test('official air rifle card', () => {
  const card = load('air-rifle-10m');
  assert.equal(score(card, { x: 0, y: 2.4 }, 4.5).points, 10);
  assert.equal(score(card, { x: 0, y: 2.6 }, 4.5).points, 9);
  assert.equal(score(card, { x: 0, y: 24.9 }, 4.5).points, 1);
  assert.equal(score(card, { x: 0, y: 25.1 }, 4.5).points, 0);
});

test('a shot belongs to the nearest target', () => {
  const target = (x) => ({ ...rings.targets[0], x, y: 0 });
  const two = { ...rings, targets: [target(-40), target(40)] };
  assert.deepEqual(score(two, { x: 38, y: 0 }, 4.5), { target: 1, points: 12 });
  assert.deepEqual(score(two, { x: -40, y: 0 }, 4.5), { target: 0, points: 12 });
});

test('print that is not in the middle of the paper', () => {
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} should be ${b}`);
  const centred = { ...rings, targets: [{ ...rings.targets[0], x: 0, y: 0 }] };
  let t = shiftCard(centred, { left: 71.5, right: 69, top: 70.8, bottom: 70 }).targets[0];
  near(t.x, 1.25); near(t.y, -0.4);
  t = shiftCard(rings, { left: 70, right: 70, top: 70, bottom: 70 }).targets[0];
  near(t.x, 0); near(t.y, 0);
  assert.equal(rings.targets[0].x, 1.25);
  assert.equal(shiftCard(rings, null), rings);
});

test('several targets move together', () => {
  const two = { ...rings, targets: [{ ...rings.targets[0], x: -30, y: 0 }, { ...rings.targets[0], x: 30, y: 0 }] };
  assert.deepEqual(shiftCard(two, { left: 72, right: 68, top: 70, bottom: 70 }).targets.map((t) => t.x), [-28, 32]);
});

test('total', () => {
  const shots = [
    { x: 1.25, y: -0.4, outcome: 'hit', counted: true, removed: false },
    { ...at(13), outcome: 'corrected', counted: true, removed: false },
    { ...at(0), outcome: 'uncertain', counted: false, removed: false },
    { ...at(0), outcome: 'hit', counted: true, removed: true },
    { ...at(0), outcome: 'none', counted: false, removed: false },
  ];
  assert.equal(total(rings, shots, 4.5), 21);
  assert.equal(total(rings, [], 4.5), 0);
});

test('evaluate: places, points and total of a card', () => {
  const shots = [
    { n: 1, x: 1.25, y: -0.4, outcome: 'hit', counted: true, removed: false },
    { n: 2, x: 1.25, y: -0.4, outcome: 'uncertain', counted: false, removed: false },
    { n: 3, x: 0, y: 0, outcome: 'none', counted: false, removed: false },
    { n: 4, x: 0, y: 0, outcome: 'hit', counted: true, removed: true },
  ];
  const e = evaluate({ card: rings, margins: null, calibre: 4.5, dx: 13, dy: 0, shots });
  assert.deepEqual(e.shots.map((s) => s.points), [9, 9, null, 10]);
  assert.equal(e.shots[0].x, 14.25);
  assert.equal(e.total, 9);
  assert.equal(e.fired, 3);
  assert.equal(shots[0].x, 1.25);
});
