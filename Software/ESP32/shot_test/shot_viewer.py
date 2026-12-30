"""Schotscherm voor shot_test.ino: leest het bord, beoordeelt elk schot, toont en zegt de uitslag.

uv run --with pyserial python shot_viewer.py [--temp 5] [--first] [--demo] [--log map]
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

from shot_analysis import judge, judge_first, pulses

HERE = Path(__file__).resolve().parent
lock = threading.Lock()
state = {"board": "zoeken", "ready": False, "last_seen": 0.0, "shots": [], "last": None, "ignored": 0, "card": 1,
         "heard": None, "idle": "0", "check": None, "mapping": "NESW"}
speech = queue.Queue()
quiet_until = 0.0
args = None
log_file = None


def log(kind, **data):
    with open(log_file, "a") as f:
        f.write(json.dumps({"time": time.strftime("%H:%M:%S"), "kind": kind, **data}) + "\n")


CORNERS = ("N", "linksboven"), ("E", "rechtsboven"), ("S", "rechtsonder"), ("W", "linksonder")
MAP_FILE = HERE / "logs" / "mapping.json"      # welke pin (volgorde GPIO 4 5 6 7) op welke hoek zit
mapping = {"pins": "NESW"}


def remap(value):
    return sum(1 << "NESW".index(corner) for pin, corner in enumerate(mapping["pins"]) if value >> pin & 1)


def ask():
    c = state["check"]
    speech.put(f"Tik drie keer op de microfoon {CORNERS[c['step']][1]}.")


def start_check():
    with lock:
        state["check"] = {"step": 0, "taps": [], "found": [], "text": CORNERS[0][1]}
    log("check_start")
    ask()


def check_tap(changes, before):
    """Zoekt per hoek de pin die er het meest van hoort; drie keer dezelfde op rij is raak."""
    c = state["check"]
    p = pulses(changes, before)                 # hier nog in pinvolgorde, dus zonder remap
    pin = max(range(4), key=lambda i: (len(p["NESW"[i]]), -(p["NESW"[i]] or [1e9])[0]))
    log("check_tap", step=c["step"], pin=pin, pulses={k: len(v) for k, v in p.items()}, first={k: v[0] for k, v in p.items() if v})
    c["taps"] = [t for t in c["taps"] if t == pin] + [pin]
    if len(c["taps"]) < 3:
        return
    c["found"].append(pin)
    c.update(step=c["step"] + 1, taps=[])
    if c["step"] < 4:
        c["text"] = CORNERS[c["step"]][1]
        ask()
        return
    found, state["check"] = c["found"], None
    if len(set(found)) == 4:
        mapping["pins"] = "".join("NESW"[found.index(pin)] for pin in range(4))
        MAP_FILE.write_text(json.dumps(mapping))
        state["mapping"] = mapping["pins"]
        speech.put("Controle klaar. " + ("Alle microfoons zitten goed." if mapping["pins"] == "NESW" else "De verwisseling is rechtgezet.") + " Je kunt schieten.")
    else:
        speech.put("Controle mislukt. Een microfoon was twee keer de hardste. Probeer het opnieuw.")
    log("check_done", found=found, mapping=mapping["pins"])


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


def handle(changes, before, board=None):
    now = time.time()
    if state["check"]:
        if now >= quiet_until and speech.empty():
            check_tap(changes, before)
        return
    raw, raw_before = changes, before
    changes, before = [(t, remap(v)) for t, v in changes], remap(before)
    r = (judge_first if args.first else judge)(changes, before, args.temp)
    ignored = now < quiet_until and not args.demo
    log("shot", board=board, card=state["card"], ignored=ignored, result=r, mapping=mapping["pins"], before=raw_before, changes=raw)
    first = "NESW"[next(b for b in range(4) if (changes[0][1] ^ before) >> b & 1)]
    with lock:
        state["heard"] = {"first": first, "all": r["heard"]}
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
    if r.get("early_ms"):
        word = "te gevoelig"
    elif r.get("early") and r["status"] == "fair":
        word = "hersteld"
    speech.put(f"Schot {r['n']}, {word}. " + ((where or "midden") if r["status"] != "bad" else ""))
    print(r["n"], r["status"], r.get("x"), r.get("y"), r.get("residual"), r["sounds"], flush=True)


def take(line, part):
    """Verwerkt één regel van het bord. `part` houdt het schot of de golf vast die nog binnenkomt."""
    shot, wave = part["shot"], part["wave"]
    if line.startswith("SHOT "):
        _, number, count, before = line.split()
        part.update(shot=(int(count), int(before, 16), [], int(number)), wave=None)
        state["ready"] = False
    elif line == "END" and shot:
        if len(shot[2]) == shot[0]:
            handle(shot[2], shot[1], shot[3])
        else:
            log("damaged", expected=shot[0], got=len(shot[2]))
        part["shot"] = None
    elif line.startswith(("WAVE ", "MICS ")):     # alleen van wave_test.ino
        kind, number, count, pins, t0, dt, errors = line.split()
        part["wave"] = {"board": int(number), "count": int(count), "pins": int(pins), "t0": float(t0),
                        "dt": float(dt), "errors": int(errors), "mv": []}
        part["kind"] = kind.lower()
    elif line in ("WAVEEND", "MICSEND") and wave:
        if len(wave["mv"]) == wave["count"]:
            log(part["kind"], card=state["card"], **wave)
        else:
            log("damaged", wave=wave["board"], expected=wave["count"], got=len(wave["mv"]))
        part["wave"] = None
    elif line.startswith("READY"):
        state["ready"], state["idle"] = True, line.split()[-1]
    elif wave:
        try:
            if part["kind"] == "wave":
                wave["mv"] += [int(line[i:i + 3], 16) for i in range(0, len(line), 3)]
            else:                                 # INMP441: 16 bits met teken, 32767 is 120 dB
                wave["mv"] += [(int(line[i:i + 4], 16) ^ 0x8000) - 0x8000 for i in range(0, len(line), 4)]
        except ValueError:                        # de telling bij WAVEEND keurt hem dan af
            pass
    elif shot:
        for item in line.split():
            t, _, v = item.partition(":")
            shot[2].append((float(t), int(v, 16)))
    else:
        log("text", line=line)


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
                part = {"shot": None, "wave": None}
                while True:
                    line = s.readline().decode("ascii", "replace").strip()
                    if line:
                        state["last_seen"] = time.time()
                        take(line, part)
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
        elif self.path == "/check":
            start_check()
        self.send(b"{}", "application/json")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--temp", type=float, default=5.0, help="buitentemperatuur in graden C")
    p.add_argument("--first", action="store_true", help="het eerste geluid is het schot, zoals de minimalist")
    p.add_argument("--demo", action="store_true")
    p.add_argument("--audio", help="naam van de luidspreker, zie say -a '?'")
    p.add_argument("--log", default=str(HERE / "logs"))
    p.add_argument("--port", type=int, default=8010)
    args = p.parse_args()
    Path(args.log).mkdir(parents=True, exist_ok=True)
    log_file = Path(args.log) / time.strftime("shots_%Y%m%d_%H%M%S.jsonl")
    if MAP_FILE.exists():
        mapping.update(json.loads(MAP_FILE.read_text()))
        state["mapping"] = mapping["pins"]
    log("start", mapping=mapping["pins"], temp=args.temp, first=args.first, demo=args.demo)
    threading.Thread(target=speaker, daemon=True).start()
    threading.Thread(target=demo if args.demo else reader, daemon=True).start()
    print("http://localhost:%d  log: %s" % (args.port, log_file), flush=True)
    ThreadingHTTPServer(("127.0.0.1", args.port), Web).serve_forever()
