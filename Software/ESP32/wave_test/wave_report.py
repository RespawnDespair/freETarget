"""Rekent de golven van wave_test uit: hoe hard is de inslag boven de drempel, hoe snel zwelt hij aan,
en hoe hard is de knal ervoor?

python3 wave_report.py [logbestand.jsonl] [--frame 100] [--stok -400]
Zonder bestand: het nieuwste uit shot_test/logs. --frame en --stok: hoeveel mm de twee INMP441 van het hart
van de kaart zitten (start.sh --inmp), van voren gezien: rechts is plus, links is min. Op gelijke hoogte, en elk
aan een andere kant, anders zit de ene in de weg voor de andere.
Schrijft een tabel en, naast het logbestand, een .html met de tekeningen.
"""
import argparse
import bisect
import html
import json
import math
import statistics
import sys
from pathlib import Path

LOGS = Path(__file__).resolve().parent.parent / "shot_test" / "logs"
LOW_MV, HIGH_MV = 60, 3000        # daarbuiten kan de microfoon of de ingang niet verder uitslaan


def crossings(t0, dt, v, level, sign):
    """Tijden waarop de golf voorbij `level` gaat, van de rust af (sign 1: naar beneden)."""
    out = []
    for i in range(1, len(v)):
        a, b = sign * (level - v[i - 1]), sign * (level - v[i])
        if a <= 0 < b:
            out.append(t0 + dt * (i - 1 + a / (a - b)))
    return out


def starts(changes, before, pin):
    """Begin van elke puls van één pin."""
    out, level = [], before >> pin & 1
    for t, s in changes:
        new = s >> pin & 1
        if new != level and new != before >> pin & 1:
            out.append(t)
        level = new
    return out


def match(t0, dt, v, rest, changes, before, only=None):
    """Zoekt welke D0 bij deze golf hoort, bij welk niveau hij omslaat en hoeveel de klokken schelen.
    Meer dan 24 us sta ik niet toe: dan past ook een microfoon die iets verder van het gat zit."""
    best = (0, None, None, 0.0)
    a, b = max(0, int((-500 - t0) / dt)), int((4000 - t0) / dt)
    part, at = v[a:b], t0 + a * dt
    edges = [[t for t in starts(changes, before, pin) if t < 3500][:40] for pin in range(4)]
    for level in range(1550, 1801, 10):
        c = crossings(at, dt, part, level, 1 if rest > level else -1)
        c = [t for i, t in enumerate(c) if i == 0 or t - c[i - 1] > 20]     # HOLD_US plakt pulsen aan elkaar
        if not c:
            continue
        for pin, e in enumerate(edges):
            if len(e) < 3 or only not in (None, pin):
                continue
            for lag in range(-24, 25, 3):
                d = []
                for t in e:
                    k = bisect.bisect(c, t + lag)
                    d.append(min(abs(t + lag - x) for x in c[max(0, k - 1):k + 1]))
                near = [x for x in d if x < 12]
                score = len(near) / max(len(e), len(c)) - (sum(near) / len(near) / 100 if near else 0)
                if score > best[0]:
                    best = (score, pin, level, float(lag))
    return best


