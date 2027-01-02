import test from 'node:test';
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { TEXTS, translate } from '../../web/texts.js';

const web = new URL('../../web/', import.meta.url);
const sources = readdirSync(web).filter((f) => /\.(js|html|css)$/.test(f)).map((f) => [f, readFileSync(new URL(f, web), 'utf8')]);

test('both languages have the same texts, none empty', () => {
  assert.deepEqual(Object.keys(TEXTS.en).sort(), Object.keys(TEXTS.nl).sort());
  for (const lang of ['en', 'nl']) for (const [key, text] of Object.entries(TEXTS[lang])) assert.ok(text.trim(), `${lang} ${key}`);
  const slots = (s) => (s.match(/\{\w+\}/g) ?? []).sort();
  for (const key of Object.keys(TEXTS.en)) assert.deepEqual(slots(TEXTS.en[key]), slots(TEXTS.nl[key]), key);
});

test('every text that is used exists, and every text is used', () => {
  const used = new Set();
  for (const [file, source] of sources) {
    if (file === 'texts.js') continue;
    for (const [, key] of source.matchAll(/\bt\('([a-z0-9_]+)'[,)]/g)) used.add(key);
    for (const [, key] of source.matchAll(/data-t="([a-z0-9_]+)"/g)) used.add(key);
  }
  for (const key of used) assert.ok(key in TEXTS.en, key);
  const codes = /^(reason|error|fault|mode|outcome|reset|corner|type)_/;
  assert.deepEqual(Object.keys(TEXTS.en).filter((key) => !used.has(key) && !codes.test(key)), [], 'not used');
});

test('every code the target can send has a text', () => {
  const need = {
    reason: ['missing_mic', 'too_sensitive', 'outside', 'disagree'],
    error: ['unknown_shooter', 'unknown_shot', 'history_full', 'bad_value', 'unknown_card', 'unknown_action', 'bad_request', 'storage', 'other_shooter', 'same_name', 'bad_line', 'not_linked', 'still_linked', 'card_full', 'unknown_weapon', 'weapon_in_use', 'bad_card', 'card_in_use', 'too_many_cards', 'bad_photo', 'unknown_photo', 'connection'],
    fault: ['stuck', 'silent', 'dead', 'storage'],
    mode: ['ready', 'stopped', 'testing', 'waiting', 'hit', 'heard'],
    outcome: ['hit', 'corrected', 'uncertain', 'none'],
    reset: ['none', 'panic', 'interrupt_watchdog', 'task_watchdog', 'watchdog', 'low_voltage'],
    type: ['break_barrel', 'pcp', 'co2', 'pump', 'other'],
    corner: ['N', 'E', 'S', 'W'],
  };
  for (const [kind, codes] of Object.entries(need)) for (const code of codes) assert.ok(`${kind}_${code}` in TEXTS.en, `${kind}_${code}`);
});

test('names are filled in literally', () => {
  assert.equal(translate('en', 'hang_card', { name: 'Jan "Piet" <b>é😀 $& {name}' }), 'Hang up the card of Jan "Piet" <b>é😀 $& {name}');
});

test('nothing unsafe and nothing from outside', () => {
  for (const [file, source] of sources) {
    assert.doesNotMatch(source, /innerHTML|outerHTML|insertAdjacentHTML|document\.write/, file);
    assert.doesNotMatch(source.replaceAll('http://www.w3.org/2000/svg', ''), /https?:\/\//, file);
  }
});
