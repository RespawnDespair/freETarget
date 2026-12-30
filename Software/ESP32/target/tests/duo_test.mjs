#!/usr/bin/env node
// Two targets on one page, against the real logic: two of fake_target.mjs that talk to each other. Needs Chrome.
import assert from 'node:assert/strict';
import { chrome, phone, problems, sleep } from './browser.mjs';
import { startFake } from './fake_target.mjs';

const ONE = '127.0.0.1:8793', TWO = '127.0.0.1:8794';
const one = startFake(8793), two = startFake(8794, '', { leader: ONE });
const tell = async (target, what, more = {}) => JSON.parse(await target.ask(`act ${JSON.stringify({ do: what, ...more })}`));
const shot = async (target, x, y, outcome = 1) => JSON.parse(await target.ask(`shot ${outcome} ${outcome === 4 ? 1 : 0} ${x} ${y} 15`)).ok;
const state = async (target) => JSON.parse(await target.ask('state 0'));
const step = async (name, fn) => { await fn(); console.log('ok  ', name); };
const pane = (n) => `document.querySelectorAll('.pane')[${n}]`, strip = (n, colour, text) => `${pane(n)}?.querySelector('.strip').className === 'strip ${colour}' && ${pane(n)}.querySelector('.strip').innerText.includes(${JSON.stringify(text)})`;

