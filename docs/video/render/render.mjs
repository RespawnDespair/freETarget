// VOICE=<name> uses audio/<name>/ and writes scene<NN>-<name>.mp4; without it: George
// node render.mjs <scene> still <t> [<t> ...]   |   node render.mjs <scene> video [workers]
import { chromium } from 'playwright-core'; import { createServer } from 'node:http'; import { readFile, mkdir, writeFile, rm } from 'node:fs/promises'; import { spawn, execFileSync } from 'node:child_process'; import path from 'node:path'; import os from 'node:os'; import { sound } from './sound.mjs';
const root = path.resolve(import.meta.dirname, '..'), out = path.join(root, 'out'); await mkdir(out, { recursive: true });
const type = { '.html': 'text/html', '.js': 'text/javascript', '.json': 'application/json', '.woff2': 'font/woff2' };
const srv = createServer(async (q, r) => { const f = path.join(root, decodeURIComponent(new URL(q.url, 'http://x').pathname)); try { if (!f.startsWith(root)) throw 0; const d = await readFile(f); r.writeHead(200, { 'content-type': type[path.extname(f)] || 'application/octet-stream' }); r.end(d); } catch { r.writeHead(404); r.end(); } }).listen(0, '127.0.0.1');
await new Promise(r => srv.once('listening', r)); const url = `http://127.0.0.1:${srv.address().port}/render/index.html?s=`;
const [id, mode, ...rest] = process.argv.slice(2), voice = process.env.VOICE || '', nr = id.padStart(2, '0') + (voice && '-' + voice), FPS = 30;
const exe = path.join(os.homedir(), 'Library/Caches/ms-playwright/chromium-1234'); const { globSync } = await import('node:fs');
const browser = await chromium.launch({ executablePath: globSync(exe + '/*/*.app/Contents/MacOS/*')[0], args: ['--headless=new', '--use-angle=metal', '--enable-gpu', '--ignore-gpu-blocklist'] });
const open = async () => { const p = await browser.newPage({ viewport: { width: 1920, height: 1080 } }); const broken = new Promise((_, j) => p.once('pageerror', j)); broken.catch(() => {}); p.on('console', m => m.type() === 'error' && console.log('console:', m.text())); await p.goto(url + id + (voice && '&v=' + voice)); await Promise.race([p.waitForFunction('window.ready', null, { timeout: 25000 }), broken]); return p; };
const grab = (p, t) => p.evaluate(async t => { window.frame(t); const b = await new Promise(r => document.getElementById('c').toBlob(r, 'image/jpeg', .95)); const u = new Uint8Array(await b.arrayBuffer()); let s = ''; for (let i = 0; i < u.length; i += 32768) s += String.fromCharCode(...u.subarray(i, i + 32768)); return btoa(s); }, t).then(s => Buffer.from(s, 'base64'));
try {
  if (mode === 'still') { const p = await open(); console.log('duration', await p.evaluate('duration')); for (const t of rest) await writeFile(path.join(out, `s${nr}_${t}.jpg`), await grab(p, +t)); }
  else {
    const n = +(rest[0] || 4), pages = await Promise.all(Array.from({ length: n }, open)), info = await pages[0].evaluate(() => ({ duration, cueList, lead, sfx })), total = Math.round(info.duration * FPS), t0 = Date.now();
    const parts = await Promise.all(pages.map(async (p, w) => { const a = Math.round(total * w / n), b = Math.round(total * (w + 1) / n), f = path.join(out, `s${nr}_part${w}.mp4`);
      const ff = spawn('ffmpeg', ['-v', 'error', '-y', '-f', 'image2pipe', '-c:v', 'mjpeg', '-r', FPS, '-i', '-', '-vf', 'scale=in_range=pc:out_range=tv:out_color_matrix=bt709,format=yuv420p', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '17', f], { stdio: ['pipe', 'inherit', 'inherit'] });
      for (let i = a; i < b; i++) if (!ff.stdin.write(await grab(p, i / FPS))) await new Promise(r => ff.stdin.once('drain', r));
      ff.stdin.end(); await new Promise((r, j) => ff.once('close', c => c ? j(new Error('ffmpeg ' + c)) : r())); return f; }));
    const list = path.join(out, `s${nr}_parts.txt`), wav = path.join(out, `s${nr}_sfx.wav`); await writeFile(list, parts.map(f => `file '${f}'`).join('\n')); await writeFile(wav, sound(info.duration, info.sfx.map(s => ({ ...s, t: s.t + info.lead })))); const ms = Math.round(info.lead * 1000);
    execFileSync('ffmpeg', ['-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', list, '-i', path.join(root, 'audio', voice, `s${id.padStart(2, '0')}.mp3`), '-i', wav, '-filter_complex', `[1]aresample=48000,adelay=${ms}:all=1,aformat=channel_layouts=stereo[v];[2]aresample=48000,aformat=channel_layouts=stereo[s];[v][s]amix=inputs=2:duration=longest:normalize=0,loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000[a]`, '-map', '0:v', '-map', '[a]', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k', '-t', info.duration.toFixed(3), '-movflags', '+faststart', path.join(out, `scene${nr}.mp4`)], { stdio: 'inherit' });
    await writeFile(path.join(out, `scene${nr}.json`), JSON.stringify(info)); for (const f of [...parts, list, wav]) await rm(f); console.log(`scene ${id}: ${total} frames in ${((Date.now() - t0) / 1000).toFixed(0)} s`);
  }
} finally { await browser.close(); srv.close(); }
