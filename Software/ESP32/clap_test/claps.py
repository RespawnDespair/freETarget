"""Reads clap_test over serial, works out which microphone was first, and shows it at http://localhost:8765

claps.py <serial port | recordings/x.json> [web port]
"""
import json, sys, threading, time, http.server, pathlib
import numpy as np
HERE = pathlib.Path(__file__).parent
FULL = 8388608.0; CM_PER_MS = 34.3                 # speed of sound at 20 degrees
claps, state = [], {'link': 'zoeken'}

def cross(x, at, rate):                            # first time the sound passes a tenth of its first peak
    near = np.abs(x[at - int(.003 * rate):at + int(.004 * rate)])
    level = max(near.max() * .10, 6 * np.abs(x[:int(.004 * rate)]).std())
    i = int(np.argmax(near > level))
    a, b = near[i - 1] if i else 0, near[i]
    return at - int(.003 * rate) + i - (b - level) / max(b - a, 1e-9)

def analyse(L, R, rate, before):
    w = [np.asarray(v, float) for v in (L, R)]
    w = [v - v[:int(.004 * rate)].mean() for v in w]
    t = [cross(v, before, rate) for v in w]
    # slide the 2 ms around the loudest early point of L along R: a clap swells too slowly for a threshold
    a0 = before - int(.0025 * rate); top = a0 + int(np.argmax(np.abs(w[0][a0:before + int(.0035 * rate)])))
    a0, n = max(0, top - int(.001 * rate)), int(.002 * rate)
    seg = w[0][a0:a0 + n]; best = []
    lags = range(-int(.0016 * rate), int(.0016 * rate) + 1)
    for lag in lags:
        o = w[1][max(0, a0 + lag):a0 + lag + n]
        best.append(float(seg @ o / (np.linalg.norm(seg) * np.linalg.norm(o) + 1e-9)) if len(o) == n else -1)
    k = int(np.argmax(best)); shift = lags[k]
    if 0 < k < len(best) - 1:
        p, q, r = best[k - 1:k + 2]; shift += .5 * (p - r) / (p - 2 * q + r - 1e-12)
    old = (t[1] - t[0]) / rate * 1000; ms = shift / rate * 1000
    if ms >= 0: t[1] = t[0] + shift
    else: t[0] = t[1] - shift
    peak = [float(20 * np.log10(np.abs(v).max() / FULL) + 120) for v in w]
    return dict(ms=ms, cm=ms * CM_PER_MS, ms2=old, like=best[k], peak=peak,
                clipped=[int((np.abs(np.asarray(v)) >= FULL - 2).sum()) for v in (L, R)],
                at=[(v - before) / rate * 1000 for v in t], rate=rate, before=before,
                wave=[[round(float(s) / FULL * 100, 3) for s in v] for v in w])

def add(L, R, rate, before, when=None):
    c = analyse(L, R, rate, before); c['nr'] = len(claps) + 1; c['time'] = when or time.strftime('%H:%M:%S')
    claps.append(c)
    if not when: (HERE / 'claps.json').write_text(json.dumps(claps))
    print('%s clap %d: %+.3f ms = %+.1f cm (threshold %+.3f ms, likeness %.2f) peaks %.1f %.1f clipped %s' % (c['time'], c['nr'], c['ms'], c['cm'], c['ms2'], c['like'], *c['peak'], c['clipped']), flush=True)

def signed(h): v = int(h, 16); return v - (1 << 24) if v & 0x800000 else v

def listen(port):
    import serial
    s = serial.Serial(port, 460800, timeout=3); head = None; data = ''
    while True:
        l = s.readline().decode('ascii', 'replace').strip()
        if l: state['link'] = 'ok'
        else: state['link'] = 'geen bericht van het bord'
        if l.startswith('CLAP '): head = [int(v) for v in l.split()[1:]]; data = ''
        elif l.startswith('END ') and head:
            _, rate, before, n = head; head = None
            try:
                v = [signed(data[i:i + 6]) for i in range(0, len(data), 6)]
                assert len(v) == 2 * n and sum(x & 0xFFFFFF for x in v) & 0xFFFFFFFF == int(l[4:], 16)
            except (ValueError, AssertionError): print('damaged on the way, dropped', flush=True); continue
            add(v[::2], v[1::2], rate, before)
        elif head: data += l
        elif l and l != 'READY': print(l[:120], flush=True)

class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith('/data'): b, t = json.dumps({'state': state, 'claps': claps}).encode(), 'application/json'
        elif self.path.split('?')[0] == '/': b, t = (HERE / 'page.html').read_bytes(), 'text/html; charset=utf-8'
        else: self.send_error(404); return
        self.send_response(200); self.send_header('Content-Type', t); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self, *a): pass

def show(name):                                     # a file of recordings/ instead of the board
    state['link'] = 'ok'
    for c in json.loads(pathlib.Path(name).read_text()):
        add(*([round(v / 100 * FULL) for v in w] for w in c['wave']), c['rate'], c['before'], c['time'])

if __name__ == '__main__':
    if sys.argv[1].endswith('.json'): show(sys.argv[1])
    else: threading.Thread(target=listen, args=(sys.argv[1],), daemon=True).start()
    http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[2]) if len(sys.argv) > 2 else 8765), Web).serve_forever()
