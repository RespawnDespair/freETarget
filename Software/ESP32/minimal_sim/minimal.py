"""Meetmethode van freETarget minimalist (Stoeckli) nagebouwd in Python.

Bron: Software/Arduino/freETarget (timer.ino, gpio.ino, compute_hit.ino).
Per microfoon telt alleen de eerste flank na het scherpzetten. De firmware wacht
daarna ongeveer 1 ms op de andere drie en blijft 500 ms doof.
Assen: van voren gezien, x naar rechts, y omhoog, mm. N = linksboven, dan met de klok mee.
"""
import functools
import math
import random

NAMES = "NESW"
WINDOW_US = 1000        # isr_timer = 230 / 0,30 / 1000 + 1 = 1 tik van 1 ms


def speed(temp_c):
    return 331.3 * math.sqrt(1 + temp_c / 273.15)


def first_edges(changes, before, corners, rising, start=0, min_width=0):
    """Eerste flank per hoek vanaf `start`. `corners[i]` = hoek van ingang i.
    min_width: tel alleen pulsen van minstens zoveel us (bootst een hogere drempel na)."""
    found = {}
    for i, corner in enumerate(corners):
        level, on = before >> i & 1, None
        for t, state in list(changes) + [[math.inf, before]]:
            new = state >> i & 1
            if new == level:
                continue
            level = new
            if new:
                on = t
            elif on is not None and on >= start and t - on >= min_width:
                found[corner] = on if rising else t
                break
    found = {n: t for n, t in found.items() if t < math.inf}
    if found:
        t0 = min(found.values())
        found = {n: t for n, t in found.items() if t - t0 <= WINDOW_US}
    return found


def compute_hit(times_us, c, sensor=260.0, z=13.0):
    """compute_hit() uit de firmware, in mm in plaats van kloktikken.
    De doppler-correctie is weggelaten: die rondt bij deze maten af op 0 tikken."""
    r = sensor / 2
    pos = [(0, r), (r, 0), (0, -r), (-r, 0)]
    t0 = min(times_us.values())
    b = [(times_us[n] - t0) * c / 1000 for n in NAMES]
    first = b.index(0)
    side = r * math.sqrt(2)
    est, x, y = r, 0.0, 0.0
    for _ in range(21):
        xs = ys = 0.0
        for i in range(4):
            ae = math.sqrt(max((b[(i + 1) % 4] + est) ** 2 - z * z, 0))
            be = math.sqrt(max((b[i] + est) ** 2 - z * z, 1e-9))
            cos_a = (ae * ae - be * be - side * side) / (-2 * be * side)
            a = 0.0 if ae + be < side else math.acos(max(-1, min(1, cos_a)))
            px, py = pos[i]
            q = math.pi / 4
            if i == 0:
                px, py = px + be * math.sin(q - a), py - be * math.cos(q - a)
            elif i == 1:
                px, py = px - be * math.cos(a - q), py + be * math.sin(a - q)
            elif i == 2:
                px, py = px - be * math.cos(a + q), py + be * math.sin(a + q)
            else:
                px, py = px + be * math.cos(q - a), py + be * math.sin(q - a)
            xs, ys = xs + px, ys + py
        x, y, old = xs / 4, ys / 4, est
        est = math.dist(pos[first], (x, y))
        if abs(old - est) <= 0.00002:
            break
    h = math.sqrt(0.5)                      # ANGLE = 45: N staat linksboven
    return h * (x - y), h * (x + y)


@functools.lru_cache(None)
def _peaks(rise, sign, freq):
    """Lopend maximum van de golf (piek 1) per us: het geluid zwelt aan in `rise` ms."""
    out, top = [], 0.0
    for t in range(4000):
        ms = t / 1000
        s = sign * math.sin(2 * math.pi * freq * ms) * (1 - math.exp(-ms / rise))
        top = max(top, s)
        out.append(top)
    return out


def simulate(hole, ratio, rise, spread_db, seed, sign=1, freq=8.0, c=335.4,
             sensor=260.0, z=13.0):
    """Eén schot. ratio = piek van het geluid op 130 mm gedeeld door de drempel;
    spread_db = verschil in gevoeligheid tussen de microfoons (standaardafwijking)."""
    rng = random.Random(seed)
    r = sensor / 2 / math.sqrt(2)
    mics = {"N": (-r, r), "E": (r, r), "S": (r, -r), "W": (-r, -r)}
    wave, times = _peaks(rise, sign, freq), {}
    for n, p in mics.items():
        d = math.hypot(math.dist(hole, p), z)
        level = 1 / (ratio * 130 / d * 10 ** (rng.gauss(0, spread_db) / 20))
        lag = next((t for t, v in enumerate(wave) if v >= level), None)
        if lag is None:
            return None
        times[n] = d / c * 1000 + lag
    if max(times.values()) - min(times.values()) > WINDOW_US:
        return None
    return compute_hit(times, c, sensor, z)
