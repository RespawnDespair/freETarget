#!/usr/bin/env node
// The target without a board: the real C++ logic behind a small web server, and the page straight from web/.
//   node tests/fake_target.mjs [port] [folder to keep everything in]       with MIC=KY-037 in front: as if built for those
// A second one that follows the first: node tests/fake_target.mjs 8081 '' 127.0.0.1:8080 ONE [its own address, 127.0.0.1:8081]
// Add a shot: /fake/shot?x=10&y=-5   (outcome=2 corrected, 3 uncertain, 4 none; reason=1..4; heard=bits N E S W)
import { execFileSync, spawn } from 'node:child_process';
import { mkdirSync, mkdtempSync, readdirSync, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join, normalize } from 'node:path';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('..', import.meta.url)), web = join(root, 'web');
const TYPES = { html: 'text/html; charset=utf-8', js: 'text/javascript', css: 'text/css', json: 'application/json' };

// leader: the address of the target to follow once LINK_TO is set.
export function startFake(port = 8080, folder = '', { leader = '127.0.0.1:8080', address = `127.0.0.1:${port}`, mic = process.env.MIC ?? 'INMP441' } = {}) {
  folder ||= mkdtempSync(join(tmpdir(), 'fake-target-'));
  const program = join(root, `tests/out/fake_target_${port}`);
  mkdirSync(join(root, 'tests/out'), { recursive: true });
  const core = readdirSync(join(root, 'src/core')).filter((f) => f.endsWith('.cpp')).map((f) => join(root, 'src/core', f));
  execFileSync('clang++', ['-std=c++17', '-O1', `-I${root}/src`, join(root, 'tests/fake_target.cpp'), ...core, '-o', program]);
  const cards = JSON.parse(readFileSync(join(web, 'cards/index.json'))).flatMap((id) => [id, JSON.stringify(JSON.parse(readFileSync(join(web, `cards/${id}.json`))))]);
  let target, waiting;
  function start() {
    const answers = [];
    target = spawn(program, [folder, ...cards], { stdio: ['pipe', 'pipe', 'inherit'], env: { ...process.env, MIC: mic } });
    waiting = answers;
    target.stdin.on('error', () => {});                       // stopped while a question was on its way
    createInterface({ input: target.stdout }).on('line', (line) => answers.shift()(line));
  }
  start();
  const ask = (line) => new Promise((done) => { waiting.push(done); target.stdin.write(`${line.replaceAll('\n', ' ')}\n`); });

  // What link_task.cpp and net.cpp do on the board.
  let online = true, busy = false, restartAt = 0;
  const talk = setInterval(async () => {
    if (busy) return;
    busy = true;
    if (await ask('restart')) restartAt = Date.now() + 2000;      // as app.cpp: the page has its answer first, and the leader hears that it leaves
    if (restartAt && Date.now() > restartAt) { restartAt = 0; target.stdin.end(); start(); }
    const report = await ask(`report ${address}`), sent = report.split(' ')[0];
    if (report && online) {
      try {
        const r = await fetch(`http://${leader}/api/link`, { method: 'POST', body: report.slice(sent.length + 1), signal: AbortSignal.timeout(1500) });
        const answer = await r.text();
        if (r.status === 200) await ask(`answer ${leader} ${sent} ${answer}`);
      } catch { /* the leader is away */ }
    }
    busy = false;
  }, 250);

  const server = createServer(async (req, res) => {
    const url = new URL(req.url, 'http://x'), q = (k, d) => url.searchParams.get(k) ?? d;
    if (!online) { req.socket.destroy(); return; }
    const origin = req.headers.origin, allowed = origin && url.pathname.startsWith('/api/') && (await ask(`allows ${origin}`));
    const send = (status, body, type = TYPES.json) => { res.writeHead(status, { 'Content-Type': type, 'Cache-Control': 'no-store', ...(allowed && { 'Access-Control-Allow-Origin': origin }) }); res.end(body); };
    if (url.pathname === '/api/state') { const s = await ask(`state ${q('rev', 0)}`); return s ? send(200, s) : send(204); }
    if (url.pathname === '/api/action') {
      let body = '';
      for await (const part of req) body += part;
      const answer = await ask(`act ${body}`);
      return send(JSON.parse(answer).ok ? 200 : 400, answer);
    }
    if (url.pathname === '/api/link') {
      let body = '';
      for await (const part of req) body += part;
      const answer = await ask(`linked ${body}`);
      return send(JSON.parse(answer).ok ? 200 : 400, answer);
    }
    if (url.pathname === '/api/history') return send(200, await ask(`history ${q('before', 0)} ${q('limit', 20)}`));
    if (url.pathname === '/api/cards') return send(200, await ask('cards'));
    if (url.pathname === '/api/photo' && req.method === 'POST') {
      const parts = [];
      for await (const part of req) parts.push(part);
      const answer = await ask(`photo_add ${Buffer.concat(parts).toString('hex')}`);
      return send(JSON.parse(answer).ok ? 200 : 400, answer);
    }
    if (url.pathname === '/api/photo') { const p = await ask(`photo ${q('id', 0)}`); return p ? send(200, Buffer.from(p, 'hex'), 'image/jpeg') : send(404, 'gone', 'text/plain'); }
    if (url.pathname === '/api/mics') return send(200, await ask('mics'));
    if (url.pathname === '/api/recordings') return send(200, '');
    if (url.pathname === '/fake/shot') return send(200, await ask(`shot ${q('outcome', 1)} ${q('reason', 0)} ${q('x', 0)} ${q('y', 0)} ${q('heard', 15)}`));
    try {
      const file = join(web, normalize(url.pathname === '/' ? '/index.html' : url.pathname));
      send(200, readFileSync(file), TYPES[file.split('.').pop()]);
    } catch { send(404, 'not found', 'text/plain'); }
  }).listen(port);
  return { ask, network(on) { online = on; }, stop() { clearInterval(talk); server.closeAllConnections(); server.close(); target.kill(); } };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const [port = 8080, folder, leader, follow, address] = process.argv.slice(2), fake = startFake(Number(port), folder, { leader, address });
  if (follow) await fake.ask(`act ${JSON.stringify({ do: 'set', LINK_TO: follow, NAME_TEXT: 'FAKE-2' })}`);
  console.log(`http://localhost:${process.argv[2] ?? 8080}`);
}
