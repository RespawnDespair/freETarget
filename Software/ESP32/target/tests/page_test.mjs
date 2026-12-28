#!/usr/bin/env node
// Walks through the page in Chrome, against the real logic (fake_target.mjs), in two phone sizes and both languages.
// Pictures of every view go to tests/out/page. Needs Chrome (or set CHROME), so it is not part of run.sh.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { startFake } from './fake_target.mjs';

const OUT = fileURLToPath(new URL('./out/page', import.meta.url)), PORT = Number(process.env.PORT ?? 8791);
const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
mkdirSync(OUT, { recursive: true });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

const target = startFake(PORT);
const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', '--no-first-run', '--hide-scrollbars', `--user-data-dir=${mkdtempSync(join(tmpdir(), 'page-test-'))}`, 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const endpoint = await new Promise((done) => { let all = ''; chrome.stderr.on('data', (d) => { all += d; const m = all.match(/ws:\/\/\S+/); if (m) done(m[0]); }); });
const devtools = `http://${new URL(endpoint).host}`;

const problems = [];
async function phone(width, height, lang, dark = false) {
  const tab = await (await fetch(`${devtools}/json/new?about:blank`, { method: 'PUT' })).json();
  const ws = new WebSocket(tab.webSocketDebuggerUrl), waiting = new Map();
  let id = 0;
  await new Promise((r) => { ws.onopen = r; });
  ws.onmessage = ({ data }) => {
    const m = JSON.parse(data);
    if (m.id) { waiting.get(m.id)(m); waiting.delete(m.id); }
    if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text);
    if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error' && !/400/.test(m.params.entry.text)) problems.push(m.params.entry.text);
  };
  const send = (method, params = {}) => new Promise((done) => { waiting.set(++id, done); ws.send(JSON.stringify({ id, method, params })); });
  const run = async (expression) => {
    const { result } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (result.exceptionDetails) throw new Error(`${expression}: ${result.exceptionDetails.exception?.description}`);
    return result.result.value;
  };
  const until = async (expression, what = expression) => {
    for (let i = 0; i < 60; i++) { if (await run(expression)) return; await sleep(50); }
    await p.picture('FAILED');
    throw new Error(`waited in vain for: ${what}`);
  };
  const p = {
    run, until, send, name: `${width}-${lang}${dark ? '-dark' : ''}`,
    text: (s) => until(`document.body?.innerText.includes(${JSON.stringify(s)})`, s),
    async tap(text) {
      const find = `[...(document.querySelector('dialog[open]') ?? document).querySelectorAll('button, a, label')].find((e) => e.offsetParent !== null && !e.disabled && (e.innerText.trim() === ${JSON.stringify(text)} || e.getAttribute('aria-label') === ${JSON.stringify(text)} || e.innerText.trim().startsWith(${JSON.stringify(text + '\n')})))`;
      await until(`!!${find}`, `button ${text}`);
      await run(`${find}.click()`);
      await sleep(60);
    },
    async type(key, value) { await run(`(() => { const e = document.querySelector('[data-key="${key}"]'); e.focus(); e.value = ${JSON.stringify(value)}; e.dispatchEvent(new Event('change', { bubbles: true })); e.blur(); })()`); await sleep(150); },
    async picture(name, whole = false) {
      await sleep(200);
      const wide = await run('document.documentElement.scrollWidth - innerWidth');
      if (wide > 0) problems.push(`${p.name} ${name}: ${wide} px too wide`);
      const small = await run(`[...document.querySelectorAll('button, a, select, input:not([type=checkbox]):not([type=radio])')].filter((e) => e.offsetParent && (e.getBoundingClientRect().height < 44)).map((e) => e.innerText || e.dataset.key)`);
      if (small.length) problems.push(`${p.name} ${name}: lower than 44 px: ${small}`);
      const { result } = await send('Page.captureScreenshot', { captureBeyondViewport: whole, ...(whole && { clip: { x: 0, y: 0, width, height: await run('document.documentElement.scrollHeight'), scale: 1 } }) });
      writeFileSync(`${OUT}/${name}-${p.name}.png`, Buffer.from(result.data, 'base64'));
    },
  };
  for (const domain of ['Page', 'Runtime', 'Log']) await send(`${domain}.enable`);
  await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 2, mobile: true });
  await send('Emulation.setTouchEmulationEnabled', { enabled: true });
  await send('Emulation.setFocusEmulationEnabled', { enabled: true });      // both phones are awake
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: dark ? 'dark' : 'light' }] });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `if (location.port && !sessionStorage.seen) { sessionStorage.seen = 1; localStorage.language = '${lang}'; }` });
  await send('Page.navigate', { url: `http://localhost:${PORT}/` });
  return p;
}
const shot = async (x, y, more = '1 0') => { const [o, r] = more.split(' '); return JSON.parse(await target.ask(`shot ${o} ${r} ${x} ${y} 15`)).ok; };
const state = async () => JSON.parse(await target.ask('state 0'));
const step = async (name, fn) => { await fn(); console.log('ok  ', name); };