def measure(wave, shot=None, which=0, only=None):
    """Alle getallen van één ingang. Uitslag = mV vanaf rust, in de richting van de drempel."""
    n = wave["pins"]
    v, dt, t0 = wave["mv"][which::n], wave["dt"] * n, wave["t0"] + which * wave["dt"]
    head = v[:max(1, int(10000 / dt))]
    rest = statistics.median(head)
    r = {"v": v, "dt": dt, "t0": t0, "rest": rest, "pin": None, "level": None, "lag": 0.0, "edges": []}
    if shot and which == 0:
        score, pin, level, lag = match(t0, dt, v, rest, shot["changes"], shot["before"], only)
        if score > .5:
            r.update(pin=pin, level=level, lag=lag, score=score, edges=starts(shot["changes"], shot["before"], pin))
    sign = 1 if rest > (r["level"] or 1650) else -1

    def part(a, b):
        return [sign * (rest - x) for x in v[max(0, int((a - t0) / dt)):max(0, int((b - t0) / dt))]] or [0]

    # De eerste flank kan van een andere microfoon zijn; de inslag begint hier dus tot 1 ms later.
    hit, early = part(-300, 2000), part(-40000, -1000)
    raw = v[max(0, int((-300 - t0) / dt)):int((2000 - t0) / dt)]
    top = max(hit)
    k = hit.index(top)
    first = next((i for i, x in enumerate(hit) if x > .1 * top), k)
    ups = crossings(0, dt, hit[first:first + int(600 / dt)], top * .2, -1)
    r.update(top=top, noise=statistics.pstdev(head), rise=(k - first) * dt,
             period=statistics.median([b - a for a, b in zip(ups, ups[1:])]) if len(ups) > 2 else None,
             early=max(map(abs, early)),
             clipped=min(raw) < LOW_MV if sign > 0 else max(raw) > HIGH_MV,
             far=max(raw) > HIGH_MV if sign > 0 else min(raw) < LOW_MV)
    if r["level"]:
        r["part"] = abs(rest - r["level"]) / top if top else None
    return r


Z = 13.0                          # hart van de microfoons achter de kaart, mm
KY = 130.0                        # van het hart van de kaart tot een KY-037, mm
FULL_DB = 120.0                   # INMP441: 94 dB geeft -26 dB onder vol, plus of min 3 dB


def loud(mics, shot, places):
    """Hoe hard was het bij elke INMP441? De verre voorspelt wat de nabije had moeten horen: bij twee keer
    zo dichtbij 6 dB harder. Komt de nabije daar niet aan, dan was het te hard voor hem."""
    hole = (0.0, 0.0)
    if shot and shot["result"]["status"] in ("good", "fair"):
        hole = shot["result"]["x"], shot["result"]["y"]
    out, dt = [], mics["dt"] * 2
    for side in (0, 1):
        v, t0 = [x / 32768 for x in mics["mv"][side::2]], mics["t0"]
        m = {"v": [1650 + 1600 * x for x in v], "dt": dt, "t0": t0, "level": None, "edges": [], "lag": 0.0,
             "dist": math.sqrt((places[side] - hole[0]) ** 2 + hole[1] ** 2 + Z * Z)}
        a = max(0, int((-300 - t0) / dt))
        hit, still = v[a:a + int(6000 / dt)], v[:int(10000 / dt)]
        m["there"] = max(v) - min(v) > 1e-4
        if m["there"]:
            mid = statistics.fmean(still)
            hit = [abs(x - mid) for x in hit]
            top = max(hit)
            same = [abs(x - top) < .01 * top for x in hit]
            m.update(top=top, db=FULL_DB + 20 * math.log10(max(top, 1e-5)),
                     noise=FULL_DB + 20 * math.log10(max(statistics.pstdev(still) * math.sqrt(2), 1e-5)),
                     at=t0 + dt * (a + next(i for i, x in enumerate(hit) if x > .2 * top)),
                     full=top > .97 or (top > .2 and any(all(same[i:i + 4]) for i in range(len(same)))))
        out.append(m)
    near, far = out
    if near["there"] and far["there"]:
        near["expected"] = far["db"] + 20 * math.log10(far["dist"] / near["dist"])
        far["apart"] = (far["at"] - near["at"]) * .335
    best = far if far["there"] else near
    if best["there"]:                           # hoe hard is het dan bij een KY-037 op het frame?
        best["ky"] = best["db"] + 20 * math.log10(best["dist"] / math.hypot(KY, Z))
    return near, far


