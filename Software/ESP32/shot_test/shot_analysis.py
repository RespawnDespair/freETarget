"""Beoordeelt één opname van shot_test.ino: welk geluid is de inslag, waar was hij, klopt de meting?

Vier microfoons geven drie tijdverschillen, de plek heeft er twee nodig. De derde is de controle:
waar het schot ook valt, bij een goede meting passen alle vier de afstanden op één punt.
Assen: van voren gezien, x naar rechts, y omhoog, mm vanaf het hart van het frame.
"""
import math

NAMES = "NESW"
A = 130.0 / math.sqrt(2)                      # proefframe: diagonaal 260
MICS = {"N": (-A, A), "E": (A, A), "S": (A, -A), "W": (-A, -A)}
Z = 13.0                                      # kaart -> hart van de kapsels
WINDOW = 65.0                                 # halve opening van het frame
GAP_US = 400.0                                # langere stilte dan dit = een nieuwe reeks
MIN_PULSES = 8
SPREAD_US = 1100.0                            # langer kan één geluid niet over het frame doen
# Zit één microfoon e mm fout, dan is de afwijking e/4: goed = tot 6 mm, matig = tot 16 mm,
# een overgeslagen golf (30 mm of meer) wordt afgekeurd.
GOOD_MM, FAIR_MM = 1.5, 4.0
# Eén microfoon slaat soms al om op een zwak geluid vlak voor de inslag (gemeten 28 december
# 2026: 60 tot 235 us te vroeg, bij 4 van 11 schoten). Een van zijn volgende pulsen is dan de echte.
EARLY_US, EARLY_PULSES = 300.0, 4


def speed(temp_c):
    return (331.3 + 0.606 * temp_c) / 1000.0  # mm per microseconde


def pulses(changes, before):
    """Per microfoon het begin van elke puls (uitgang weg van zijn ruststand)."""
    out = {}
    for bit, name in enumerate(NAMES):
        idle = level = before >> bit & 1
        out[name] = []
        for t, state in changes:
            new = state >> bit & 1
            if new != level and new != idle:
                out[name].append(t)
            level = new
    return out


def bursts(starts):
    """Dichte reeksen pulsen: [(begin, aantal)]. De knal van de buks geeft hier alleen losse pulsen,
    de inslag een aaneengesloten reeks van honderden (gemeten 27 december 2026)."""
    runs = []
    for t in starts:
        if runs and t - runs[-1][-1] <= GAP_US:
            runs[-1].append(t)
        else:
            runs.append([t])
    return [(r[0], len(r)) for r in runs if len(r) >= MIN_PULSES]


def sounds(changes, before):
    """Groepeert de reeksen tot geluiden: [{'t':…, 'mics':{naam: tijd}, 'edges': aantal pulsen}]."""
    p = pulses(changes, before)
    found = []
    for t, name, count in sorted((t, n, c) for n in NAMES for t, c in bursts(p[n])):
        if found and t - found[-1]["t"] <= SPREAD_US:
            if name not in found[-1]["mics"]:
                found[-1]["mics"][name] = t
            found[-1]["edges"] += count
        else:
            found.append({"t": t, "mics": {name: t}, "edges": count})
    return found


def ranges(x, y):
    return [math.sqrt((x - MICS[n][0]) ** 2 + (y - MICS[n][1]) ** 2 + Z * Z) for n in NAMES]


def locate(times, c):
    """Kleinste kwadraten: plek (x, y) en de resterende afwijking per microfoon in mm (rms)."""
    d = [times[n] * c for n in NAMES]

    def cost(x, y):
        e = [a - b for a, b in zip(d, ranges(x, y))]
        m = sum(e) / 4
        return sum((v - m) ** 2 for v in e)

    x, y, step = 0.0, 0.0, 64.0
    best = cost(x, y)
    while step > 0.01:
        options = [(cost(x + i * step, y + j * step), x + i * step, y + j * step)
                   for i in (-1, 0, 1) for j in (-1, 0, 1)]
        b, bx, by = min(options)
        if b < best - 1e-12 and max(abs(bx), abs(by)) < 400:
            best, x, y = b, bx, by
        else:
            step /= 2
    return x, y, math.sqrt(best / 4)


