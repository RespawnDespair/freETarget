# python3 join.py   joins out/scene01..16-jelle.mp4 into one video, with a smaller review copy and subtitles (.srt)
import json, subprocess, pathlib, wave
out = pathlib.Path(__file__).resolve().parent.parent / 'out'; name = 'freetarget-explainer'
sc = [out / f'scene{n:02d}-jelle.mp4' for n in range(1, 17)]
probe = lambda f, s: subprocess.run(['ffprobe', '-v', 'error', *s, '-of', 'csv=p=0', str(f)], capture_output=True, text=True, check=True).stdout.strip().strip(',')
frames = [int(probe(f, ['-select_streams', 'v', '-show_entries', 'stream=nb_frames'])) for f in sc]
# Audio is decoded, cut to exactly the length of the picture and encoded once, so nothing drifts
with wave.open(str(out / 'all.wav'), 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    for f, n in zip(sc, frames):
        d = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(f), '-map', '0:a', '-ac', '2', '-ar', '48000', '-f', 's16le', '-'], capture_output=True, check=True).stdout
        size = n * 1600 * 4; w.writeframes(d[:size].ljust(size, b'\0'))
(out / 'all.txt').write_text('\n'.join(f"file '{f}'" for f in sc))
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', str(out / 'all.txt'), '-i', str(out / 'all.wav'), '-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k', '-movflags', '+faststart', str(out / f'{name}.mp4')], check=True)
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(out / f'{name}.mp4'), '-vf', 'scale=1280:-2', '-c:v', 'libx264', '-preset', 'fast', '-crf', '25', '-c:a', 'aac', '-b:a', '128k', '-movflags', '+faststart', str(out / f'{name}-small.mp4')], check=True)
ts = lambda t: f'{int(t//3600):02d}:{int(t//60%60):02d}:{int(t%60):02d},{int(round(t%1*1000))%1000:03d}'
at, k, srt, chap = 0, 1, [], []
for f, n in zip(sc, frames):
    i = json.loads(f.with_suffix('.json').read_text()); chap.append((f.stem, at))
    for c in i['cueList']: srt.append((at + c['a'], at + c['b'], '\n'.join(c['lines'])))
    at += n / 30
(out / f'{name}.srt').write_text(''.join(f'{k}\n{ts(a)} --> {ts(b)}\n{s}\n\n' for k, (a, b, s) in enumerate(srt, 1)))
for f in ('all.wav', 'all.txt'): (out / f).unlink()
print('length', f'{int(at//60)}:{at%60:04.1f}', 'cues', len(srt)); print(' '.join(f'{int(a//60)}:{int(a%60):02d} {s[5:7]}' for s, a in chap))