def plot(r, a, b, title, ticks=((0, "0 V"), (1000, "1 V"), (2000, "2 V"), (3000, "3 V"))):
    v, dt, t0 = r["v"], r["dt"], r["t0"]
    i, j = max(0, int((a - t0) / dt)), min(len(v), int((b - t0) / dt) + 1)
    x, y = (lambda t: 40 + 900 * (t - a) / (b - a)), (lambda mv: 170 - mv * 160 / 3300)
    step = max(1, (j - i) // 900)
    pts = []
    for k in range(i, j, step):                 # per beeldpunt het laagste en het hoogste
        q = v[k:min(j, k + step)]
        pts += [(k, q[0])] if step == 1 else [(k, min(q)), (k, max(q))]
    line = " ".join(f"{x(t0 + k * dt):.1f},{y(m):.1f}" for k, m in pts)
    s = f'<h3>{html.escape(title)}</h3><svg viewBox="0 0 950 195" role="img" aria-label="{html.escape(title)}">'
    for mv, label in ticks:
        s += f'<line x1="40" x2="940" y1="{y(mv):.0f}" y2="{y(mv):.0f}" class="g"/><text x="2" y="{y(mv) + 4:.0f}">{label}</text>'
    for q in range(6):
        t = a + (b - a) * q / 5
        s += f'<text x="{x(t):.0f}" y="190" text-anchor="{("start", "middle", "end")[(q > 0) + (q == 5)]}">{t / 1000:.1f} ms</text>'
    if r["level"]:
        s += f'<line x1="40" x2="940" y1="{y(r["level"]):.1f}" y2="{y(r["level"]):.1f}" class="d"/>'
    s += "".join(f'<line x1="{x(t + r["lag"]):.1f}" x2="{x(t + r["lag"]):.1f}" y1="8" y2="16" class="e"/>'
                 for t in r["edges"] if a <= t + r["lag"] <= b)
    return s + f'<polyline points="{line}" class="w"/></svg>'


def load(path):
    waves, shot = [], None
    for text in Path(path).read_text().splitlines():
        e = json.loads(text)
        if e["kind"] == "shot":
            shot = e
        elif e["kind"] == "mics" and waves and waves[-1][0]["board"] == e["board"]:
            waves[-1][0]["mics"] = e
        elif e["kind"] == "wave":
            waves.append((e, shot if shot and e["board"] and shot.get("board") == e["board"] else None))
    return waves


def table(waves, places, page):
    """Het deel over de INMP441's."""
    print("\nINMP441  plek   hardste   zonder overbelasting  ruis     oordeel")
    guess = []
    for wave, shot in waves:
        if "mics" not in wave:
            continue
        near, far = loud(wave["mics"], shot, places)
        name = str(wave["board"] or "zacht")
        for m, place in ((near, "frame"), (far, "stok")):
            if not m["there"]:
                print(f"{name:8} {place:6} niet aangesloten")
                continue
            note = ["overbelast: afgekapt" if m["full"] else "niet afgekapt"]
            if "expected" in m:
                short = m["expected"] - m["db"]
                if far["full"]:
                    note.append("de verre is ook afgekapt, zet hem verder weg")
                elif short > 4:
                    note.append(f"{short:.0f} dB minder dan de verre voorspelt")
                elif short < -4:
                    note.append(f"{-short:.0f} dB meer dan de verre voorspelt: klopt de plek?")
                else:
                    note.append("klopt met de verre")
            if "apart" in m and wave["board"]:
                note.append(f"volgens het geluid {m['apart']:.0f} mm verder dan het frame, opgegeven {far['dist'] - near['dist']:.0f}")
            if m["noise"] > 80:
                note.append("veel ruis: draad of lawaai?")
            if "ky" in m and wave["board"]:
                guess.append((m["ky"], m["full"]))
            print(f"{name:8} {place:6} {m['db']:5.0f} dB " + (f"{m['expected']:12.0f} dB" if "expected" in m else " " * 15)
                  + f" {m['noise']:14.0f} dB  " + "; ".join(note))
            page.append(plot(m, -500, 4500, f"Schot {name}, INMP441 op {'het ' if place == 'frame' else 'de '}{place}",
                             ((50, "-120 dB"), (1650, "stil"), (3250, "120 dB"))))
    if guess:
        print(f"\nBij een microfoon op het frame ({KY:.0f} mm van het hart) is de inslag "
              + ("minstens " if any(f for _, f in guess) else "ongeveer ")
              + f"{min(g for g, _ in guess):.0f} tot {max(g for g, _ in guess):.0f} dB, op 3 dB na. Boven 20 kHz hoort de INMP441 niets.")


def wired(waves):
    """De pin die over alle schoten samen het best bij A0 past; de draad zit de hele reeks op één microfoon."""
    votes = [r["pin"] for r in (measure(w, s) for w, s in waves if s) if r["pin"] is not None]
    return statistics.mode(votes) if votes else None


def main(path, places=(100.0, -400.0)):
    page = ["<!doctype html><meta charset=utf-8><title>Golven</title><style>body{font:15px system-ui;max-width:1000px;margin:2em auto;"
            "color:#222;background:#fff}svg{width:100%}text{font-size:11px;fill:#555}.g{stroke:#ddd}.d{stroke:#c33;stroke-dasharray:5 4}"
            ".e{stroke:#c33;stroke-width:1.5}.w{fill:none;stroke:#157;stroke-width:1.2}</style><h1>Golven</h1>"
            "<p>Blauw: spanning op A0. Rode streeplijn: niveau waar D0 omslaat. Rode streepjes: pulsen van D0.</p>"]
    print("schot    kaart  rust   top    drempel  deel v.d. top  aanzwellen  golf    knal ervoor  D0-pin   opmerking")
    waves = load(path)
    pin = wired(waves)
    for wave, shot in waves:
        for which in range(wave["pins"]):
            r = measure(wave, shot, which, pin)
            name = (f"{wave['board']}" if wave["board"] else "zacht") + ("" if which == 0 else " frame")
            note = "; ".join(q for q, on in (("afgekapt: harder dan te meten", r["clipped"]), ("terugslag afgekapt", r["far"]), (f"{wave['errors']} metingen in de war", wave["errors"]),
                                             ("geen D0 bij deze golf gevonden", shot and which == 0 and r["pin"] is None)) if on)
            print(f"{name:8} {wave['card']:>4} {r['rest']:6.0f} {r['top']:6.0f} "
                  + (f"{abs(r['rest'] - r['level']):8.0f} {r['part']:12.0%}  " if r["level"] else " " * 23)
                  + f"{r['rise']:9.0f} us " + (f"{r['period']:4.0f} us" if r["period"] else "      -")
                  + f" {r['early']:8.0f} mV   " + (f"GPIO {4 + r['pin']}" if r["pin"] is not None else "-     ") + f"   {note}")
            result = shot["result"]["status"] if shot else "geen D0"
            page.append(f"<h2>Schot {html.escape(name)}, kaart {wave['card']} ({result})</h2>")
            page.append(plot(r, r["t0"], r["t0"] + r["dt"] * (len(r["v"]) - 1), "Alles"))
            page.append(plot(r, -200, 1500, "De inslag"))
    if not waves:
        sys.exit("Geen golven in " + str(path))
    if any("mics" in w for w, _ in waves):
        table(waves, places, page)
    out = Path(path).with_suffix(".html")
    out.write_text("\n".join(page))
    print("\nmV vanaf rust, tenzij anders vermeld. Tekeningen:", out)


if __name__ == "__main__":
    logs = sorted(LOGS.glob("shots_*.jsonl"))
    p = argparse.ArgumentParser()
    p.add_argument("log", nargs="?")
    p.add_argument("--frame", type=float, default=100.0)
    p.add_argument("--stok", type=float, default=-400.0)
    a = p.parse_args()
    if not a.log and not logs:
        sys.exit("Nog geen logbestand")
    main(a.log or logs[-1], (a.frame, a.stok))
