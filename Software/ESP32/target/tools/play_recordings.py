#!/usr/bin/env python3
"""Plays recorded shots on the board (build.sh --playback) and checks that it measures them correctly.

Compared are the first edge of every microphone and every later pulse after more than 25 us of quiet. The
recordings already went through the 20 us hold of the firmware and now go through it again, so shorter gaps
disappear. That can change the outcome too (6 of the 56 recordings), so the outcome is compared with that of the
recording after a calculated second hold.
"""
import argparse
import bisect
import glob
import json
import re
import sys
import threading
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "shot_test"))
from shot_analysis import NAMES, judge_first  # noqa: E402

QUIET_US, TOLERANCE_US, TOLERANCE_MM = 25.0, 1.0, 0.5
CHANGES = re.compile(r"\d+\.\d\d:[0-9A-F]( \d+\.\d\d:[0-9A-F])*")


def starts(changes):
    """Per pin: the start of every pulse that follows more than QUIET_US of quiet, relative to the first change."""
    out = []
    for pin in range(4):
        level, fell, pulses = 0, None, []
        for t, state in changes:
            now = state >> pin & 1
            if now and not level and (fell is None or t - fell > QUIET_US):
                pulses.append(t - changes[0][0])
            if level and not now:
                fell = t
            level = now
        out.append(pulses)
    return out


def verdict(changes, mapping):
    def remap(s):
        return sum((s >> i & 1) << NAMES.index(n) for i, n in enumerate(mapping))
    t0 = changes[0][0]
    return judge_first([[t - t0, remap(s)] for t, s in changes], 0, 6.0)


def hold(changes, us):
    """What the firmware makes of these changes: an output is low again only after us without a pulse."""
    events = []
    for pin in range(4):
        level, fell = 0, None
        for t, state in changes:
            now = state >> pin & 1
            if now and not level:
                if fell is None or t - fell >= us:
                    events += [(fell + us, pin, 0)] if fell is not None else []
                    events.append((t, pin, 1))
                fell = None
            if level and not now:
                fell = t
            level = now
        if fell is not None:
            events.append((fell + us, pin, 0))
    state, out = 0, []
    for t, pin, level in sorted(events):
        state = state | 1 << pin if level else state & ~(1 << pin)
        out.append([t, state])
    return out


def compare(original, measured, mapping):
    """List of differences, and the largest time error in us."""
    problems, worst = [], 0.0
    for pin, (wanted, got) in enumerate(zip(starts(original), starts(measured))):
        every = [t - measured[0][0] for t, s, p in zip([c[0] for c in measured], [c[1] for c in measured],
                                                       [0] + [c[1] for c in measured]) if s >> pin & 1 and not p >> pin & 1]
        if wanted and (not got or abs(got[0] - wanted[0]) > TOLERANCE_US):
            problems.append(f"pin {pin}: first edge {got[0] if got else None}, expected {wanted[0]}")
        for t in wanted:
            i = bisect.bisect(every, t)
            error = min((abs(every[j] - t) for j in (i - 1, i) if 0 <= j < len(every)), default=1e9)
            worst = max(worst, error)
            if error > TOLERANCE_US:
                problems.append(f"pin {pin}: pulse at {t:.2f} is off by {error:.2f} us")
    b, wrong = verdict(measured, mapping), []
    for us in (20.0, 19.5, 20.5):       # a gap of almost exactly 20 us may go either way
        a = verdict(hold(original, us), mapping)
        if a["status"] != b["status"] or ("raw" in a) != ("raw" in b):
            wrong.append(f"outcome {b['status']}, expected {a['status']}")
        elif a["status"] in ("good", "fair") and max(abs(a["x"] - b["x"]), abs(a["y"] - b["y"])) > TOLERANCE_MM:
            wrong.append(f"position {b['x']}, {b['y']}, expected {a['x']}, {a['y']}")
        else:
            wrong = []
            break
    problems += wrong[:1]
    return problems, worst


def recordings():
    for path in sorted((HERE.parent / "tests" / "recordings").glob("20261228_*.jsonl")):
        for number, line in enumerate(path.read_text().splitlines(), 1):
            shot = json.loads(line)
            if shot.get("changes") and shot["before"] == 0:
                yield f"{path.stem}:{number}", shot["changes"], shot["mapping"]


def lines(port, seconds):
    end = time.time() + seconds
    while time.time() < end:
        line = port.readline().decode(errors="replace").strip()
        if line:
            yield line


def send(port, changes):
    """Sends a recording in pieces; returns how often it had to start again, or None if it never arrived."""
    tokens = [str(len(changes))] + [f"{t:.2f}:{s:X}" for t, s in changes]
    total = 0
    for c in "".join(tokens).encode():
        total = (total * 31 + c) & 0xFFFFFFFF
    for attempt in range(5):
        port.reset_input_buffer()
        port.write(f"PLAY {tokens[0]}\n".encode())
        ok = True
        for i in range(1, len(tokens), 32):
            part = tokens[i:i + 32]
            port.write((" ".join(part) + "\n").encode())
            if len(part) == 32:
                ok = next((s == "+" for s in lines(port, 3) if s in ("+", "RESEND")), False)
                if not ok:
                    break
        if ok:
            port.write(f"{total:X}\n".encode())
            return attempt
        time.sleep(1.5)                 # the board gives up waiting after 1 s
    return None


def outcome(r):
    if r["status"] == "fair":
        return "corrected" if "raw" in r else "uncertain"
    return {"good": "hit", "bad": "none", "noise": "ignored"}[r["status"]]


def get(address, path):
    with urllib.request.urlopen(f"http://{address}{path}", timeout=5) as r:
        return json.load(r)


