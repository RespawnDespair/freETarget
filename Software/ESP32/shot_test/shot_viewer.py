"""Schotscherm voor shot_test.ino: leest het bord, beoordeelt elk schot, toont en zegt de uitslag.

uv run --with pyserial python shot_viewer.py [--temp 5] [--demo] [--log map]
Daarna http://localhost:8010 openen. Elk schot komt onbewerkt in het logbestand (.jsonl).
"""
import argparse
import glob
import json
import queue
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from shot_analysis import judge

HERE = Path(__file__).resolve().parent
lock = threading.Lock()
state = {"board": "zoeken", "ready": False, "last_seen": 0.0, "shots": [], "last": None, "ignored": 0, "card": 1,
         "heard": None, "idle": "0"}
speech = queue.Queue()
quiet_until = 0.0
args = None
log_file = None


def log(kind, **data):
    with open(log_file, "a") as f:
        f.write(json.dumps({"time": time.strftime("%H:%M:%S"), "kind": kind, **data}) + "\n")


def speaker():
    global quiet_until
    while True:
        text = speech.get()
        quiet_until = time.time() + 60
        cmd = ["say", "-v", "Xander", "-r", "190"] + (["-a", args.audio] if args.audio else []) + [text]
        subprocess.run(cmd, check=False)
        quiet_until = time.time() + 0.6


def side(v, pos, neg):
    v = round(v)
    return "" if v == 0 else f"{abs(v)} {pos if v > 0 else neg}"


def handle(changes, before):
    now = time.time()
    r = judge(changes, before, args.temp)
    ignored = now < quiet_until and not args.demo
    log("shot", card=state["card"], ignored=ignored, result=r, before=before, changes=changes)
    first = "NESW"[next(b for b in range(4) if (changes[0][1] ^ before) >> b & 1)]
    with lock:
        state["heard"] = {"first": first, "all": "".join(sorted({m for q in r["sounds"] for m in q["mics"]}))}
        if ignored or r["status"] == "noise":
            state["ignored"] += 1
            return
        r["n"] = len(state["shots"]) + 1
        r["card"] = state["card"]
        r["at"] = now
        state["shots"].append(r)
        state["last"] = r
    word = {"good": "goed", "fair": "matig", "bad": "afgekeurd"}[r["status"]]
    where = ", ".join(w for w in (side(r.get("x", 0), "rechts", "links"), side(r.get("y", 0), "hoog", "laag")) if w)
    speech.put(f"Schot {r['n']}, {word}. " + ((where or "midden") if r["status"] != "bad" else ""))
    print(r["n"], r["status"], r.get("x"), r.get("y"), r.get("residual"), r["sounds"], flush=True)


def reader():
    import serial
    while True:
        ports = sorted(sum((glob.glob(f"/dev/cu.{p}*") for p in ("usbmodem", "usbserial", "wchusbserial")), []))
        if not ports:
            state.update(board="niet aangesloten", ready=False)
            time.sleep(1)
            continue
        try:
            with serial.Serial(ports[0], 460800, timeout=0.5) as s:
                state["board"] = "verbonden"
                shot = None
                while True:
                    line = s.readline().decode("ascii", "replace").strip()
                    if not line:
                        continue
                    state["last_seen"] = time.time()
                    if line.startswith("SHOT "):
                        _, _, count, before = line.split()
                        shot, state["ready"] = (int(count), int(before, 16), []), False
                    elif line == "END" and shot:
                        if len(shot[2]) == shot[0]:
                            handle(shot[2], shot[1])
                        else:
                            log("damaged", expected=shot[0], got=len(shot[2]))
                        shot = None
                    elif line.startswith("READY"):
                        state["ready"], state["idle"] = True, line.split()[-1]
                    elif shot:
                        for item in line.split():
                            t, _, v = item.partition(":")
                            shot[2].append((float(t), int(v, 16)))
                    else:
                        log("text", line=line)
        except (OSError, ValueError) as e:
            state.update(board="verbinding weg", ready=False)
            log("error", text=str(e))
            time.sleep(1)


def demo():
    from test_shot_analysis import hit, recording
    state["board"] = "demo"
    for late, x, y in (({}, -23, 14), ({}, 31, 8), ({"N": 25}, 10, -20), ({"W": 130}, 0, 0), ({}, 4, -41)):
        state.update(ready=True, last_seen=time.time())
        time.sleep(4)
        handle(recording([(0, {n: 0 for n in "NESW"}, 8), (9000, hit(x, y, args.temp, **late), 40)]), 0)
    while True:
        state["last_seen"] = time.time()
        time.sleep(1)


class Web(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, body, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/state":
            with lock:
                alive = time.time() - state["last_seen"] < 6
                body = json.dumps({**state, "alive": alive, "now": time.time(),
                                   "speaking": time.time() < quiet_until}).encode()
            self.send(body, "application/json")
        else:
            self.send((HERE / "viewer.html").read_bytes(), "text/html; charset=utf-8")

    def do_POST(self):
        if self.path == "/card":
            with lock:
                state["card"] += 1
                log("card", card=state["card"])
            speech.put(f"Kaart {state['card']}")
        self.send(b"{}", "application/json")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--temp", type=float, default=5.0, help="buitentemperatuur in graden C")
    p.add_argument("--demo", action="store_true")
    p.add_argument("--audio", help="naam van de luidspreker, zie say -a '?'")
    p.add_argument("--log", default=str(HERE / "logs"))
    p.add_argument("--port", type=int, default=8010)
    args = p.parse_args()
    Path(args.log).mkdir(parents=True, exist_ok=True)
    log_file = Path(args.log) / time.strftime("shots_%Y%m%d_%H%M%S.jsonl")
    log("start", temp=args.temp, demo=args.demo)
    threading.Thread(target=speaker, daemon=True).start()
    threading.Thread(target=demo if args.demo else reader, daemon=True).start()
    print("http://localhost:%d  log: %s" % (args.port, log_file), flush=True)
    ThreadingHTTPServer(("127.0.0.1", args.port), Web).serve_forever()
