// Pictures of the real phone page (Software/ESP32/target), with simulated shots, for scenes 1, 11 and 12.
//   node phone.mjs <copy of Software/ESP32/target> [scene ...]     (a copy, because the fake target builds in its own folder)
import { chromium } from 'playwright-core'; import { globSync, writeFileSync } from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { pathToFileURL } from 'node:url';
const { startFake } = await import(pathToFileURL(path.join(process.argv[2], 'tests/fake_target.mjs'))), OUT = path.join(import.meta.dirname, 'assets/phone'), taps = {};
const browser = await chromium.launch({ executablePath: globSync(path.join(os.homedir(), 'Library/Caches/ms-playwright/chromium-1234/*/*.app/Contents/MacOS/*'))[0], args: ['--headless=new'] });
const wait = ms => new Promise(r => setTimeout(r, ms)); let port = 8831;
const want = process.argv.slice(3);
async function session(nr, fn) { if (want.length && !want.includes(nr)) return; const p = port++, target = startFake(p); await wait(300);
  const open = async (width, height, lang = 'en') => { const c = await browser.newContext({ viewport: { width, height }, deviceScaleFactor: 2, hasTouch: true, locale: 'en-GB' }); await c.addInitScript(l => { localStorage.language = l; }, lang); const g = await c.newPage(); await g.goto(`http://localhost:${p}/`); await g.waitForSelector('.bar button'); await wait(300);
    g.shoot = async n => { await wait(350); await g.evaluate(() => document.activeElement?.blur()); await g.screenshot({ path: path.join(OUT, n + '.png') }); };
    g.press = async (n, sel) => { const e = typeof sel === 'string' ? g.locator(sel).first() : sel; const b = await e.boundingBox(); taps[n] = [b.x + b.width / 2, b.y + b.height / 2]; await e.click(); await wait(300); }; return g; };
  const shot = async (x, y, o = 1) => { await target.ask(`shot ${o} 0 ${x} ${y} 15`); await wait(600); }; const act = o => target.ask('act ' + JSON.stringify(o));
  try { await fn({ open, shot, act, ask: target.ask }); } finally { target.stop(); } }
const PW = 390, PH = 800;
// Scene 1: one shooter, two shots
await session('1', async ({ open, shot }) => { const a = await open(PW, PH); await shot(8.1, 10.9); await a.shoot('s1_1'); await shot(-5.1, 4.1); await a.shoot('s1_2'); });
// Scene 11: a phone and a tablet on the same target
await session('11', async ({ open, shot }) => { const a = await open(PW, PH), b = await open(1080, 760); let i = 0; for (const [x, y] of [[-13.8, -3.6], [8.1, 10.9], [-5.1, 4.1], [-9.2, -13.4], [3.2, -6.5], [-21, 14.4]]) { await shot(x, y); i++; await a.shoot('s11_p' + i); await b.shoot('s11_t' + i); } });
// Scene 12: the whole tour
await session('12', async ({ open, shot, act }) => {
  const a = await open(PW, PH); const st = async () => JSON.parse(await (await a.request.get(new URL('/api/state?rev=0', a.url()).href)).text());
  await a.press('settings', a.getByRole('button', { name: 'Settings' })); const n1 = a.locator('[data-key="name1"]'); await n1.fill('Anna'); await n1.blur(); await wait(300); const nw = a.locator('[data-key="new"]'); await nw.fill('Ben'); await nw.press('Enter'); await wait(500); await a.getByRole('button', { name: 'Back' }).click(); await wait(300);
  if ((await st()).mode !== 'ready') await a.getByRole('button', { name: 'Start' }).click();
  await a.shoot('s12_00'); let i = 1; for (const [x, y] of [[-13.8, -3.6], [8.1, 10.9], [-5.1, 4.1]]) { await shot(x, y); await a.shoot('s12_0' + i++); }
  await shot(16.5, -19.5, 3); await a.shoot('s12_04'); await a.press('uncertain', '[data-key="shot4"]'); await a.shoot('s12_05'); await a.press('count', a.getByRole('button', { name: 'Count this shot' })); await a.shoot('s12_06');
  await a.press('ben', '[data-key="who2"]'); await a.shoot('s12_07'); await a.press('start', a.getByRole('button', { name: 'Start' })); await a.shoot('s12_08'); await act({ do: 'magazine', size: 3 });
  for (const [x, y] of [[4, -8], [-7.5, 9], [2.1, 1.2]]) await shot(x, y); await a.shoot('s12_09');
  await a.press('anna', a.getByRole('button', { name: 'Anna shoots' })); await wait(300); const go = a.getByRole('button', { name: 'Continue this card' }); if (await go.count()) await go.click(); await wait(300);
  await a.getByRole('button', { name: 'New card' }).click(); await wait(300); await a.getByRole('button', { name: 'Save and start' }).click(); await wait(500);
  await a.waitForTimeout(3500); await a.press('history', a.getByRole('button', { name: 'History' })); await a.shoot('s12_10'); await a.press('oldcard', '.cards button'); await a.shoot('s12_11'); await a.press('save', a.getByText('Save to phone')); await wait(600); await a.shoot('s12_12');
  const src = await a.evaluate(() => document.querySelector('dialog img')?.src); if (src?.startsWith('data:')) writeFileSync(path.join(OUT, 's12_saved.png'), Buffer.from(src.split(',')[1], 'base64'));
  const e = await open(PW, PH, 'en'), d = await open(PW, PH, 'nl'); await shot(-3, 6); await shot(7, -2); await e.shoot('s12_en'); await d.shoot('s12_nl'); });
if (taps.ben) writeFileSync(path.join(OUT, 'taps.json'), JSON.stringify(taps)); console.log(JSON.stringify(taps)); await browser.close(); process.exit(0);
