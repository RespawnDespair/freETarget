"""uv run --with numpy python tests/test_waves.py   Runs the real sketch on the computer and works out what it sends."""
import json, math, subprocess, sys, tempfile, unittest, base64
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import waves

TMP = tempfile.TemporaryDirectory(); HOST = Path(TMP.name) / 'host'
subprocess.run(['c++', '-std=c++17', '-O2', '-Wall', '-Wno-unused', '-I', HERE / 'stub', '-o', HOST, HERE / 'host.cpp'], check=True)
RATE, SET = 48000, waves.DEFAULTS

def bang(t, tone=5000., rise=3e-5, decay=4e-4):     # a blow that starts at 0, and that the microphone can follow
    f = np.fft.rfftfreq(len(t), t[1] - t[0]); s = np.where(t > 0, (1 - np.exp(-t.clip(0) / rise)) * np.exp(-t.clip(0) / decay) * np.sin(2 * np.pi * tone * t), 0)
    return np.fft.irfft(np.fft.rfft(s) / np.sqrt(1 + (f / 15000) ** 8), len(t))

def sound(at, seconds, loud=.5, blast=0., noise=3e-5, seed=1, tones=(5000,) * 4, dead=(), settings=SET):
    """Four microphones on the frame; at: [(moment, x, y)]. loud: part of full scale at 130 mm."""
    n = int(seconds * RATE); out = np.random.default_rng(seed).normal(0, noise, (n, 4)); up = 16
    def put(m, moment, size, tone, decay=4e-4):
        i = int(moment * RATE) - 48; k = 960
        t = i / RATE - moment + np.arange(k * up) / RATE / up
        out[i:i + k, m] += size * bang(t, tone, decay=decay)[::up]
    for moment, x, y in at:
        for m, r in enumerate(waves.ranges(settings, x, y)):
            put(m, moment + r / waves.speed(settings) / 1e6, loud * 130 / r, tones[m])
            if blast: put(m, moment - .03 + .0001 * m, blast, 900, 3e-3)       # from the shooter, 30 ms before
    out = np.clip(out, -1, 1 - 2 ** -23)
    out[:, list(dead)] = 0
    return (out * 2 ** 23).astype(np.int32)

def board(s, late=0, *more):
    f = Path(TMP.name) / 'sound'; f.write_bytes(s.tobytes())
    r = waves.Reader(); got = []
    text = subprocess.run([HOST, f, str(late), *map(str, more)], capture_output=True, text=True, check=True).stdout
    for line in text.splitlines():
        e = r.feed(line)
        if e: got.append(e)
    return got

def shots(got): return [e[1] for e in got if e[0] == 'shot']

