#!/usr/bin/env python3
"""Writes expected.jsonl: what shot_analysis.py, the reference, makes of every recording. --check only compares."""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "shot_test"))
from shot_analysis import NAMES, judge_first  # noqa: E402

TEMP_C = 6.0


def remap(state, mapping):
    return sum((state >> i & 1) << NAMES.index(name) for i, name in enumerate(mapping))


def outcome(r):
    if r["status"] == "fair":
        return "corrected" if "raw" in r else "uncertain"
    return {"good": "hit", "bad": "none", "noise": "ignored"}[r["status"]]


def reason(r):
    if r["status"] != "bad":
        return "ok"
    if r["early_ms"]:
        return "too_sensitive"
    if r["missing"]:
        return "missing_mic"
    return "outside" if "buiten" in r["reason"] else "disagree"


def expected():
    for path in sorted((HERE / "recordings").glob("*.jsonl")):
        for number, line in enumerate(path.read_text().splitlines(), 1):
            shot = json.loads(line)
            if not shot.get("changes"):
                continue
            mapping = shot.get("mapping", "ENSW")   # 20261227_card1 was recorded before the swap was found
            r = judge_first([[t, remap(s, mapping)] for t, s in shot["changes"]], remap(shot["before"], mapping), TEMP_C)
            yield {"file": path.name, "line": number, "mapping": mapping, "outcome": outcome(r), "reason": reason(r),
                   "x": r.get("x"), "y": r.get("y"), "residual": r.get("residual")}


text = "".join(json.dumps(e) + "\n" for e in expected())
target = HERE / "expected.jsonl"
if "--check" in sys.argv:
    if not target.exists() or target.read_text() != text:
        sys.exit("expected.jsonl is out of date: run make_expected.py")
    print("ok   expected.jsonl is up to date")
else:
    target.write_text(text)
    print(f"{text.count(chr(10))} recordings")
