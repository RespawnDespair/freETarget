"""python -m pytest tests (needs numpy)"""
import json, pathlib, sys
import numpy as np
import pytest
ROOT = pathlib.Path(__file__).parent.parent
sys.path.insert(0, str(ROOT))
import claps

def made_up(delay, gain, rng):
    t = np.arange(1440) / 48 - 8 - delay
    x = np.where(t > 0, np.minimum(t / .06, 1) * np.sin(2 * np.pi * 1.9 * t + .5) * np.exp(-np.maximum(t, 0) / 1.1), 0)
    return (x * gain * .5 * claps.FULL + rng.normal(0, 1500, 1440)).astype(int)

@pytest.mark.parametrize('ms', [-1.17, -.5, 0, .5, 1.17])
def test_known_delay(ms):
    rng = np.random.default_rng(1)
    c = claps.analyse(made_up(max(0, -ms), 1, rng), made_up(max(0, ms), .7, rng), 48000, 384)
    assert abs(c['ms'] - ms) < .02

def recorded(name):
    for c in json.loads((ROOT / 'recordings' / name).read_text()):
        yield c['place'], claps.analyse(*([v / 100 * claps.FULL for v in w] for w in c['wave']), c['rate'], c['before'])

def test_recorded_beyond_L():                      # 36 cm apart, not quite in line
    cm = [c['cm'] for _, c in recorded('20261230_beyond_L.json')]
    assert len(cm) == 15 and 28 < min(cm) and max(cm) < 36

def test_recorded_middle():                        # the three beyond R are not reliable, see README
    cm = [c['cm'] for place, c in recorded('20261230_beyond_R_and_middle.json') if place == 'middle']
    assert len(cm) == 3 and max(map(abs, cm)) < 3