try {
  await tell(one, 'set', { NAME_TEXT: 'ONE' }); await tell(one, 'shooter_rename', { shooter: 1, name: 'Jelle' }); await tell(two, 'shooter_rename', { shooter: 1, name: 'Jolanda' });
  const a = await phone(ONE, 1180, 820, 'nl');                  // a tablet
  await a.text('Klaar'); assert.equal(await a.run(`document.querySelectorAll('.pane').length`), 0);

  await step('link from the page of the second target', async () => {
    const b = await phone(TWO, 375, 667, 'en');
    await b.tap('Settings'); await b.tap('Target'); await b.run(`document.querySelector('details').open = true; document.querySelector('details').scrollIntoView()`); await b.picture('link');
    const type = async (key, text) => { await b.run(`(() => { const e = document.querySelector('[data-key="${key}"]'); e.focus(); e.select(); })()`); await b.send('Input.insertText', { text }); };
    await type('second', 'ONE'); await type('leader', 'ONE'); await b.run(`document.activeElement.blur()`);
    await b.run(`document.querySelector('details form').requestSubmit()`); await b.text('joins “FET-ONE”'); await b.run(`document.querySelector('dialog .danger').click()`); await b.text('different names');
    await type('second', 'TWO'); await b.run(`document.activeElement.blur()`); await sleep(200);
    await b.run(`document.querySelector('details form').requestSubmit()`); await b.run(`document.querySelector('dialog .danger').click()`);
    await b.text('This target follows ONE'); await b.picture('linked-second'); await b.tap('Back'); await b.text('Not your turn'); await b.picture('second-alone');
  });
  await step('both cards on the tablet, one listens', async () => {
    await a.until(strip(0, 'white', 'Schiet maar')); await a.until(strip(1, 'red', 'Wacht op Jelle')); await a.text('Beurt van Jelle'); await a.picture('duo');
    assert.equal(await shot(two, 1, 1), false);
    assert.equal(await shot(one, 3, 4), true); await a.until(strip(0, 'green', 'Geteld')); await a.picture('duo-counted');
    await a.until(strip(1, 'white', 'Schiet maar')); await a.until(strip(0, 'red', 'Wacht op Jolanda')); await a.text('Beurt van Jolanda');
    assert.equal(await shot(one, 1, 1), false); assert.equal(await shot(two, -12, 5), true);
    await a.until(`${pane(1)}.querySelectorAll('.shots li').length === 1 && ${pane(0)}.querySelectorAll('.shots li').length === 1`);
    await a.until(strip(0, 'white', 'Schiet maar'));
  });
  await step('a door is not a shot: give the turn back', async () => {
    await shot(one, 0, 0, 4); await a.until(strip(0, 'red', 'Gehoord, geen plek')); await a.until(strip(1, 'white', 'Schiet maar'));
    await a.until(`!!${pane(0)}.querySelector('.strip button')`);        // each half of the page has its own news
    await a.run(`${pane(0)}.querySelector('.strip button').click()`); await a.until(strip(0, 'white', 'Schiet maar')); await a.until(strip(1, 'red', 'Wacht op Jelle'));
  });
  await step('shooting at the same time', async () => {
    const count = async (target) => (await state(target)).shooters[0].card.shots.filter((x) => !x.removed).length, before = [await count(one), await count(two)];
    await a.tap('Instellingen'); await a.tap('Doel'); await a.tap('ONE'); await a.tap('Tegelijk'); await a.text('Beide doelen luisteren'); await sleep(2600); await a.run(`document.querySelector('[data-key="together"]').scrollIntoView({ block: 'center' })`); await a.picture('together-settings'); await a.tap('Terug');
    await a.until(strip(0, 'white', 'Schiet maar')); await a.until(strip(1, 'white', 'Schiet maar')); await a.text('Schiet maar, allebei'); await a.picture('together');
    assert.equal(await a.run(`document.querySelectorAll('.strip button').length`), 0);
    assert.equal(await shot(two, 8, -20), true); assert.equal(await shot(one, 0, 0, 4), false);                    // the first target hears it too
    await a.until(strip(1, 'green', 'Geteld')); await a.until(strip(0, 'white', 'Schiet maar')); await a.picture('together-counted'); await sleep(3600);
    assert.deepEqual([await count(one), await count(two)], [before[0], before[1] + 1]);
    assert.equal(await shot(one, 0, 0, 4), false); await sleep(3600); assert.deepEqual([await count(one), await count(two)], [before[0] + 1, before[1] + 1]);   // my own miss
    assert.equal(await shot(one, 5, 5), true); assert.equal(await shot(two, 6, 6), true);                        // a bang
    await a.until(`[0, 1].every((i) => document.querySelectorAll('.pane')[i].querySelector('.shots li').innerText.includes('telt niet'))`); await a.run(`${pane(0)}.querySelector('.shots button').click()`); await a.text('op hetzelfde moment'); await a.picture('together-bang');
    await a.tap('Dit schot meetellen'); await a.until(`!${pane(0)}.querySelector('.shots li').innerText.includes('telt niet')`);
    await tell(two, 'stop'); await a.until(strip(1, 'red', 'Gestopt')); await a.text('TWO: Gestopt'); assert.equal(await shot(one, 9, 9), true); await tell(two, 'start');
    await a.until(strip(1, 'white', 'Schiet maar')); await tell(one, 'set', { TOGETHER: false }); await a.until(strip(1, 'red', 'Wacht op Jelle')); await a.until(strip(0, 'white', 'Schiet maar')); await a.text('Beurt van Jelle');
  });
  await step('stop and start both', async () => {
    await a.tap('Stop allebei'); await a.text('Allebei gestopt'); await a.text('betekent niet veilig'); await a.picture('duo-stopped');
    assert.deepEqual([(await state(one)).mode, (await state(two)).mode], ['stopped', 'stopped']);
    await a.tap('Start allebei'); await a.until(strip(0, 'white', 'Schiet maar'));
    assert.deepEqual([(await state(one)).mode, (await state(two)).mode], ['ready', 'ready']);
  });
  await step('the buttons of a card work on its own target', async () => {
    await a.run(`${pane(1)}.querySelector('[data-key="change_card"]').click()`); await a.run(`document.querySelector('dialog [data-key="air-rifle-10m"]').click()`);
    await a.until(`${pane(1)}.querySelector('[data-key="change_card"]').innerText.includes('Luchtgeweer')`);
    assert.deepEqual([(await state(one)).shooters[0].card.id, (await state(two)).shooters[0].card.id], ['rings-12-140', 'air-rifle-10m']);
    await a.run(`${pane(1)}.querySelector('[data-key="shot1"]').click()`); await a.tap('Dit schot verwijderen'); await sleep(200);
    assert.deepEqual([(await state(one)).shooters[0].card.shots[0].removed, (await state(two)).shooters[0].card.shots[0].removed], [false, true]);
  });
  await step('settings and history of either', async () => {
    await a.tap('Instellingen'); await a.tap('Schutters'); await a.text('Schutter toevoegen'); await a.tap('TWO'); await a.until(`document.querySelector('[data-key="name1"]').value === 'Jolanda'`); await a.picture('duo-settings');
    await a.tap('Doel'); await a.text('Dit doel volgt ONE'); await a.tap('ONE'); await a.text('Gekoppeld met TWO'); await a.type('TURN_SHOTS', '2'); assert.equal((await state(one)).settings.TURN_SHOTS, 2); await a.type('TURN_SHOTS', '1');
    await a.tap('Terug'); await a.run(`[...${pane(1)}.querySelectorAll('button')].find((b) => b.innerText === 'Nieuwe kaart').click()`); await tell(two, 'remove', { shooter: 1, n: 1, on: false }); await a.tap('Annuleren');
    await tell(two, 'new_card', { card: 'rings-12-140' }); await a.tap('Kaarten'); await a.text('Nog geen oude kaarten'); await a.tap('TWO'); await a.text('Jolanda'); await a.picture('duo-history'); await a.tap('Terug');
  });
  await step('a photo of a card of the second target', async () => {
    const jpeg = await a.run(`(async () => { const c = Object.assign(document.createElement('canvas'), { width: 60, height: 60 }), x = c.getContext('2d'); x.fillStyle = '#cc2200'; x.fillRect(0, 0, 60, 60); const b = new Uint8Array(await (await new Promise((r) => c.toBlob(r, 'image/jpeg'))).arrayBuffer()); return [...b].map((v) => v.toString(16).padStart(2, '0')).join(''); })()`);
    const { id } = JSON.parse(await two.ask(`photo_add ${jpeg}`)), figure = { x: 0, y: 0, points: 5, outline: [-20, -20, 20, -20, 0, 20] };
    assert.equal((await tell(two, 'card_add', { card: { format: 1, name: { en: 'Red', nl: 'Rood' }, width: 140, height: 140, photo: id, targets: [figure] } })).ok, true);
    await tell(two, 'change_card', { card: 'own-1' }); await a.until(`!!${pane(1)}.querySelector('svg.card image')`); await a.picture('duo-photo');
  });
  await step('upright, and on a phone', async () => {
    const c = await phone(ONE, 820, 1180, 'en', true); await c.text('Turn of'); await sleep(300); await c.picture('duo');
    const d = await phone(ONE, 320, 568, 'nl'); await d.text('Beurt van'); await sleep(300); await d.picture('duo');
    const seen = () => d.run(`[...document.querySelectorAll('.pane')].map((p) => p.offsetParent !== null)`);
    assert.deepEqual(await seen(), [true, false]); await d.run(`document.querySelector('[data-key="pane1"]').click()`); assert.deepEqual(await seen(), [false, true]); await d.picture('duo-other');
  });
  await step('the second target out of reach, and back', async () => {
    await a.run(`(() => { const b = ${pane(1)}.querySelector('.strip button'); b?.click(); })()`); await a.until(strip(1, 'white', 'Schiet maar'));
    two.network(false); await sleep(3400); assert.equal(await shot(two, 1, 1), false); await a.until(strip(1, 'red', 'Geen verbinding')); await sleep(2200); await a.text('TWO: Geen verbinding'); assert.equal(await a.run(`document.body.dataset.mode`), 'waiting'); await a.picture('duo-lost');
    await a.run(`${pane(0)}.querySelector('.strip button').click()`); await a.until(strip(0, 'white', 'Schiet maar')); assert.equal(await shot(one, 2, 2), true); await a.until(strip(0, 'green', 'Geteld')); await a.until(strip(0, 'white', 'Schiet maar'));
    two.network(true); await a.until(strip(1, 'red', 'Wacht op Jelle'));
  });
  await step('unlink', async () => {
    await a.tap('Instellingen'); await a.tap('Doel'); await a.tap('ONE'); await a.text('Gekoppeld met TWO');
    two.network(false); await sleep(5600); await a.until(`!document.body.innerText.includes('Gekoppeld met TWO')`); await a.tap('Ontkoppelen'); await a.picture('unlink');     // asked while the other is away,
    two.network(true); await a.text('Gekoppeld met TWO'); await a.run(`document.querySelector('dialog .danger').click()`);                                               // answered when it is back
    await a.text('Laat dit doel een ander volgen'); await a.tap('Terug'); await a.text('Klaar'); assert.equal(await a.run(`document.querySelectorAll('.pane').length`), 0);
    await sleep(2600); assert.deepEqual([(await state(one)).link, (await state(two)).link], [null, null]); assert.equal(await shot(two, 1, 1), true); assert.equal(await shot(one, 1, 1), true);
  });
  assert.deepEqual(problems.filter((x) => !/ERR_CONNECTION|Failed to load|ERR_EMPTY|ERR_SOCKET|CORS policy/.test(x)), []);
  console.log('DUO OK, pictures in tests/out/page');
} catch (e) {
  console.log('DUO FAILED:', e.stack, problems);
  process.exitCode = 1;
} finally {
  chrome.kill();
  one.stop(); two.stop();
}
setTimeout(() => process.exit(), 200);
