import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { buildCard, layout, measuredOf, outside, partsOf, ringsBetween } from '../../web/make_card.js';
import { checkCard } from '../../web/scoring.js';

const file = (id) => JSON.parse(readFileSync(new URL(`../../web/cards/${id}.json`, import.meta.url)));
const near = (a, b, d = 0.06) => assert.ok(Math.abs(a - b) <= d, `${a} is not ${b}`);

test('rings between two measured ones are evenly spaced', () => {
  assert.deepEqual(ringsBetween(new Map([[1, 100], [5, 20]])), [[1, 100], [2, 80], [3, 60], [4, 40], [5, 20]].map(([points, diameter]) => ({ points, diameter })));
  const r = ringsBetween(new Map([[1, 105], [10, 21.4], [11, 12.7], [12, 4.4]]));
  file('rings-12-140').targets[0].rings.forEach((x, i) => { assert.equal(r[i].points, x.points); near(r[i].diameter, x.diameter); });
  assert.deepEqual(ringsBetween(new Map([[10, 50]])), [{ points: 10, diameter: 50 }]);
});

test('a stored card gives back what was measured', () => {
  const m = measuredOf(file('rings-12-140').targets[0].rings);
  assert.deepEqual([...m.keys()], [1, 10, 11, 12]);
  assert.deepEqual([...measuredOf(file('air-rifle-10m').targets[0].rings).keys()].slice(0, 1), [1]);
});

test('building and taking apart', () => {
  const parts = { name: 'Five', width: 170, height: 160, black: 20, measured: new Map([[6, 40], [10, 8]]), targets: layout(5, 170, 160) };
  const card = buildCard(parts);
  assert.deepEqual(checkCard({ ...card, id: 'x' }), []);
  assert.deepEqual(card.name, { en: 'Five', nl: 'Five' });
  assert.equal(card.targets.length, 5);
  assert.deepEqual([card.targets[0].x, card.targets[0].y], [-42.5, 40]);        // left 42.5, top 40
  assert.deepEqual([card.targets[4].x, card.targets[4].y], [0, 0]);
  const again = partsOf(card, 'en');
  assert.deepEqual(again.targets, parts.targets); assert.deepEqual([...again.measured], [...parts.measured]);
  assert.deepEqual([again.name, again.width, again.height, again.black], ['Five', 170, 160, 20]);
  for (const id of ['rings-12-140', 'air-rifle-10m']) {                       // nothing gets lost
    const c = file(id), copy = buildCard(partsOf(c, 'en'));
    c.targets[0].rings.forEach((r, i) => near(copy.targets[0].rings[i].diameter, r.diameter)); near(copy.targets[0].x, c.targets[0].x, 0.001); assert.equal(copy.targets[0].white, c.targets[0].white);
  }
});

test('cards of others that this screen cannot show are left alone', () => {
  const c = file('air-rifle-10m');
  assert.equal(partsOf({ ...c, targets: [{ ...c.targets[0], rings: [{ points: 5, diameter: 40 }, { points: 10, diameter: 20 }] }] }, 'en'), null);
  assert.equal(partsOf({ ...c, targets: [c.targets[0], { ...c.targets[0], rings: c.targets[0].rings.slice(1) }] }, 'en'), null);
});

test('usual layouts stay on the paper', () => {
  for (let n = 1; n <= 9; n++) {
    const places = layout(n, 170, 100);
    assert.equal(places.length, n);
    assert.equal(new Set(places.map((p) => `${p.left} ${p.top}`)).size, n);
    for (const p of places) assert.ok(p.left > 0 && p.left < 170 && p.top > 0 && p.top < 100);
  }
  assert.deepEqual(layout(1, 170, 100), [{ left: 85, top: 50 }]);
});

test('outside the opening', () => {
  const card = buildCard({ name: 'x', width: 170, height: 170, black: null, measured: new Map([[1, 100], [10, 10]]), targets: [{ left: 95, top: 85 }] });
  assert.equal(outside(card, 130, false), false); assert.equal(outside(card, 119, false), true);
  const corner = buildCard({ name: 'x', width: 170, height: 170, black: null, measured: new Map([[1, 20], [10, 10]]), targets: [{ left: 135, top: 35 }] });
  assert.equal(outside(corner, 130, false), false); assert.equal(outside(corner, 130, true), true);
});