def judge(changes, before, temp_c=5.0):
    c = speed(temp_c)
    found = sounds(changes, before)
    full = [s for s in found if len(s["mics"]) == 4]
    r = {"sounds": [{"t_ms": round(s["t"] / 1000, 2), "mics": "".join(n for n in NAMES if n in s["mics"]),
                     "edges": s["edges"]} for s in found],
         "heard": "".join(n for n in NAMES if pulses(changes, before)[n])}
    if not full:
        heard = {n for s in found for n in s["mics"]}
        r.update(status="noise" if len(heard) <= 1 else "bad", missing="".join(n for n in NAMES if n not in heard),
                 reason="niet alle vier de microfoons hoorden hetzelfde geluid")
        return r
    for s in full:                              # elk volledig geluid doorrekenen; het luidste telt
        s["fit"] = locate(s["mics"], c)
    hit = max(full, key=lambda s: s["edges"])
    x, y, res = hit["fit"]
    r.update(x=round(x, 1), y=round(y, 1), residual=round(res, 2), t_ms=round(hit["t"] / 1000, 2),
             times={n: round(hit["mics"][n] - hit["t"], 2) for n in NAMES}, missing="",
             candidates=[{"t_ms": round(s["t"] / 1000, 2), "x": round(s["fit"][0], 1), "y": round(s["fit"][1], 1),
                          "residual": round(s["fit"][2], 2), "edges": s["edges"]} for s in full])
    r.update(verdict(x, y, res))
    return r


def verdict(x, y, res):
    if max(abs(x), abs(y)) > WINDOW + 10:
        return {"status": "bad", "reason": "berekende plek ligt buiten de opening"}
    if res <= GOOD_MM:
        return {"status": "good", "reason": "de vier microfoons zijn het eens"}
    if res <= FAIR_MM:
        return {"status": "fair", "reason": "de microfoons wijken wat af, de plek kan een centimeter schelen"}
    return {"status": "bad", "reason": "de microfoons spreken elkaar tegen"}


def repairs(p, c):
    """Alle kloppende uitkomsten als precies één microfoon te vroeg afging en een latere puls van hem de echte is."""
    first = {n: p[n][0] for n in NAMES}
    out = []
    for n in NAMES:
        for t in p[n][1:EARLY_PULSES + 1]:
            if t - first[n] > EARLY_US:
                break
            x, y, res = locate({**first, n: t}, c)
            if res <= GOOD_MM and max(abs(x), abs(y)) <= WINDOW:
                out.append({"early": n, "by_us": round(t - first[n], 1), "x": round(x, 1), "y": round(y, 1), "residual": round(res, 2)})
    return sorted(out, key=lambda r: r["residual"])


def repair(p, c):
    """De enige kloppende reparatie, of None. Wijzen twee microfoons elk een andere plek aan, dan niet gokken."""
    found = repairs(p, c)
    if not found or any(math.dist((r["x"], r["y"]), (found[0]["x"], found[0]["y"])) > 5 for r in found[1:]):
        return None
    return found[0]


def judge_first(changes, before, temp_c=5.0):
    """Zoals de minimalist: de eerste flank per microfoon is het schot, er wordt niet gekozen.
    Meldt met early_ms als er een geluid aan het hardste voorafging: dan staan de potmeters te gevoelig."""
    p = pulses(changes, before)
    start = min((v[0] for v in p.values() if v), default=0.0)
    times = {n: p[n][0] for n in NAMES if p[n] and p[n][0] - start <= SPREAD_US}
    found = sounds(changes, before)
    loud = max(found, key=lambda s: s["edges"], default=None)
    early = loud["t"] - start if loud else 0.0
    r = {"sounds": [{"t_ms": round(s["t"] / 1000, 2), "mics": "".join(n for n in NAMES if n in s["mics"]),
                     "edges": s["edges"]} for s in found],
         "heard": "".join(n for n in NAMES if p[n]), "missing": "".join(n for n in NAMES if n not in times),
         "times": {n: round(t - start, 2) for n, t in times.items()},
         "early_ms": round(early / 1000, 2) if early > SPREAD_US else None}
    if len(times) == 4:
        x, y, res = locate(times, speed(temp_c))
        r.update(x=round(x, 1), y=round(y, 1), residual=round(res, 2), early=None, **verdict(x, y, res))
        fix = repair(p, speed(temp_c)) if res > GOOD_MM else None
        if fix:
            r.update(raw={k: r[k] for k in ("x", "y", "residual")}, status="fair",
                     reason="één microfoon was te vroeg, dat is rechtgezet", **fix)
    else:
        r.update(status="noise" if len(r["heard"]) <= 1 else "bad",
                 reason="niet alle vier de microfoons hoorden het eerste geluid")
    if r["early_ms"] and r["status"] != "noise":
        r.update(status="bad", reason=f"te gevoelig: {r['early_ms']:.1f} ms voor het hardste geluid ging er al iets af".replace(".", ",", 1))
    return r