try {
  const a = await phone(375, 667, 'en'), b = await phone(412, 915, 'nl');
  await step('first look', async () => {
    await a.text('Ready'); await b.text('Klaar'); await a.text('No shots yet');
    await a.picture('empty');
    assert.equal((await state()).clock, true);
  });
  await step('shots appear by themselves, with points', async () => {
    await shot(1.25, -0.4); await shot(14, 6); await shot(-22, 9, '2 0');
    await a.text('corrected'); await b.text('gecorrigeerd');
    await shot(-3, -30, '3 0'); await shot(0, 0, '4 1');
    await a.text('uncertain, not counted'); await a.text('no position');
    await a.picture('shoot'); await b.picture('shoot');
  });
  await step('count an uncertain shot, remove one, undo', async () => {
    const total = () => a.run(`Number(document.querySelector('.score p:last-child strong').innerText)`), before = await total();
    await a.run(`document.querySelector('[data-key="shot4"]').click()`);
    await a.picture('uncertain'); await a.tap('Count this shot');
    await a.until(`Number(document.querySelector('.score p:last-child strong').innerText) > ${before}`);
    const more = await total();
    await a.run(`document.querySelector('[data-key="shot1"]').click()`); await a.tap('Remove this shot');
    await a.text('Shot 1 removed'); await a.until(`Number(document.querySelector('.score p:last-child strong').innerText) === ${more - 12}`);
    await a.tap('Undo'); await a.until(`Number(document.querySelector('.score p:last-child strong').innerText) === ${more}`);
  });
  await step('settings: shooters, a refused value, the print', async () => {
    await a.tap('Settings'); await a.text('Add a shooter'); await a.picture('settings-shooters');
    assert.equal(await a.run(`!!document.querySelector('[data-key="SENSOR"], [data-key="TEMPERATURE"], [data-key="sideleft"]')`), false);      // each on its own tab
    await a.type('name1', 'Anna');
    await b.until(`document.querySelector('.people')?.offsetParent && document.querySelector('.people').innerText.trim() === 'Anna'`, 'the name of a single shooter');
    await b.picture('one-name');
    await a.run(`(() => { const i = document.querySelector('[data-key="new"]'); i.focus(); i.value = 'Jan "Piet" <b>é😀'; i.form.requestSubmit(); })()`);
    await a.until(`document.querySelector('[data-key="name2"]')?.value === 'Jan "Piet" <b>é😀'`);
    await a.tap('Target'); await a.picture('settings-target', true); await a.type('SENSOR', '5'); await a.text('does not accept'); assert.equal(await a.run(`document.querySelector('[data-key="SENSOR"]').value`), '260');
    await a.type('X_OFFSET', '-1,5'); assert.equal((await state()).settings.X_OFFSET, -1.5);
    await a.run(`document.querySelector('[data-key="Z_OFFSET"]').focus()`); await a.send('Input.insertText', { text: '12,5' }); await a.tap('Card types');      // typed, then straight to another tab
    await a.until(`!!document.querySelector('[data-key="sideleft"]')`); await sleep(150); assert.equal((await state()).settings.Z_OFFSET, 12.5);
    assert.equal(await a.run(`document.querySelectorAll('section svg').length`), 2); await a.picture('settings-cards');
    for (const [side, mm] of [['left', '60'], ['right', '61'], ['top', '62'], ['bottom', '63']]) {        // from field to field with the keyboard
      await a.run(`document.querySelector('[data-key="side${side}"]').focus()`); await a.send('Input.insertText', { text: mm });
    }
    await a.run('document.activeElement.blur()'); await sleep(200);
    assert.deepEqual((await state()).margins['rings-12-140'], { left: 60, right: 61, top: 62, bottom: 63 });
    for (const [side, mm] of [['right', '69'], ['top', '70.8'], ['bottom', '70']]) await a.type('side' + side, mm);
    await a.type('sideleft', '72'); assert.equal((await state()).margins['rings-12-140'].left, 72);
    await a.run(`document.querySelector('[data-key="air-rifle-10m"]').click()`); await a.until(`document.querySelector('[data-key="sideleft"]').value === '40'`);
    await a.type('sidetop', '41'); assert.equal((await state()).margins['air-rifle-10m'].top, 41); assert.equal((await state()).margins['rings-12-140'].left, 72);
    await a.tap('Nederlands'); await a.text('Kaartsoorten'); await a.tap('English'); await a.text('Card types');
    await b.tap('Instellingen'); for (const tab of ['Schutters', 'Wapens', 'Kaartsoorten', 'Doel']) { await b.tap(tab); await b.picture(`settings-${tab}`); } await b.tap('Terug');
  });
  await step('typed text stays when the keyboard closes or something else changes', async () => {
    const fill = async (key, text) => { await a.run(`document.querySelector('[data-key="${key}"]').focus()`); await a.send('Input.insertText', { text }); await a.run('document.activeElement.blur()'); await sleep(150); };
    const value = (key) => a.run(`document.querySelector('[data-key="${key}"]').value`);
    await a.tap('Shooters'); await fill('new', 'Kim'); await target.ask('act {"do":"set","TEMPERATURE":19}'); await sleep(700); assert.equal(await value('new'), 'Kim');
    await a.tap('Target'); await fill('password', 'verysecret'); await target.ask('act {"do":"set","TEMPERATURE":20}'); await sleep(700); assert.equal(await value('password'), 'verysecret');
    await a.run(`document.querySelector('[data-key="password"]').focus()`);              // with a mouse, straight from the field to the button
    await target.ask('act {"do":"set","TEMPERATURE":21}'); await sleep(700);
    await a.run(`document.querySelector('.wifi button').scrollIntoView({ block: 'center' })`);
    const r = await a.run(`(() => { const b = document.querySelector('.wifi button').getBoundingClientRect(); return { x: b.x + b.width / 2, y: b.y + b.height / 2 }; })()`);
    await a.send('Input.dispatchMouseEvent', { type: 'mousePressed', ...r, button: 'left', clickCount: 1 }); await sleep(150); await a.send('Input.dispatchMouseEvent', { type: 'mouseReleased', ...r, button: 'left', clickCount: 1 });
    await a.text('The WiFi restarts'); await a.run(`document.querySelector('dialog .danger').click()`); await a.text('This WiFi has a password');
    assert.equal((await state()).open, false); assert.equal(await value('password'), '');
    await target.ask('act {"do":"set","WIFI_PWD":"","TEMPERATURE":20}'); await a.tap('Shooters'); await a.run(`(() => { const e = document.querySelector('[data-key="new"]'); e.value = ''; e.dispatchEvent(new Event('input')); })()`);
  });
  await step('align: drag five dots', async () => {
    await shot(5, 5); await shot(8, -4); await shot(-6, 2);
    await a.tap('Target'); await a.until(`[...document.querySelectorAll('button')].some((x) => x.innerText === 'Align with your card' && !x.disabled)`);
    await a.tap('Align with your card'); await a.text('0 mm right');
    await a.run(`document.querySelector('.card').scrollIntoView({ block: 'center' })`);
    const r = await a.run(`(() => { const b = document.querySelector('.card').getBoundingClientRect(); return { x: b.x + b.width / 2, y: b.y + b.height / 2, mm: b.width / 140.5 }; })()`);
    for (const [type, d] of [['mousePressed', 0], ['mouseMoved', 5], ['mouseMoved', 10], ['mouseReleased', 10]]) await a.send('Input.dispatchMouseEvent', { type, x: r.x + d * r.mm, y: r.y, button: 'left', buttons: 1, clickCount: 1 });
    await a.text('10 mm right'); await a.tap('Down 0.5 mm'); await a.text('-0.5 mm up'); await a.picture('align');
    await a.tap('Save'); await a.text('Last shot');
    const s = (await state()).settings; assert.ok(Math.abs(s.X_OFFSET - 8.5) < 0.06 && s.Y_OFFSET === -0.5, JSON.stringify(s));
    await target.ask('act {"do":"set","X_OFFSET":0,"Y_OFFSET":0}');
  });
  await step('taking turns', async () => {
    await a.tap('Jan "Piet" <b>é😀: 0 points'); await a.text('Hang up the card of Jan "Piet" <b>é😀'); await a.text('Stopped: shots are ignored');
    await b.text('Gestopt'); await a.picture('switch'); assert.equal(await shot(0, 0), false);
    await a.tap('Start'); await target.ask('act {"do":"magazine","size":2}');
    await shot(3, 3); await shot(-9, 12); await b.text('Nu: Anna'); await b.picture('next');
    await b.tap('Anna schiet'); await b.text('Hang de kaart van Anna op'); await b.tap('Verder met deze kaart'); await b.text('Klaar');
  });
  await step('another type of card, straight from the shooting page', async () => {
    await a.until(`document.querySelector('[data-key="who1"]').getAttribute('aria-pressed') === 'true'`);
    const before = (await state()).shooters[0].card.shots.length;
    await a.picture('card-button');
    await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.text('Your shots stay');
    assert.equal(await a.run(`document.querySelectorAll('dialog svg').length`), 2);
    await a.picture('change-card');
    await a.run(`document.querySelector('dialog [data-key="air-rifle-10m"]').click()`);
    await a.until(`document.querySelector('[data-key="change_card"]').innerText.includes('Air rifle 10 m') && !document.querySelector('dialog')`);
    let s = await state(); assert.equal(s.shooters[0].card.id, 'air-rifle-10m'); assert.equal(s.shooters[0].card.shots.length, before);
    await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.run(`document.querySelector('dialog [data-key="rings-12-140"]').click()`);
    await a.until(`document.querySelector('[data-key="change_card"]').innerText.includes('12 rings')`);
  });
  await step('a weapon of your own', async () => {
    const total = () => a.run(`Number(document.querySelector('.score p:last-child strong').innerText)`), before = await total();
    await a.run(`document.querySelector('[data-key="change_weapon"]').click()`); await a.tap('Add a weapon'); await a.tap('Save'); await a.text('does not accept');
    await a.type('weapon_name', 'HW 100 <b>'); await a.type('weapon_type', 'pcp'); await a.type('weapon_calibre', 'own'); await a.type('own_calibre', '9,5'); await a.picture('weapon'); await a.tap('Save');
    await a.until(`document.querySelector('[data-key="change_weapon"]').innerText.includes('HW 100 <b>') && !document.querySelector('dialog')`);
    const s = await state(), w = s.weapons[1]; assert.deepEqual([w.name, w.type, w.calibre, s.shooters[0].weapon, s.shooters[1].weapon], ['HW 100 <b>', 'pcp', 9.5, w.id, s.weapons[0].id]);
    await a.until(`Number(document.querySelector('.score p:last-child strong').innerText) > ${before}`); await a.picture('own-weapon');      // a wider pellet touches more
  });
  await step('new card and history', async () => {
    await a.until(`document.querySelector('[data-key="who1"]').getAttribute('aria-pressed') === 'true'`);
    await a.tap('New card'); await a.text('Which card is hanging?'); assert.equal(await a.run(`document.querySelectorAll('dialog svg').length`), 2); await a.picture('new-card'); await a.tap('Air rifle 10 m'); await a.tap('Save and start');
    await a.text('No shots yet'); assert.equal((await state()).shooters[0].card.id, 'air-rifle-10m');
    await a.tap('History'); await a.text('Anna'); await a.picture('history');
    await a.run(`document.querySelector('.cards button').click()`); await a.text('Save to phone'); await a.picture('old-card'); await a.tap('Save to phone');
    await a.until(`document.querySelector('dialog img')?.naturalWidth === 1080`);
    const png = await a.run(`document.querySelector('dialog img').src`); writeFileSync(`${OUT}/saved-card.png`, Buffer.from(png.split(',')[1], 'base64'));
    await a.tap('Close'); await a.tap('Back');
  });
  await step('microphone test counts nothing', async () => {
    await b.tap('Instellingen'); await b.tap('Doel'); await b.tap('Microfoons testen'); await b.tap('Microfoons testen'); await b.text('Knip met je vingers');
    await sleep(500); await target.ask('shot 0 0 0 0 2'); await b.until(`document.querySelectorAll('.mic.on').length === 1`); await b.picture('mics');
    await b.tap('Terug'); await b.text('Wifi van het doel'); await sleep(200); assert.equal((await state()).mode, 'stopped'); await b.tap('Terug'); await b.tap('Start');
  });
  await step('a card of your own', async () => {
    const set = async (key, text) => { await a.run(`document.querySelector('[data-key="${key}"]').focus()`); await a.send('Input.insertText', { text }); };
    await a.tap('Settings'); await a.tap('Card types'); await a.tap('Add a ring card'); await a.text('Number of targets'); await a.picture('card-new', true);
    assert.ok(await a.run(`document.querySelector('section').clientWidth > 340 && getComputedStyle(document.querySelector('section')).userSelect !== 'none'`), 'not in the style of a card');
    await a.tap('Save'); await a.text('Fill in the name');
    for (const [key, text] of Object.entries({ name: '17 x 17 <b>', width: '170', height: '170', outer_points: '6', outer: '47,5', inner_points: '10', inner: '50', black: '20' })) await set(key, text);
    await a.tap('Save'); await a.text('must get smaller');
    await a.run(`document.querySelector('[data-key="inner"]').select()`); await a.send('Input.insertText', { text: '6,5' });
    await a.run(`document.querySelector('details').open = true`); assert.equal(await a.run(`document.querySelector('[data-key="ring8"]').placeholder`), '27');
    assert.equal(await a.run(`document.querySelector('.warning:not([hidden])')?.innerText ?? ''`), '');
    await a.run(`(() => { const e = document.querySelector('[data-key="count"]'); e.value = '5'; e.dispatchEvent(new Event('change')); })()`); await a.text('Some rings lie outside');
    await a.run('scrollTo(0, 0)');
    const r = await a.run(`(() => { const b = document.querySelector('.example svg').getBoundingClientRect(); return { x: b.x, y: b.y, mm: b.width / 170 }; })()`);
    for (const [type, d] of [['mousePressed', 0], ['mouseMoved', 5], ['mouseMoved', 10], ['mouseReleased', 10]]) await a.send('Input.dispatchMouseEvent', { type, x: r.x + (42.5 + d) * r.mm, y: r.y + (42.5 + d) * r.mm, button: 'left', buttons: 1, clickCount: 1 });
    assert.equal(await a.run(`document.querySelector('[data-key="left"]').value`), '52.5');
    await a.run(`document.querySelector('[data-key="target4"]').click()`); await a.run(`document.querySelector('[data-key="top"]').focus()`); await a.send('Input.insertText', { text: '86' });
    await a.picture('card-five', true); await a.tap('Save'); await a.text('17 x 17 <b>');
    const own = async () => JSON.parse(await target.ask('cards')); let c = (await own())[0];
    assert.deepEqual([c.targets.length, c.targets[0].x, c.targets[0].y, c.targets[4].y, c.targets[0].rings.length, c.targets[0].rings[0]], [5, -32.5, 32.5, -1, 5, { points: 6, diameter: 47.5 }]);
    await a.run(`document.querySelector('[data-key="own-1"]').click()`); await a.picture('own-card'); await a.tap('Change'); assert.equal(await a.run(`document.querySelector('[data-key="outer"]').value`), '47.5');
    await a.run(`(() => { const e = document.querySelector('[data-key="name"]'); e.focus(); e.select(); })()`); await a.send('Input.insertText', { text: 'Five' }); await a.tap('Save'); await a.text('Five');
    c = (await own())[0]; assert.deepEqual([c.id, c.name.nl, c.targets[0].x], ['own-1', 'Five', -32.5]);
    const give = (text) => a.run(`(() => { const make = document.createElement.bind(document), d = new DataTransfer(); d.items.add(new File([${JSON.stringify(text)}], 'x.json'));
      HTMLInputElement.prototype.click = function () { if (this.type !== 'file') return HTMLElement.prototype.click.call(this); this.files = d.files; this.dispatchEvent(new Event('change')); }; })()`);
    await give('no card'); await a.tap('Read a card from a file'); await a.text('not a card the target can use');
    await give(JSON.stringify({ ...c, name: { en: 'From a friend', nl: 'Van een vriend' } })); await a.tap('Read a card from a file'); await a.text('From a friend');
    await a.run(`document.querySelector('[data-key="own-2"]').click()`); await a.tap('Remove'); await a.run(`document.querySelector('dialog .danger').click()`);
    await a.until(`!document.querySelector('[data-key="own-2"]')`); assert.equal((await own()).length, 1);
    await a.tap('Back'); await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.tap('Five'); await a.until(`document.querySelector('[data-key="change_card"]').innerText.includes('Five')`);
    await shot(-32, 33); await a.until(`document.querySelector('.score .last')?.innerText === '10'`); await a.picture('own-card-shot');
    await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.run(`document.querySelector('dialog [data-key="air-rifle-10m"]').click()`); await sleep(200);
  });
  await step('a card with figures, from a photo', async () => {
    const set = async (key, text) => { await a.run(`(() => { const e = document.querySelector('[data-key="${key}"]'); e.focus(); e.select(); })()`); await a.send('Input.insertText', { text }); await a.run('document.activeElement.blur()'); };
    const own = async () => JSON.parse(await target.ask('cards'));
    // a photo of 700 x 800: paper of 140 mm from 70, 90 to 630, 650 on a dark table, with two red figures and shadow to the right
    await a.run(`(async () => { const c = document.createElement('canvas'); c.width = 700; c.height = 800; const g = c.getContext('2d');
      g.fillStyle = '#3a2d22'; g.fillRect(0, 0, 700, 800); g.fillStyle = '#f6f1e6'; g.fillRect(70, 90, 560, 560);
      const shape = (l) => { g.beginPath(); l.forEach(([x, y], i) => g[i ? 'lineTo' : 'moveTo'](70 + 4 * x, 90 + 4 * y)); g.closePath(); g.fillStyle = '#d8402c'; g.fill(); };
      shape([[20, 20], [60, 20], [60, 30], [30, 30], [30, 60], [20, 60]]); g.beginPath(); g.arc(70 + 4 * 95, 90 + 4 * 90, 60, 0, 7); g.fill();
      g.fillStyle = '#111'; g.font = '20px sans-serif'; g.fillText('5', 445, 455); const l = g.createLinearGradient(0, 0, 700, 0); l.addColorStop(0, 'rgb(0 0 0 / 0)'); l.addColorStop(1, 'rgb(0 0 0 / 0.4)'); g.fillStyle = l; g.fillRect(0, 0, 700, 800);
      const file = new File([await new Promise((r) => c.toBlob(r, 'image/jpeg', 0.9))], 'card.jpg');
      HTMLInputElement.prototype.click = function () { if (this.type !== 'file') return HTMLElement.prototype.click.call(this); const d = new DataTransfer(); d.items.add(window.nextFile ?? file); this.files = d.files; this.dispatchEvent(new Event('change')); }; })()`);
    const mouse = async (points) => { for (const [i, [x, y]] of points.entries()) await a.send('Input.dispatchMouseEvent', { type: i === 0 ? 'mousePressed' : 'mouseMoved', x, y, button: 'left', buttons: 1, clickCount: 1 });
      const [x, y] = points.at(-1); await a.send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }); };
    const box = (find) => a.run(`(() => { const e = document.querySelector('${find}'); e.scrollIntoView({ block: 'center' }); const b = e.getBoundingClientRect(); return { x: b.x, y: b.y, w: b.width, h: b.height }; })()`);
    const corners = async () => { const b = await box('.photo svg'), at = (x, y) => [b.x + (x / 700) * b.w, b.y + (y / 800) * b.h];
      for (const [from, to] of [[[70, 80], [70, 90]], [[630, 80], [630, 90]], [[630, 720], [630, 650]], [[70, 720], [70, 650]]]) await mouse([at(...from), at(...to)]); };
    const tap = async (x, y) => { const b = await box('.example svg'); await mouse([[b.x + (x / 140) * b.w, b.y + (y / 140) * b.h]]); await sleep(250); };

    await a.tap('Settings'); await a.tap('Card types'); await a.tap('Add a card with figures'); await a.text('Choose a photo first');
    await a.tap('Choose or take a photo'); await a.text('Put the four circles'); await a.tap('Corners are right'); await a.text('Fill in the size of the paper first'); await a.tap('Back'); await a.tap('Add a card with figures'); await set('width', '140'); await set('height', '140'); await set('name', 'Planes');
    const next = (name, bytes) => a.run(`window.nextFile = ${name ? `new File([Uint8Array.from(atob('${Buffer.from(bytes).toString('base64')}'), (c) => c.charCodeAt(0))], '${name}')` : 'null'}`);
    await next('IMG_1.jpg', '\0\0\0\x24ftypheic0000'); await a.tap('Choose or take a photo'); await a.text('This is a HEIC photo'); await a.picture('photo-heic');
    await next('cloud.jpg', ''); await a.tap('Choose or take a photo'); await a.text('still in the cloud'); await next();
    await a.tap('Choose or take a photo'); await a.text('Put the four circles'); await corners();
    { const p = await box('.photo svg'), at = { x: p.x + 0.1 * p.w, y: p.y + (90 / 800) * p.h, button: 'left', clickCount: 1 }; await a.send('Input.dispatchMouseEvent', { type: 'mousePressed', ...at }); await a.picture('photo-corners', true); await a.send('Input.dispatchMouseEvent', { type: 'mouseReleased', ...at }); }
    await a.tap('Corners are right'); await a.text('Tap a figure');
    await a.run(`(() => { const d = new DataTransfer(); d.items.add(new File(['x'], 'notes.txt')); document.querySelector('.photo-step').dispatchEvent(new DragEvent('drop', { dataTransfer: d, bubbles: true, cancelable: true })); })()`); await a.text('This browser cannot open this photo'); await a.until(`!!document.querySelector('.example image')`);        // dragged, and refused: the good one stays
    await tap(120, 20); await a.text('No figure found here'); await tap(25, 25); await tap(95, 90); await tap(40, 25);
    assert.equal(await a.run(`document.querySelectorAll('.example polygon').length`), 2, 'a figure that is there already is chosen, not found again');
    await a.tap('Save'); await a.text('Give every figure its points'); await set('points0', '7'); await set('points1', '5'); await a.picture('figures', true);
    await a.tap('Back'); await a.tap('Add a card with figures'); await a.until(`document.querySelectorAll('.example polygon').length === 2`);                // not lost
    await tap(25, 25); await a.tap('Adjust the outline of figure 1'); await a.picture('figure-adjust', true);
    const n = await a.run(`document.querySelectorAll('.example circle').length`), b = await box('.example svg'), c0 = await a.run(`(() => { const b = document.querySelector('.example circle').getBoundingClientRect(); return [b.x + b.width / 2, b.y + b.height / 2]; })()`);
    await mouse([c0, [c0[0] + b.w / 20, c0[1]]]); await a.tap('Add a point'); assert.equal(await a.run(`document.querySelectorAll('.example circle').length`), n + 1); await a.tap('Remove this point'); await a.tap('Outline is right');
    await a.tap('Save'); await a.text('Saved'); await a.text('Planes');
    let c = (await own()).at(-1); assert.deepEqual(c.targets.map((x) => x.points), [7, 5]);
    assert.ok(Math.abs(c.targets[1].x - 25) < 0.6 && Math.abs(c.targets[1].y + 20) < 0.6 && Math.abs(Math.max(...c.targets[1].outline) - 15) < 0.6, JSON.stringify(c.targets[1]));
    await a.run(`document.querySelector('[data-key="${c.id}"]').click()`); await a.tap('Change'); await a.text('Tap a figure'); await a.until(`!!document.querySelector('.example image')`, 'its own photo'); await a.picture('figures-again', true); await set('points1', '6'); await a.tap('Save'); await a.text('Saved');
    c = (await own()).at(-1); assert.deepEqual(c.targets.map((x) => x.points), [7, 6]);
    const size = (await target.ask(`photo ${c.photo}`)).length / 2; assert.ok(c.photo > 0 && size > 2000 && size < 60000, `photo ${c.photo} of ${size} bytes`);
    await a.until(`!!document.querySelector('[data-key="${c.id}"] image')`, 'the photo in the list'); await a.run('scrollTo(0, 0)'); await a.picture('cards-photo', true);
    // away as a file and back again: the photo goes along
    await a.run(`(() => { const make = URL.createObjectURL; URL.createObjectURL = (b) => { if (b.type === 'application/json') b.text().then((x) => { window.saved = x; }); return make.call(URL, b); }; })()`);
    await a.run(`document.querySelector('[data-key="${c.id}"]').getAttribute('aria-expanded') === 'true' || document.querySelector('[data-key="${c.id}"]').click()`); await a.tap('Save as a file'); await a.until('!!window.saved');
    const text = await a.run('window.saved'); assert.match(JSON.parse(text).photo, /^data:image\/jpeg;base64,/); assert.equal(JSON.parse(text).id, undefined);
    await next('friend.json', text.replaceAll('Planes', 'Friend')); await a.tap('Read a card from a file'); await a.text('Friend'); await next();
    const f = (await own()).at(-1); assert.ok(f.photo > c.photo && f.name.en === 'Friend' && f.targets.length === 2);
    // the same photo under a ring card
    await a.tap('Add a ring card'); await a.run(`document.querySelector('details').open = true`); await set('width', '140'); await set('height', '140'); await a.tap('Choose or take a photo'); await a.text('Put the four circles'); await corners(); await a.tap('Corners are right');
    await a.until(`!!document.querySelector('.example image')`); await a.picture('ring-photo', true); await a.tap('Back');
    await a.tap('Back'); await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.tap('Planes'); await a.until(`document.querySelector('[data-key="change_card"]').innerText.includes('Planes')`);
    await shot(25, -20); await a.until(`document.querySelector('.score .last')?.innerText === '6'`); assert.ok((await a.run(`document.querySelector('.score').innerText`)).match(/\n6\s*2 shots/), 'the shot in the hollow of the L counts for nothing'); await a.until(`!!document.querySelector('svg.card image')`, 'the photo while shooting'); await a.picture('figures-shot'); await a.tap('Anna carries on');
    // an old card and the picture of it that goes to the phone have the photo too
    await a.tap('New card'); await a.until(`!!document.querySelector('dialog')`); await a.run(`[...document.querySelectorAll('dialog button')].find((b) => b.innerText.includes('Planes') || b.classList.contains('main')).click()`);
    await a.tap('History'); await a.until(`!!document.querySelector('.cards button')`); await a.run(`document.querySelector('.cards button').click()`); await a.until(`!!document.querySelector('dialog svg.card image')`, 'the photo with an old card');
    await a.tap('Save to phone'); await a.until(`document.querySelector('dialog img')?.naturalWidth === 1080`);
    const colour = await a.run(`(() => { const c = document.createElement('canvas'); c.width = 1080; c.height = 1280; const g = c.getContext('2d'); g.drawImage(document.querySelector('dialog img'), 0, 0); return [...g.getImageData(25 / 140 * 1080, 25 / 140 * 1080, 1, 1).data]; })()`);
    assert.ok(colour[0] > 150 && colour[1] < 110, `red of the photo, not ${colour}`); await a.picture('old-card-photo'); await a.tap('Close'); await a.tap('Back');
    await a.run(`document.querySelector('[data-key="change_card"]').click()`); await a.run(`document.querySelector('dialog [data-key="air-rifle-10m"]').click()`); await sleep(200);
  });
  await step('new session', async () => {
    await b.tap('Stop'); await b.tap('Nieuwe sessie'); await b.text('Wie schiet er?'); await b.picture('session', true);
    await b.tap('Schutter toevoegen'); await b.type('shooter_name', 'Kim'); await b.tap('Opslaan'); await b.until(`!!document.querySelector('[data-key="joins3"]')?.checked`);
    await b.run(`document.querySelector('[data-key="with3"]').click()`); await b.tap('HW 100 <b>'); await b.run(`document.querySelector('[data-key="at3"]').click()`);
    await b.run(`document.querySelector('dialog [data-key="rings-12-140"]').click()`); await b.run(`document.querySelector('[data-key="joins2"]').click()`);
    await b.run(`document.querySelector('[data-key="temperature"]').focus()`); await b.send('Input.insertText', { text: '7,5' });
    await target.ask('act {"do":"set","X_OFFSET":1}'); await sleep(700);                            // something else changes in the meantime
    await b.picture('session-3', true); await b.tap('Begin'); await b.text('Hang de kaart van Anna op'); await b.picture('session-begun');
    const s = await state(); assert.deepEqual(s.shooters.map((x) => [x.away, x.card.shots.length]), [[false, 0], [true, 0], [false, 0]]);
    assert.deepEqual([s.settings.TEMPERATURE, s.shooters[2].weapon, s.shooters[2].card.id, s.mode, s.active], [7.5, 2, 'rings-12-140', 'stopped', 1]);
    assert.equal(await b.run(`document.querySelectorAll('.people button').length`), 2);
    await b.tap('Kim: 0 punten'); await b.until(`document.querySelector('[data-key="change_weapon"]').innerText.includes('HW 100 <b>') && document.querySelector('[data-key="change_card"]').innerText.includes('12 ringen')`);
    await b.tap('Anna: 0 punten'); await b.until(`document.querySelector('[data-key="change_card"]').innerText.includes('Luchtgeweer')`);
    await target.ask('act {"do":"set","X_OFFSET":0}');
  });
  await step('a full card says so', async () => {
    await target.ask('act {"do":"magazine","size":0}'); await target.ask('act {"do":"start"}');
    for (let i = 0; i < 101; i++) await shot(1, 1);
    await b.text('Deze kaart is vol'); await b.picture('full'); assert.equal(await b.run(`document.querySelectorAll('.bar button').length`), 1);
    await b.tap('Nieuwe kaart'); await b.tap('Bewaren en starten'); await b.text('Nog geen schoten');
  });
  await step('dark, and asleep in between', async () => {
    const c = await phone(320, 568, 'nl', true); await shot(10, 10); await shot(2, 4); await c.text('Laatste schot'); await c.picture('shoot'); await c.tap('Instellingen'); await c.picture('settings'); await c.tap('Wapens'); await c.picture('settings-weapons'); await c.tap('Kaartsoorten'); await c.picture('settings-cards');
    assert.ok(await c.run(`(() => { const x = document.querySelector('.tabs'); return x.scrollWidth <= x.clientWidth; })()`), 'every tab in sight on a small phone');
    await c.tap('Kaartsoorten'); await c.tap('Ringkaart toevoegen'); await c.text('Aantal doelen'); await c.run(`document.querySelector('details').open = true`); await c.picture('card-new', true); await c.tap('Terug');
    await c.tap('Kaart met figuren toevoegen'); await c.text('Kies eerst een foto'); await c.picture('figures-new', true); await c.tap('Terug');
  });
  await step('connection lost and back', async () => {
    target.stop(); await sleep(3800); await a.text('No connection'); await a.picture('lost');
  });
  problems.splice(0, problems.length, ...problems.filter((x) => !/ERR_CONNECTION|Failed to load|ERR_EMPTY|ERR_SOCKET/.test(x)));
  assert.deepEqual(problems, []);
  console.log('PAGE OK, pictures in tests/out/page');
} catch (e) {
  console.log('PAGE FAILED:', e.message, problems);
  process.exitCode = 1;
} finally {
  chrome.kill();
  target.stop();
}
setTimeout(() => process.exit(), 200);
