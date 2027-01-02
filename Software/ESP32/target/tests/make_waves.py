#!/usr/bin/env python3
"""Writes waves.jsonl: what waves.py, the reference for the INMP441, makes of every recorded shot. --check only compares.

Run with numpy: uv run --with numpy python make_waves.py. Each line has the wave as in a recording of the target (base64, 16 bits,
the microphones taking turns), and the hole in the card where it was measured."""
import base64
import json
import math
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "four_mics"))
import waves  # noqa: E402

SET = dict(places="NESW", distance=[130.0] * 4, z=8.5, temp=4.0, card=[0.0, 0.0])     # the place counts from the middle of the microphones
CARD = (-0.4, 2.6)                                                                    # where the middle of the card hung


def lines():
    for path in sorted((HERE.parent.parent / "four_mics" / "tests").glob("shots_*.npz")):
        d = np.load(path)
        for i, (w, (x, y)) in enumerate(zip(d["wave"], d["hole"]), 1):
            raw = dict(nr=i, rate=48000, before=960, wave=w.tolist())
            row = dict(file=path.stem, line=i, soft=bool(waves.soft(raw)), disturbance=bool(waves.disturbance(raw)))
            if not row["soft"] and not row["disturbance"]:
                a = waves.analyse(raw, SET)
                row.update({k: a["threshold"][k] for k in ("x", "y", "residual")}, moved=a["moved"])
            if path.stem != "shots_20270102" and not math.isnan(x):      # the first holes were read less precisely
                row["hole"] = [round(x + CARD[0], 2), round(y + CARD[1], 2)]
            row["wave"] = base64.b64encode(w.T.astype("<i2").tobytes()).decode()
            yield row


text = "".join(json.dumps(r) + "\n" for r in lines())
target = HERE / "waves.jsonl"
if "--check" in sys.argv:
    if not target.exists() or target.read_text() != text:
        sys.exit("waves.jsonl is out of date: run make_waves.py")
    print("ok   waves.jsonl is up to date")
else:
    target.write_text(text)
    print(f"{text.count(chr(10))} recordings")
