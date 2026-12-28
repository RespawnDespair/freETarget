#!/usr/bin/env python3
"""Plays recorded shots on the board (build.sh --playback) and checks that it measures them correctly.

Compared are the first edge of every microphone and every later pulse after more than 25 us of quiet. The
recordings already went through the 20 us hold of the firmware, so shorter gaps cannot come back identical.
"""
import argparse
import bisect
import glob
import json
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "shot_test"))
from shot_analysis import NAMES, judge_first  # noqa: E402

QUIET_US, TOLERANCE_US, TOLERANCE_MM = 25.0, 1.0, 0.5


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
    a, b = verdict(original, mapping), verdict(measured, mapping)
    if a["status"] != b["status"] or ("raw" in a) != ("raw" in b):
        problems.append(f"outcome {b['status']}, expected {a['status']}")
    elif a["status"] in ("good", "fair") and max(abs(a["x"] - b["x"]), abs(a["y"] - b["y"])) > TOLERANCE_MM:
        problems.append(f"position {b['x']}, {b['y']}, expected {a['x']}, {a['y']}")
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


def main():
    import serial
    p = argparse.ArgumentParser()
    p.add_argument("--count", type=int, default=200)
    p.add_argument("--port", default=next(iter(glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/cu.usbserial*")), None))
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
    print(hello, flush=True)

    shots = list(recordings())
    good = restarts = 0
    worst, stat, begin, longest = 0.0, {}, time.time(), {}
    for i in range(args.count):
        name, changes, mapping = shots[i % len(shots)]
        text = f"PLAY {len(changes)}\n" + " ".join(f"{t:.2f}:{s:X}" for t, s in changes) + "\n"
        port.write(text.encode())
        measured, problems, done = [], ["no answer"], False
        for line in lines(port, 12):
            if line.startswith(("HELLO", "starting", "Guru", "rst:")):
                restarts += line.startswith(("starting", "Guru"))
                problems = ["the board restarted: " + line]
                if line.startswith("HELLO"):
                    break
            elif line.startswith("NOTHING"):
                problems = [line]
                break
            elif line.startswith("STAT"):
                stat = dict(kv.split("=") for kv in line.split()[1:])
                for k in ("pause_ms", "save_ms", "judge_us"):
                    longest[k] = max(longest.get(k, 0), int(stat[k]))
                problems, error = compare(changes, measured, mapping) if measured else (["empty recording"], 0)
                if stat["pause_ok"] != "1":
                    problems.append("could not pause")
                worst, done = max(worst, error), True
                break
            elif ":" in line:
                measured += [[float(a), int(b, 16)] for a, b in (x.split(":") for x in line.split())]
        good += done and not problems
        if problems:
            print(f"{i + 1} {name}: {'; '.join(problems[:4])}", flush=True)
        if (i + 1) % 25 == 0:
            print(f"{good} of {i + 1}, {time.time() - begin:.0f} s, {stat}", flush=True)
    print(f"{good} of {args.count}, {restarts} restarts, worst time error {worst:.2f} us, longest {longest}, last {stat}")
    sys.exit(good != args.count or restarts > 0)


if __name__ == "__main__":
    main()
