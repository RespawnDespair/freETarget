// Chrome for the page tests: opens the page, taps, types and takes pictures. Needs Chrome (or set CHROME).
import { spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

export const OUT = fileURLToPath(new URL('./out/page', import.meta.url));
const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
mkdirSync(OUT, { recursive: true });
export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

export const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=0', '--no-first-run', '--hide-scrollbars', `--user-data-dir=${mkdtempSync(join(tmpdir(), 'page-test-'))}`, 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const endpoint = await new Promise((done) => { let all = ''; chrome.stderr.on('data', (d) => { all += d; const m = all.match(/ws:\/\/\S+/); if (m) done(m[0]); }); });
const devtools = `http://${new URL(endpoint).host}`;

export const problems = [];
// Opens the page at that address on a screen of this size.
export async function phone(address, width, height, lang, dark = false) {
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
  await send('Page.navigate', { url: `http://${address}/` });
  return p;
}
