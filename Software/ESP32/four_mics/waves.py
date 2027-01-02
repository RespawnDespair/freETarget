"""Reads four_mics over serial, works out the place of each shot in two ways, and shows it at http://localhost:8766
A large screen to read from where you shoot is at http://localhost:8766/screen

waves.py <serial port | sessions/x.jsonl> [web port] [--quiet] [--taps]
  --quiet: does not say the shots (only a Mac does)   --taps: softer sounds count too, to try it with a pen

threshold: per microphone the moment the impact passes a tenth of its peak, worked out between two samples. A pellet overloads all four,
           and some 5 ms of softer sound comes before it: then it is the first time the wave goes down past about half of the full
           scale. Five levels are tried. When one is wrong the four disagree, so the middle of those that agree is taken.
slide:     the start of the impact of one microphone is slid along that of another until they fit; all six pairs count.
Seen from the front, x to the right, y up, in mm from the centre of the card.
"""
import base64, json, math, pathlib, queue, shutil, subprocess, sys, threading, time, http.server
import numpy as np
HERE = pathlib.Path(__file__).parent
CORNER = {'N': (-1, 1), 'E': (1, 1), 'S': (1, -1), 'W': (-1, -1)}
DEFAULTS = dict(places='NESW',                       # where microphones 1, 2, 3 and 4 are
                distance=[130.0] * 4,                # from the centre to the hole of each, along the card
                z=13.0, temp=5.0,                    # from the card back to the holes; degrees outside
                card=[0.0, 0.0])                     # where the middle of the card is, from the middle between the microphones
NAME = dict(N='noord', E='oost', S='zuid', W='west')
UP = 16                                              # points between two samples
GOOD, FAIR = 1.5, 4.0                                # mm that the four may disagree, as in shot_analysis.py
OPENING = 75.0
SHOT = 118.                                          # dB at the softest of the four: 18 shots gave 119.1 or more, hanging a card 114.5

def speed(s): return (331.3 + .606 * s['temp']) / 1000   # mm per microsecond
def mics(s): return [(CORNER[p][0] * d / math.sqrt(2) - s['card'][0], CORNER[p][1] * d / math.sqrt(2) - s['card'][1], s['z']) for p, d in zip(s['places'], s['distance'])]
def ranges(s, x, y): return [math.sqrt((x - a) ** 2 + (y - b) ** 2 + z * z) for a, b, z in mics(s)]

def checked(s):
    out = dict(places=str(s['places']), distance=[float(v) for v in s['distance']], z=float(s['z']), temp=float(s['temp']), card=[float(v) for v in s.get('card', [0, 0])])
    if sorted(out['places']) != sorted('NESW') or len(out['distance']) != 4 or len(out['card']) != 2: raise ValueError('every place once')
    if not all(50 <= d <= 400 for d in out['distance']) or not 0 <= out['z'] <= 100 or not -30 <= out['temp'] <= 50 or not all(-50 <= v <= 50 for v in out['card']): raise ValueError('out of range')
    return out

def locate(s, d):
    """The place where the four distances d, which share one unknown, fit best; and how far they are off (rms, mm)."""
    m = np.array(mics(s)); d = np.asarray(d, float)
    def off(p):
        e = d - np.sqrt(((p[:, None, :] - m[None, :, :2]) ** 2).sum(2) + m[:, 2] ** 2); return e - e.mean(1, keepdims=True)
    line = np.arange(-400, 401, 10.)                 # look everywhere first: a coarser search can end up in the wrong valley
    q = np.stack(np.meshgrid(line, line), -1).reshape(-1, 2); p, step = q[int((off(q) ** 2).sum(1).argmin())], 5.
    grid = np.array([(i, j) for i in range(-3, 4) for j in range(-3, 4)], float)
    while step > .005:
        q = p + grid * step; p = q[int((off(q) ** 2).sum(1).argmin())]; step /= 2
    return dict(x=round(float(p[0]), 2), y=round(float(p[1]), 2), residual=round(float(np.sqrt((off(p[None])[0] ** 2).mean())), 2))

def verdict(r):
    out = max(abs(r['x']), abs(r['y'])) > OPENING
    return dict(r, status='bad' if out or r['residual'] > FAIR else 'fair' if r['residual'] > GOOD else 'good', outside=out)