class Waves(unittest.TestCase):
    def near(self, r, x, y, mm): self.assertLess(math.dist((r['x'], r['y']), (x, y)), mm, r)

    def test_place_both_ways(self):
        for late in (0, 1, 7, 333, -5):
            for x, y in ((0, 0), (40, 25), (-55, 60), (10, -62)):
                with self.subTest(late=late, x=x, y=y):
                    got = shots(board(sound([(1.2, x, y)], 3.0), late)); self.assertEqual(len(got), 1)
                    a = waves.analyse(got[0], SET)
                    self.near(a['slide'], x, y, 1); self.near(a['threshold'], x, y, 2.5)
                    self.assertEqual(a['slide']['status'], 'good')

    def test_second_pair_is_not_a_sample_off(self):
        # one sample is 7 mm: with the offset left out this shot lands elsewhere
        raw = shots(board(sound([(1.2, 20, 20)], 3.0), 3))[0]
        raw = dict(raw, wave=[w[:-3] if i < 2 else w[3:] for i, w in enumerate(raw['wave'])])
        r = waves.analyse(raw, SET)['slide']; self.assertGreater(math.dist((r['x'], r['y']), (20, 20)) + r['residual'], 5)

    def test_sliding_is_better_in_noise(self):
        rng, off = np.random.default_rng(4), []
        for k in range(12):
            x, y = rng.uniform(-60, 60, 2); a = waves.analyse(shots(board(sound([(1.2, x, y)], 3.0, noise=.005, seed=k)))[0], SET)
            off.append([math.dist((a[w]['x'], a[w]['y']), (x, y)) for w in ('slide', 'threshold')])
        slide, threshold = np.sqrt((np.array(off) ** 2).mean(0)); self.assertLess(slide, .5); self.assertLess(slide, threshold / 1.5)

    def test_offset_is_found(self):
        for late in (0, 3, -4, 500):
            f = Path(TMP.name) / 'sound'; f.write_bytes(sound([], 3).tobytes())
            text = subprocess.run([HOST, f, str(late)], capture_output=True, text=True).stdout
            self.assertEqual(next(l for l in text.splitlines() if l.startswith('LEVEL')).split()[-1], str(-late))

    def test_every_place_is_found(self):
        for put in (SET, dict(SET, distance=[118., 131., 125., 140.])):
            for x in range(-70, 71, 14):
                for y in range(-70, 71, 14):
                    r = waves.locate(put, [d + 17 for d in waves.ranges(put, x, y)]); self.near(r, x, y, .05); self.assertLess(r['residual'], .02)

    def test_blast_before_the_impact(self):
        a = waves.analyse(shots(board(sound([(1.2, 30, -40)], 3.0, blast=.15)))[0], SET)
        self.near(a['slide'], 30, -40, 1.5); self.near(a['threshold'], 30, -40, 3); self.assertGreater(a['t_ms'], 25)

    def test_card_that_rings_on(self):               # a tap on the card is loudest some ms after it began
        s = sum(sound([(1.2 + .0008 * k, 30, -40)], 3.0, loud=.1 + .07 * k) // 2 for k in range(7))
        a = waves.analyse(shots(board(s))[0], SET); self.near(a['slide'], 30, -40, 1.5); self.near(a['threshold'], 30, -40, 3)

    def test_overloaded(self):
        got = shots(board(sound([(1.2, 30, -40)], 3.0, loud=3)))[0]; a = waves.analyse(got, SET)
        self.assertTrue(all(c > 0 for c in a['clipped'])); self.near(a['slide'], 30, -40, 2); self.near(a['threshold'], 30, -40, 3)

    def test_two_shots_and_levels(self):
        got = board(sound([(1.2, 30, 0), (6.4, -30, 0)], 8.5)); s = shots(got)
        self.assertEqual([round(waves.analyse(v, SET)['slide']['x'], -1) for v in s], [30, -30])
        level = [e[1] for e in got if e[0] == 'level']; self.assertGreater(len(level), 2); self.assertTrue(all(v is not None for v in level[0]['db']))

    def test_no_silent_level_after_a_shot(self):
        got = board(sound([(1.3 + 2.3 * k, 20, 0) for k in range(4)], 11.0)); self.assertEqual(len(shots(got)), 4)
        self.assertEqual([e[1]['db'] for e in got if e[0] == 'level' and None in e[1]['db']], [])

    def test_silent_wires(self):
        got = board(sound([], 4, dead=(1, 2))); level = [e[1] for e in got if e[0] == 'level'][-1]
        self.assertEqual([v is None for v in level['db']], [False, True, True, False]); self.assertTrue(level['synced'])
        got = board(sound([], 4, dead=(0, 1))); self.assertFalse([e[1] for e in got if e[0] == 'level'][-1]['synced'])

    def test_wind_does_not_trigger(self):
        s = sound([], 4); t = np.arange(len(s)) / RATE
        s += (.1 * np.sin(2 * np.pi * 60 * t) * 2 ** 23).astype(np.int32)[:, None]; self.assertEqual(shots(board(s)), [])

    def test_lost_block_is_reported(self):
        got = board(sound([(3.0, 30, 0)], 6), 2, int(2.5 * RATE)); s = shots(got)[0]
        self.assertIn(('slipped', s['nr']), got)

    def test_damaged_line(self):
        r = waves.Reader(); s = sound([(1.2, 0, 0)], 3.0); f = Path(TMP.name) / 'sound'; f.write_bytes(s.tobytes())
        lines = subprocess.run([HOST, f, '0'], capture_output=True, text=True).stdout.splitlines()
        k = next(i for i, l in enumerate(lines) if l.startswith('SHOT')) + 9; lines[k] = lines[k][:-1] + ('0' if lines[k][-1] != '0' else '1')
        got = [e for e in map(r.feed, lines) if e]; self.assertEqual(shots(got), []); self.assertIn(('damaged', 1), got)

    def test_places_and_distances(self):
        put = dict(SET, places='WSEN', distance=[118., 131., 125., 140.])
        a = waves.analyse(shots(board(sound([(1.2, -25, 45)], 3.0, settings=put)))[0], put); self.near(a['slide'], -25, 45, 1)

    def test_who_was_first(self):
        x, y = waves.mics(SET)[2][:2]
        a = waves.analyse(shots(board(sound([(1.2, x * 1.5, y * 1.5)], 3.0)))[0], SET); self.assertEqual(a['first'], 2); self.assertEqual(a['slide']['status'], 'bad')

    def test_first_real_shots(self):                # 2 January 2027; the first two are a wire that moved. Holes read from a photo
        d = np.load(HERE / 'shots_20270102.npz'); put = dict(SET, z=8.5)
        raw = [dict(nr=i + 1, rate=RATE, before=960, wave=w.tolist()) for i, w in enumerate(d['wave'])]
        self.assertEqual([waves.disturbance(r) for r in raw], [[2, 3], [2, 3], [], [], []])
        for r, (x, y) in zip(raw[2:], d['hole'][2:]):
            with self.subTest(nr=r['nr']): a = waves.analyse(r, put)['threshold']; self.near(a, x, y, 4); self.assertEqual(a['status'], 'good')

    def test_shots_against_the_card(self):          # the third series: holes measured from the edges of the card, in a photo
        d = np.load(HERE / 'shots_20270102b.npz'); put = dict(SET, z=8.5, temp=5., card=[-.4, 2.6])
        for i, (w, (x, y)) in enumerate(zip(d['wave'], d['hole'])):
            with self.subTest(shot=i + 1): a = waves.analyse(dict(nr=i, rate=RATE, before=960, wave=w.tolist()), put)['threshold']; self.near(a, x, y, 1)

    def test_numbered_shots_and_a_marker(self):    # the fourth series; the fifth sound was a marker pen on the card
        d = np.load(HERE / 'shots_20270102c.npz'); put = dict(SET, z=8.5, temp=4., card=[-.4, 2.6])
        raw = [dict(nr=i + 1, rate=RATE, before=960, wave=w.tolist()) for i, w in enumerate(d['wave'])]
        self.assertEqual([waves.soft(r) for r in raw], [False] * 4 + [True, False])
        for r, (x, y), mm in zip(raw, d['hole'], (1, 1, 3.5, 1, 0, 1)):      # the third went 8 mm beside a fresh hole
            if mm:
                with self.subTest(shot=r['nr']): self.near(waves.analyse(r, put)['threshold'], x, y, mm)

    def test_one_microphone_a_wave_too_early(self):    # the fifth series: at shot 5 the wave before the impact was loud at S; then two shots without a pellet
        d = np.load(HERE / 'shots_20270102d.npz'); put = dict(SET, z=8.5, temp=4., card=[-.4, 2.6])
        raw = [dict(nr=i + 1, rate=RATE, before=960, wave=w.tolist()) for i, w in enumerate(d['wave'])]
        self.assertEqual([waves.soft(r) for r in raw], [False] * 5 + [True] * 2)
        for r, (x, y), moved in zip(raw, d['hole'], (None, None, None, None, 2)):
            with self.subTest(shot=r['nr']):
                a = waves.analyse(r, put); self.near(a['threshold'], x, y, 2); self.assertEqual(a['moved'], moved)
                self.assertEqual(a['threshold']['status'], 'good' if moved is None else 'fair')      # put right, so not certain

    def test_far_from_the_middle(self):    # the sixth series; the second shot left no clean hole, the last sound was a knock at W
        d = np.load(HERE / 'shots_20270102e.npz'); put = dict(SET, z=8.5, temp=4., card=[-.4, 2.6])
        raw = [dict(nr=i + 1, rate=RATE, before=960, wave=w.tolist()) for i, w in enumerate(d['wave'])]
        self.assertEqual([waves.disturbance(r) for r in raw], [[]] * 6 + [[3]])
        for i, mm, status, moved in ((0, 2, 'good', None), (2, 3, 'fair', 2), (3, 1, 'good', None), (4, 1, 'good', None), (5, 1, 'good', None)):
            with self.subTest(shot=i + 1): a = waves.analyse(raw[i], put); self.near(a['threshold'], *d['hole'][i], mm); self.assertEqual((a['threshold']['status'], a['moved']), (status, moved))
        self.assertEqual(waves.analyse(raw[1], put)['threshold']['status'], 'bad')

    def test_ricochet_never_becomes_a_hit(self):    # two of the five levels agree on a place beside the card, the others nearly on one that would be put right
        w = np.load(HERE / 'shots_20270102e.npz')['wave'][1].astype(float); put = dict(SET, z=8.5, temp=4., card=[-.4, 2.6])
        for part in (1, .99, .98, .97, .96, .95, .94, .93, .92, .91):      # a little less loud: the same shot, other points on the slopes
            a = waves.analyse(dict(nr=1, rate=RATE, before=960, wave=(w * part).astype(int).tolist()), put)
            with self.subTest(part=part): self.assertEqual((a['threshold']['status'], a['moved']), ('bad', None))

    def test_good_shots_are_left_alone(self):
        for name in ('', 'b', 'c'):
            for i, w in enumerate(np.load(HERE / f'shots_20270102{name}.npz')['wave']):
                r = dict(nr=i, rate=RATE, before=960, wave=w.tolist())
                if waves.disturbance(r) or waves.soft(r): continue
                with self.subTest(file=name, shot=i + 1): self.assertIsNone(waves.analyse(r, dict(SET, z=8.5, temp=4., card=[-.4, 2.6]))['moved'])

    def test_soft_sound_is_kept_but_not_counted(self):
        d = np.load(HERE / 'shots_20270102c.npz')['wave']; waves.session = Path(TMP.name) / 'soft.jsonl'
        def clean(): waves.shots.clear(); waves.lost.clear(); waves.state.update(card=1, note='', soft=0); waves.taps = False
        clean(); self.addCleanup(lambda: (clean(), setattr(waves, 'session', None)))
        for i in (3, 4, 5): waves.keep(dict(nr=i, rate=RATE, before=960, wave=d[i].tolist()))
        self.assertEqual([v['n'] for v in waves.brief()['shots']], [1, 2]); self.assertEqual(waves.brief()['state']['soft'], 1)
        rows = [json.loads(l) for l in waves.session.read_text().splitlines()]; self.assertEqual([(r.get('n'), r.get('soft')) for r in rows], [(1, None), (None, True), (2, None)])
        self.assertEqual(rows[1]['wave'], d[4].tolist()); waves.new_card(); self.assertEqual(waves.brief()['state']['soft'], 0)
        file = waves.session; clean(); waves.replay(file); self.assertEqual([v['n'] for v in waves.brief()['shots']], [1, 2]); self.assertEqual(waves.state['soft'], 0)      # a new card came after it
        waves.taps = True; waves.keep(dict(nr=4, rate=RATE, before=960, wave=d[4].tolist())); self.assertEqual(len(waves.shots), 3)      # to try it with a pen

    def test_recording_of_the_target(self):          # saved by the phone page: only the loudest 30 ms, in base64
        def clean(): waves.shots.clear(); waves.lost.clear(); waves.state.update(card=1, note='', soft=0); waves.settings = was
        was = waves.settings; clean(); self.addCleanup(clean); waves.settings = dict(SET, z=8.5, temp=4., card=[-.4, 2.6])
        w = np.load(HERE / 'shots_20270102b.npz')['wave'][1]; top = int(abs(w).max(0).argmax()); part = w[:, top - 960:top + 480]
        row = dict(time='2027-01-02T16:16:36Z', kind='wave', mic='INMP441', rate=RATE, before=960 - (top - 960), mapping='NESW', wave=base64.b64encode(part.T.astype('<i2').tobytes()).decode())
        file = Path(TMP.name) / 'recordings.jsonl'; file.write_text(json.dumps(row) + '\n'); waves.replay(file)
        got = waves.shots[0][1]['threshold']; whole = waves.analyse(dict(nr=1, rate=RATE, before=960, wave=w.tolist()), waves.settings)['threshold']
        self.assertLess(math.hypot(got['x'] - whole['x'], got['y'] - whole['y']), .1); self.assertEqual(got['status'], 'good')

    def test_card_beside_the_middle(self):
        raw = shots(board(sound([(1.2, 30, -12)], 3.0)))[0]; self.near(waves.analyse(raw, dict(SET, card=[-2, 5]))['threshold'], 32, -17, 2.5)
        self.assertEqual(waves.checked({k: v for k, v in SET.items() if k != 'card'})['card'], [0, 0])      # settings of before
        with self.assertRaises(ValueError): waves.checked(dict(SET, card=[0, 60]))

    def test_disturbance_takes_no_number(self):
        d = np.load(HERE / 'shots_20270102.npz'); waves.session = Path(TMP.name) / 'wire.jsonl'
        self.addCleanup(lambda: (waves.shots.clear(), waves.lost.clear(), setattr(waves, 'session', None), waves.state.update(card=1, note='')))
        waves.shots.clear(); waves.lost.clear()
        for w in d['wave'][1:3]: waves.keep(dict(nr=1, rate=RATE, before=960, wave=w.tolist()))
        self.assertEqual([v['n'] for v in waves.brief()['shots']], [1]); rows = [json.loads(l) for l in waves.session.read_text().splitlines()]
        self.assertEqual([r.get('n') for r in rows], [None, 1]); self.assertEqual(rows[0]['disturbance'], [2, 3])
        self.assertEqual((waves.state['note'], waves.state['wires'], waves.state['wire']), ('', 1, 'zuid en west'))      # the shot stays on the screen
        file = waves.session; waves.new_card(); self.assertEqual(waves.state['wires'], 0); waves.session = None; waves.replay(file); self.assertEqual(waves.state['wires'], 0)

    def test_cards_are_kept_apart(self):
        raw = shots(board(sound([(1.2, 30, -12)], 3.0, loud=3)))[0]; file = Path(TMP.name) / 'session.jsonl'; waves.session = file; waves.shots.clear(); waves.state['card'] = 1
        self.addCleanup(lambda: (waves.shots.clear(), setattr(waves, 'session', None), waves.state.update(card=1)))
        for _ in range(2): waves.keep(dict(raw))
        waves.new_card(); waves.new_card()                  # twice without a shot is still one new card
        waves.keep(dict(raw))
        rows = [json.loads(l) for l in file.read_text().splitlines()]; kept = [r for r in rows if 'wave' in r]
        self.assertEqual([(r['card'], r['n']) for r in kept], [(1, 1), (1, 2), (2, 1)])
        self.assertEqual(kept[2]['wave'], raw['wave'])          # everything that was heard, for later
        s = waves.brief(); self.assertEqual([(v['card'], v['n'], v['status']) for v in s['shots']], [(1, 1, 'good'), (1, 2, 'good'), (2, 1, 'good')])
        self.assertLess(math.dist((s['shots'][2]['x'], s['shots'][2]['y']), (30, -12)), 2.5)
        waves.shots.clear(); waves.state['card'] = 1; waves.replay(file); self.assertEqual([(v['card'], v['n']) for v in waves.brief()['shots']], [(1, 1), (1, 2), (2, 1)])

    def test_shot_is_saved_even_when_it_can_not_be_worked_out(self):
        file = Path(TMP.name) / 'broken.jsonl'; waves.session = file; self.addCleanup(lambda: (waves.shots.clear(), waves.lost.clear(), setattr(waves, 'session', None)))
        raw = dict(nr=1, rate=RATE, before=960, wave=[[32767] * 10] * 4); waves.keep(raw)
        self.assertEqual(json.loads(file.read_text().splitlines()[0])['wave'], raw['wave']); self.assertIn('opgeslagen', waves.state['note'])

    def test_damaged_shot_takes_a_number(self):
        raw = shots(board(sound([(1.2, 30, -12)], 3.0, loud=3)))[0]; waves.session = Path(TMP.name) / 'damaged.jsonl'
        self.addCleanup(lambda: (waves.shots.clear(), waves.lost.clear(), setattr(waves, 'session', None), waves.state.update(card=1, note='')))
        waves.shots.clear(); waves.lost.clear(); waves.keep(dict(raw)); waves.damaged(); waves.keep(dict(raw)); self.assertEqual([v['n'] for v in waves.brief()['shots']], [1, 3])

    def test_spoken_words(self):
        self.assertEqual(waves.words(dict(n=3, status='good', x=12.4, y=-5.2)), 'Schot 3, goed. 12 rechts, 5 laag')
        self.assertEqual(waves.words(dict(n=4, status='fair', x=.2, y=.3)), 'Schot 4, matig. midden')
        self.assertEqual(waves.words(dict(n=5, status='bad', x=70, y=90)), 'Schot 5 gehoord, plek onduidelijk')

    def test_settings_are_checked(self):
        self.assertEqual(waves.checked(dict(SET, temp='7'))['temp'], 7.0)
        for wrong in ({'places': 'NNES'}, {'distance': [1, 2, 3]}, {'distance': [130, 130, 130, 'x']}, {'temp': 400}):
            with self.assertRaises(ValueError): waves.checked(dict(SET, **wrong))

if __name__ == '__main__': unittest.main()
