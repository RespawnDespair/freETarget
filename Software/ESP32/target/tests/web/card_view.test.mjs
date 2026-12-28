import test from 'node:test';
import assert from 'node:assert/strict';
import { shooterLabel, toCard, toScreen, viewBox, zoomAt } from '../../web/card_view.js';

const near = (a, b, what) => assert.ok(Math.abs(a - b) < 1e-9, `${what}: ${a} should be ${b}`);
const view = (zoom, x = 0, y = 0) => ({ width: 140, height: 140, px: 350, zoom, x, y });

test('from card to screen and back', () => {
  for (const v of [view(1), view(3, 12, -20)]) {
    for (const p of [{ x: 0, y: 0 }, { x: 31.5, y: -44 }]) {
      const q = toCard(v, toScreen(v, p));
      near(q.x, p.x, 'x'); near(q.y, p.y, 'y');
    }
  }
});

test('up on the card is up on the screen', () => {
  assert.deepEqual(toScreen(view(1), { x: 0, y: 0 }), { x: 175, y: 175 });
  assert.deepEqual(toScreen(view(1), { x: 70, y: 70 }), { x: 350, y: 0 });
  assert.equal(viewBox(view(2, 10, 20)), '-25 -55 70 70');
});

test('zooming keeps the point under the fingers in place', () => {
  const v = view(1), finger = { x: 250, y: 100 }, before = toCard(v, finger);
  const after = toCard(zoomAt(v, finger, 2.5), finger);
  near(after.x, before.x, 'x'); near(after.y, before.y, 'y');
});

test('the view stays on the card', () => {
  const out = zoomAt(view(3, 40, 40), { x: 0, y: 0 }, 0.01);
  assert.deepEqual([out.zoom, out.x, out.y], [1, 0, 0]);
  assert.equal(zoomAt(view(1), { x: 0, y: 0 }, 100).zoom, 8);
});

test('names', () => {
  const t = (key, v) => `${key} ${v.n}`;
  assert.equal(shooterLabel({ id: 2, name: 'Jan "Piet" <b>é😀' }, t), 'Jan "Piet" <b>é😀');
  assert.equal(shooterLabel({ id: 2, name: '' }, t), 'shooter_number 2');
});