def without_wind(w, rate):                           # the same filter on all four, so it does not move one against another
    n = w.shape[1]; f = np.fft.rfftfreq(2 * n, 1 / rate); x = w - w[:, :200].mean(1, keepdims=True)
    return np.fft.irfft(np.fft.rfft(x, 2 * n) * (1j * f / (1j * f + 480)), 2 * n)[:, :n]

def finer(x):
    n = x.shape[1]; X = np.fft.rfft(x); return np.fft.irfft(X, n * UP) * UP

def disturbance(raw):                                # a wire that moves is heard by one or two microphones, a shot by all: which ones
    loud = [m for m, v in enumerate(raw['wave']) if 20 * math.log10(max(max(v), -min(v), 1) / 32768) + 120 > 85]
    return loud if len(loud) < 3 else []

def overloaded(x, s, c, other):                      # the start at each microphone, in points of x
    found = []
    for level in (.35, .4, .45, .5, .55):
        below = x < -level * 32768
        if not below.any(1).all(): continue
        i = np.maximum(below.argmax(1), 1); m = np.arange(4); t = i - (x[m, i] + level * 32768) / np.minimum(x[m, i] - x[m, i - 1], -1e-9)
        found.append((locate(s, t * c), t))
    if not found: return other, None
    agree = next((a for a in ([f for f in found if f[0]['residual'] <= most] for most in (GOOD, FAIR)) if a), [min(found, key=lambda f: f[0]['residual'])])
    x0, y0 = (np.median([f[0][k] for f in agree]) for k in 'xy')
    best, t = min(agree, key=lambda f: math.hypot(f[0]['x'] - x0, f[0]['y'] - y0))
    if best['residual'] <= GOOD: return t, None
    # At no level the four agree. One microphone can take a loud wave just before the impact. Its next wave counts only if that makes the four agree, and for one
    # microphone only: with more freedom some wrong place nearly always fits.
    below = x < -.45 * 32768; later = []
    if not below.any(1).all(): return t, None
    for m in range(4):
        i = np.flatnonzero(below[m, 1:] & ~below[m, :-1]) + 1; i = i[i > below[m].argmax()]
        if len(i): u = below.argmax(1).astype(float); u[m] = i[0]; later.append((locate(s, u * c)['residual'], m, u))
    later = [v for v in later if v[0] <= GOOD]
    return (later[0][2], later[0][1]) if len(later) == 1 else (t, None)

def soft(raw): return 20 * math.log10(max(1, min(max(max(v), -min(v)) for v in raw['wave'])) / 32768) + 120 < SHOT

