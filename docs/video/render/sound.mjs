// Synthesised effects, so there is nothing to license: 'shot' (paper crack) and 'tick' (a microphone firing).
export function sound(seconds, events, rate = 48000) {
  const n = Math.ceil(seconds * rate), a = new Float32Array(n); let seed = 1; const rnd = () => (seed = (seed * 16807) % 2147483647) / 1073741823.5 - 1;
  for (const { t, kind, gain = 1 } of events) { const s = Math.round(t * rate); let lp = 0, lp2 = 0;
    if (kind === 'shot') for (let i = 0; i < rate * .5 && s + i < n; i++) { const u = i / rate, w = rnd(); lp += (w - lp) * .35; lp2 += (w - lp2) * .04; if (s + i >= 0) a[s + i] += gain * (.55 * lp * Math.exp(-u * 95) + .8 * lp2 * Math.exp(-u * 16) + .22 * Math.sin(2 * Math.PI * 150 * u) * Math.exp(-u * 32)); }
    if (kind === 'tick') for (let i = 0; i < rate * .12 && s + i < n; i++) { const u = i / rate; if (s + i >= 0) a[s + i] += gain * .16 * Math.sin(2 * Math.PI * 1250 * u) * Math.exp(-u * 60) * Math.min(1, u * 1500); } }
  const b = Buffer.alloc(44 + n * 2); b.write('RIFF', 0); b.writeUInt32LE(36 + n * 2, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22); b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34); b.write('data', 36); b.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) b.writeInt16LE(Math.round(Math.max(-1, Math.min(1, a[i])) * 32000), 44 + i * 2); return b;
}