def act(address, do, **more):
    request = urllib.request.Request(f"http://{address}/api/action", json.dumps({"do": do, **more}).encode())
    with urllib.request.urlopen(request, timeout=5) as r:
        return json.load(r)


def card(state):
    return next(s for s in state["shooters"] if s["id"] == state["active"])["card"]


def on_the_page(address, measured, mapping, before):
    """Does the page show what the reference makes of the same recording?"""
    a, shots = verdict(measured, mapping), card(get(address, "/api/state"))["shots"]
    if outcome(a) == "ignored":
        return [] if len(shots) == before else ["a sound of one microphone became a shot"]
    if len(shots) != before + 1:
        return [f"{len(shots)} shots on the page, expected {before + 1}"]
    b = shots[-1]
    if b["outcome"] != outcome(a):
        return [f"the page says {b['outcome']}, expected {outcome(a)}"]
    if b["outcome"] != "none" and max(abs(a["x"] - b["x"]), abs(a["y"] - b["y"])) > 0.15:
        return [f"the page says {b['x']}, {b['y']}, expected {a['x']}, {a['y']}"]
    return []


def visit(address, pages):
    """A visitor that keeps loading the complete state, five times a second: busier than a phone with the page open."""
    while True:
        try:
            pages["good" if "shooters" in get(address, "/api/state") else "bad"] += 1
        except (OSError, ValueError):
            pages["bad"] += 1
        time.sleep(0.2)


def main():
    import serial
    p = argparse.ArgumentParser()
    p.add_argument("--count", type=int, default=200)
    p.add_argument("--port", default=next(iter(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/cu.usbserial*")), None))
    p.add_argument("--only", help="play one recording, for example 20261228_series1:12")
    p.add_argument("--visitors", type=int, default=4, help="load the state this many times at once")
    p.add_argument("--keep", action="store_true", help="leave the shots on the target, to look at the page")
    args = p.parse_args()
    port = serial.Serial(args.port, 921600, timeout=0.5)
    hello = None
    for _ in range(15):
        port.write(b"\nHELLO\n")
        hello = next((s for s in lines(port, 2) if s.startswith("HELLO")), None)
        if hello:
            break
    if not hello:
        sys.exit("no answer from the board")
    for _ in lines(port, 1.5):          # answers to earlier questions
        pass
    print(hello, flush=True)
    address, pages = hello.split("address=")[1], {"good": 0, "bad": 0}
    shots = [r for r in recordings() if args.only in (None, r[0])]

    first = get(address, "/api/state")
    if card(first)["shots"]:
        sys.exit("there are shots on the open card: finish it first")
    old = {c["id"] for c in get(address, "/api/history")}
    act(address, "set", TEMPERATURE=6, MIC_ORDER=shots[0][2])
    act(address, "magazine", size=0)            # nobody takes turns here
    act(address, "start")
    for _ in range(args.visitors):
        threading.Thread(target=visit, args=(address, pages), daemon=True).start()

    good = resent = on_card = 0
    worst, stat, begin, longest = 0.0, {}, time.time(), {}
    try:
        for i in range(args.count):
            name, changes, mapping = shots[i % len(shots)]
            if on_card >= 10 and not args.keep:
                act(address, "new_card", card=card(first)["id"])
            on_card = len(card(get(address, "/api/state"))["shots"])
            resent += send(port, changes) or 0
            measured, problems, done = [], ["no answer"], False
            for line in lines(port, 12):
                if line == "RESEND":        # the sum was wrong
                    resent += 1 + (send(port, changes) or 0)
                elif line.startswith("NOTHING"):
                    problems = [line]
                    break
                elif line.startswith("STAT"):
                    stat = dict(kv.split("=") for kv in line.split()[1:])
                    for k in ("shown_ms", "deaf_ms", "look_ns", "gap_us"):
                        longest[k] = max(longest.get(k, 0), int(stat[k]))
                    problems, error = compare(changes, measured, mapping) if measured else (["empty recording"], 0)
                    if int(stat["look_ns"]) > 1000:
                        problems.append(f"did not look for {stat['look_ns']} ns")
                    if int(stat["shown_ms"]) > 500:        # the page looks twice a second; together at most 1 s
                        problems.append(f"on the page after {stat['shown_ms']} ms")
                    if measured:
                        problems += on_the_page(address, measured, mapping, on_card)
                    worst, done = max(worst, error), True
                    break
                elif CHANGES.fullmatch(line):
                    measured += [[float(a), int(b, 16)] for a, b in (x.split(":") for x in line.split())]
                elif not line.startswith(("SHOT", "END", "+")):
                    print(f"{i + 1} the board says: {line[:300]!r}", flush=True)
            good += done and not problems
            if problems:
                print(f"{i + 1} {name}: {'; '.join(problems[:4])}", flush=True)
            if (i + 1) % 25 == 0:
                print(f"{good} of {i + 1}, {time.time() - begin:.0f} s, {stat}", flush=True)
        restarts = get(address, "/api/mics")["restarts"] - int(re.search(r"restarts=(\d+)", hello)[1])
        print(f"{good} of {args.count}, {restarts} restarts, worst time error {worst:.2f} us, pages {pages}, sent again {resent}, longest {longest}")
    finally:
        if not args.keep:
            act(address, "new_card", card=card(first)["id"])
            for c in get(address, "/api/history"):
                if c["id"] not in old:
                    act(address, "history_delete", id=c["id"])
            act(address, "set", TEMPERATURE=first["settings"]["TEMPERATURE"], MIC_ORDER=first["settings"]["MIC_ORDER"])
            act(address, "magazine", size=first["magazine"])
            if first["mode"] == "stopped":
                act(address, "stop")
    sys.exit(good != args.count or restarts > 0)


if __name__ == "__main__":
    main()