def analyse(raw, s):
    rate, ms = raw['rate'], raw['rate'] / 1000
    whole = np.array(raw['wave'], float); w = without_wind(whole, rate); n = w.shape[1]
    k = int(ms / 2); power = np.convolve((w ** 2).sum(0), np.ones(k), 'same')
    top = int(power.argmax())                        # the impact is the loudest; the blast of the gun comes earlier
    loud = power > power[top] * .01; begin = top     # a card rings on, and can be loudest some ms after it was hit
    while begin > max(0, top - int(8 * ms)) and loud[max(0, begin - int(ms)):begin].any(): begin -= 1
    pellet = np.abs(whole).max(1).min() >= 32768 * 10 ** (-1 / 20)     # all four within 1 dB of the full scale
    if pellet:
        from_ = max(0, top - int(15 * ms)); begin = from_ + int((w[:, from_:top + int(3 * ms)].min(0) < -16384).argmax())
    a = max(0, min(begin - int(ms / 2), top - int(3 * ms), n - int(6 * ms))) if not pellet else max(0, min(begin - int(ms), n - int(6 * ms))); part = w[:, a:a + int(6 * ms)]
    quiet = w[:, max(0, a - int(3 * ms)):a + 1]; fine = finer(part); size = np.abs(fine)
    lo = int(.5 * ms * UP); hi = int(4.5 * ms * UP); times = []
    for m in range(4):
        level = min(max(size[m, lo:hi].max() * .1, 5 * (quiet[m].std() if quiet.shape[1] > 20 else 0)), size[m, lo:hi].max() * .5)
        i = lo + int((size[m, lo:hi] > level).argmax()); b, c = size[m, i - 1], size[m, i]
        times.append((i - (c - level) / max(c - b, 1e-9)) if c > b else float(i))
    times = np.array(times); c = speed(s) * 1e6 / rate / UP
    moved = None                                     # the microphone that was put a wave later
    if pellet: times, moved = overloaded(fine[:, lo:hi], s, c, times - lo); times = times + lo
    long, reach, before = int(.5 * ms * UP), int(.12 * ms * UP), int(.15 * ms * UP)
    gap, like = np.zeros((4, 4)), []
    for m in range(4):
        i = int(max(0, times[m] - before)); seg = fine[m, i:i + before + long]
        for o in range(4):
            if o == m: continue
            j = i + int(round(times[o] - times[m])); best = []
            for lag in range(-reach, reach + 1):
                t = fine[o, max(0, j + lag):max(0, j + lag) + len(seg)]
                best.append(float(seg @ t / (np.linalg.norm(seg) * np.linalg.norm(t) + 1e-9)) if len(t) == len(seg) and j + lag >= 0 else -1.)
            q = int(np.argmax(best)); like.append(best[q]); extra = 0.
            if 0 < q < len(best) - 1:
                l, v, r = best[q - 1:q + 2]; extra = .5 * (l - r) / min(l - 2 * v + r, -1e-12)
            gap[m, o] = j - i + q - reach + extra      # o is this much later than m
    slid = (gap - gap.T).mean(0) / 2                  # least squares over the pairs, both ways round
    ways = {}
    for name, t in (('threshold', times), ('slide', slid)):
        t = t - t.min(); ways[name] = dict(verdict(locate(s, t * c)), us=[round(float(v) / rate / UP * 1e6, 1) for v in t])
    if moved is not None and ways['threshold']['status'] == 'good': ways['threshold']['status'] = 'fair'
    pick = times if min(like) < .6 else slid
    return dict(ways, moved=moved, like=round(min(like), 2), first=int(np.argmin(pick)), t_ms=round((a + times.min() / UP - raw['before']) / ms, 2),
                at=[round((a + v / UP - raw['before']) / ms, 4) for v in times],
                peak=[round(float(20 * np.log10(max(np.abs(v[a:a + int(6 * ms)]).max(), 1) / 32768) + 120), 1) for v in whole],
                clipped=[int((np.abs(v) >= 32767).sum()) for v in whole])

class Reader:
    """feed(line) gives None, ('shot', {...}), ('level', {...}), ('slipped', nr), ('damaged', nr) or ('text', line)."""
    def __init__(self): self.head, self.data, self.last = None, [], 0
    def feed(self, line):
        line = line.strip()
        if line.startswith('SHOT '):
            try: self.head, self.data = [int(v) for v in line.split()[1:]], []; self.last, _, _, _ = self.head
            except ValueError: self.head = None
        elif self.head and line.startswith('END '):
            (nr, rate, before, n), self.head = self.head, None
            try:
                v = np.frombuffer(bytes.fromhex(''.join(self.data)), '>u2'); good = len(v) == 4 * n and int(v.sum(dtype=np.uint64)) & 0xFFFFFFFF == int(line[4:], 16)
            except ValueError: good = False
            if not good: return 'damaged', nr
            return 'shot', dict(nr=nr, rate=rate, before=before, wave=v.astype(np.int16).reshape(-1, 4).T.tolist())
        elif line.startswith('LEVEL '):
            try: *p, o = line.split()[1:]; p = [int(v) for v in p]
            except ValueError: return None
            if len(p) == 4: return 'level', dict(db=[None if v < 0 else round(10 * math.log10(max(v, 1) / 100 / 32768 ** 2) + 120, 1) for v in p], synced=o != '-')
        elif line.startswith('SLIPPED'): return 'slipped', self.last
        elif self.head: self.data.append(line)
        elif line: return 'text', line

shots, state, lock = [], dict(link='zoeken', level=None, note='', card=1, soft=0, wires=0, wire='', busy=False, free=0.), threading.RLock()
session, speech, taps = None, queue.Queue(), False
settings = dict(DEFAULTS)

def show(raw):                                       # what the page needs: the 6 ms around the impact, in percent
    a = analyse(raw, settings); i = max(0, int((min(a['at']) - 1) * raw['rate'] / 1000) + raw['before'])
    whole = np.array(raw['wave']) / 327.68; step = 8
    n = whole.shape[1] // step * step; w = whole[:, :n].reshape(4, -1, step)
    return dict(a, nr=raw['nr'], card=raw['card'], n=raw['n'], time=raw['time'], slipped=raw.get('slipped', False), rate=raw['rate'], start=(i - raw['before']) * 1000 / raw['rate'],
                near=whole[:, i:i + 288].round(2).tolist(), begin=-raw['before'] * 1000 / raw['rate'], step=step,
                low=w.min(2).round(1).tolist(), high=w.max(2).round(1).tolist())

