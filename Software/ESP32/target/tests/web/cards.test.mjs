import test from 'node:test';
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { checkCard } from '../../web/scoring.js';

const folder = new URL('../../web/cards/', import.meta.url);
const files = readdirSync(folder).filter((f) => f.endsWith('.json') && f !== 'index.json');
const load = (f) => JSON.parse(readFileSync(new URL(f, folder)));

test('every card file is valid and listed', () => {
  assert.ok(files.length >= 2);
  for (const f of files) {
    assert.deepEqual(checkCard(load(f)), [], f);
    assert.equal(`${load(f).id}.json`, f);
  }
  assert.deepEqual(load('index.json').sort(), files.map((f) => f.replace('.json', '')).sort());
});

test('mistakes are found', () => {
  const good = load('rings-12-140.json');
  const change = (fn) => { const c = structuredClone(good); fn(c); return checkCard(c); };
  assert.deepEqual(change((c) => { c.format = 2; }), ['format']);
  assert.deepEqual(change((c) => { c.targets = []; }), ['no_targets']);
  assert.deepEqual(change((c) => { c.targets[0].rings[3].diameter = 0; }), ['diameter']);
  assert.deepEqual(change((c) => { c.targets[0].rings[3].points = 7.5; }), ['points']);
  assert.deepEqual(change((c) => { c.targets[0].rings[3].points = 5; }), ['same_points']);
  assert.deepEqual(change((c) => { c.width = 0; }), ['size']);
  assert.deepEqual(change((c) => { delete c.name.nl; }), ['name']);
  assert.deepEqual(checkCard(null), ['format']);
});