def number(card): return max([r['n'] for r, _ in shots if r['card'] == card] + [lost.get(card, 0)]) + 1

lost = {}                                            # the last shot of a card that could not be worked out: it has a number too

def save(row):
    with lock:
        if session:
            with open(session, 'a') as f: f.write(json.dumps(row) + '\n')

def keep(raw):                                       # first save what was heard, then work it out
    wrong = disturbance(raw)
    if wrong:
        save(dict(raw, time=time.strftime('%H:%M:%S'), card=state['card'], disturbance=wrong)); names = ' en '.join(NAME[settings['places'][m]] for m in wrong)
        state.update(wires=state['wires'] + 1, wire=names); speech.put('Storing bij %s, telt niet mee' % names); print('disturbance', wrong, flush=True); return
    if soft(raw) and not taps:
        state['soft'] += 1; save(dict(raw, time=time.strftime('%H:%M:%S'), card=state['card'], soft=True)); print('softer than a shot, kept but not counted', flush=True); return
    with lock: raw.update(time=time.strftime('%H:%M:%S'), card=state['card'], n=number(state['card']))
    save(raw)
    try: add(raw); state['note'] = ''; speech.put(words(brief()['shots'][-1]))
    except Exception as e:
        lost[raw['card']] = raw['n']; print('shot', raw['n'], 'saved, but not worked out:', repr(e), flush=True)
        state['note'] = 'Schot %d is opgeslagen, maar niet uit te rekenen' % raw['n']; speech.put('Schot %d gehoord, plek onduidelijk' % raw['n'])

def damaged():                                       # it did make a hole, so it takes a number
    with lock: n = lost[state['card']] = number(state['card']); save(dict(damaged=n, card=state['card']))
    state['note'] = 'Schot %d raakte onderweg beschadigd en is niet bewaard' % n; speech.put('Schot %d gehoord, opname beschadigd' % n); print('shot', n, 'damaged on the way', flush=True)

def new_card():
    with lock:
        state.update(note='', soft=0, wires=0)
        if not any(r['card'] == state['card'] for r, _ in shots) and state['card'] not in lost: return
        state['card'] += 1; save(dict(card=state['card']))
    speech.put('Kaart %d' % state['card'])

def brief():                                         # for the large screen: the threshold did better than sliding on the first taps
    with lock:
        return dict(state=dict(state, ready=state['link'] == 'ok' and not state['busy'] and time.time() >= state['free']), places=settings['places'], next=number(state['card']),
                    shots=[dict(v['threshold'], card=v['card'], n=v['n'], slipped=v['slipped'], first=v['first'], clipped=any(v['clipped'])) for _, v in shots])

def words(s):
    if s['status'] == 'bad': return 'Schot %d gehoord, plek onduidelijk' % s['n']
    x, y = round(s['x']), round(s['y'])
    where = ', '.join('%d %s' % (abs(v), pos if v > 0 else neg) for v, pos, neg in ((x, 'rechts', 'links'), (y, 'hoog', 'laag')) if v)
    return 'Schot %d, %s. %s' % (s['n'], 'goed' if s['status'] == 'good' else 'matig', where or 'midden')

def speaker():
    while True: subprocess.run(['say', '-v', 'Xander', '-r', '190', speech.get()], check=False)

def add(raw):
    raw['nr'] = len(shots) + 1; raw.setdefault('time', time.strftime('%H:%M:%S')); raw.setdefault('card', state['card'])
    raw.setdefault('n', number(raw['card'])); state['card'] = raw['card']
    v = show(raw)
    with lock: shots.append([raw, v])
    f = lambda r: '%+6.1f %+6.1f (%.1f %s)' % (r['x'], r['y'], r['residual'], r['status'])
    print('%s shot %d: threshold %s, slide %s, likeness %.2f, peaks %s, clipped %s' % (raw['time'], raw['nr'], f(v['threshold']), f(v['slide']), v['like'], v['peak'], v['clipped']), flush=True)

def listen(port):
    global session
    import serial
    (HERE / 'sessions').mkdir(exist_ok=True); session = HERE / 'sessions' / time.strftime('%Y%m%d_%H%M%S.jsonl'); reader = Reader(); print('saving in', session, flush=True)
    while True:
        try:
            with serial.Serial(port, 460800, timeout=3) as s:
                save(dict(settings=settings))
                while True:
                    line = s.readline().decode('ascii', 'replace'); state['link'] = 'ok' if line else 'geen bericht van het bord'
                    kind, what = reader.feed(line) or (None, None); state['busy'] = reader.head is not None
                    if kind in ('shot', 'damaged'): state['free'] = time.time() + .3      # the board compares the pairs first
                    if kind == 'shot': keep(what)
                    elif kind == 'level': state['level'] = what
                    elif kind == 'slipped':
                        save(dict(slipped=what)); state['note'] = 'De twee paren liepen uit de pas; het laatste schot is onbetrouwbaar'
                        with lock:
                            if shots: shots[-1][1]['slipped'] = True
                    elif kind == 'damaged': damaged()
                    elif kind == 'text': print(what[:120], flush=True)
        except (OSError, serial.SerialException) as e: state['link'] = 'verbinding kwijt'; state['level'] = None; reader.head = None; time.sleep(1)

def from_target(row):                                # a recording that the phone page of the target saved: 16 bits, the microphones taking turns
    global settings
    if settings['places'] != row['mapping']: settings = dict(settings, places=row['mapping'])
    return dict(row, wave=np.frombuffer(base64.b64decode(row['wave']), '<i2').reshape(-1, 4).T.tolist())

def replay(name):
    global settings
    state['link'] = 'opname'
    for line in pathlib.Path(name).read_text().splitlines():
        row = json.loads(line)
        if row.get('kind') == 'wave': row = from_target(row)
        if 'settings' in row: settings = checked(row['settings'])
        elif 'slipped' in row and shots: shots[-1][0]['slipped'] = shots[-1][1]['slipped'] = True
        elif row.get('soft'): state['soft'] += 1
        elif row.get('disturbance'): state.update(wires=state['wires'] + 1, wire=' en '.join(NAME[settings['places'][m]] for m in row['disturbance']))
        elif 'wave' in row and not disturbance(row): add(row)
        elif 'damaged' in row: lost[row['card']] = row['damaged']
        elif 'card' in row: state.update(card=row['card'], soft=0, wires=0)

class Web(http.server.BaseHTTPRequestHandler):
    def reply(self, body, kind='application/json', code=200):
        self.send_response(code); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        path = self.path.split('?')[0]
        if path == '/': self.reply((HERE / 'page.html').read_bytes(), 'text/html; charset=utf-8')
        elif path == '/screen': self.reply((HERE / 'screen.html').read_bytes(), 'text/html; charset=utf-8')
        elif path == '/state': self.reply(json.dumps(brief()).encode())
        elif path == '/data':
            with lock: self.reply(json.dumps(dict(state=state, settings=settings, mics=mics(settings), shots=[v for _, v in shots])).encode())
        else: self.reply(b'{}', code=404)
    def do_POST(self):                               # /card: a fresh card; /settings: work out everything again
        global settings
        if self.path == '/card':
            if state['link'] != 'opname': new_card()
            self.reply(b'{}'); return
        try: new = checked(json.loads(self.rfile.read(int(self.headers['Content-Length']))))
        except (ValueError, KeyError, TypeError): self.reply(b'{"error":true}', code=400); return
        with lock:
            settings = new
            for s in shots: s[1] = dict(show(s[0]), slipped=s[1]['slipped'])
        if state['link'] != 'opname': (HERE / 'settings.json').write_text(json.dumps(settings))
        self.reply(b'{}')
    def log_message(self, *a): pass

if __name__ == '__main__':
    loud = '--quiet' not in sys.argv and shutil.which('say'); taps = '--taps' in sys.argv; sys.argv = [v for v in sys.argv if v not in ('--quiet', '--taps')]
    if sys.argv[1].endswith('.jsonl'): replay(sys.argv[1])
    else:
        if (HERE / 'settings.json').exists(): settings = checked(json.loads((HERE / 'settings.json').read_text()))
        threading.Thread(target=listen, args=(sys.argv[1],), daemon=True).start()
        if loud: threading.Thread(target=speaker, daemon=True).start()
    http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[2]) if len(sys.argv) > 2 else 8766), Web).serve_forever()
