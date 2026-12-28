#!/usr/bin/env python3
"""Resets the board the moment a played shot shows up on the page, while it is still writing, and checks that the
shot is there afterwards. Needs build.sh --playback. A reset is not quite a power cut: pull the plug a few times too."""
import glob
import json
import random
import sys
import time

from play_recordings import act, card, get, lines, recordings, send, verdict


def state(address, patience):
    end = time.time() + patience
    while time.time() < end:
        try:
            return get(address, "/api/state")
        except (OSError, json.JSONDecodeError):
            time.sleep(0.02)
    sys.exit("the board did not come back")


def main():
    import serial
    port = serial.Serial(glob.glob("/dev/cu.usbmodem*")[0], 921600, timeout=0.5)
    port.write(b"\nHELLO\n")
    address = next(s for s in lines(port, 5) if s.startswith("HELLO")).split("address=")[1]
    good = [r for r in recordings() if verdict(r[1], r[2])["status"] in ("good", "fair")]
    rounds, lost, slowest = int(sys.argv[1]) if len(sys.argv) > 1 else 10, 0, 0.0
    for i in range(rounds):
        _, changes, _ = random.choice(good)
        state(address, 10)
        act(address, "time", epoch_ms=int(time.time() * 1000))      # as the first phone does
        before = state(address, 10)
        n = len(card(before)["shots"])
        send(port, changes)
        end = time.time() + 5
        while len(card(now := state(address, 5))["shots"]) == n:
            if time.time() > end:
                sys.exit("the shot did not appear")
        time.sleep(random.uniform(0, 0.15))         # somewhere in writing the recording
        port.dtr = False                            # the reset line only works with this one released
        port.rts = True
        time.sleep(0.05)
        port.rts = False
        start = time.time()
        after = state(address, 20)
        took = time.time() - start
        slowest = max(slowest, took)
        if get(address, "/api/mics")["sounds"] or after["rev"] == now["rev"]:
            sys.exit("the board was not reset at all")
        same = card(after)["shots"] == card(now)["shots"]
        lost += not same
        print(f"{i + 1}: {len(card(after)['shots'])} shots after the reset, {'the same' if same else 'NOT THE SAME'}, back in {took:.1f} s", flush=True)
        for _ in lines(port, 1):
            pass
    print(f"{rounds - lost} of {rounds} kept everything, slowest start {slowest:.1f} s")
    sys.exit(lost > 0)


if __name__ == "__main__":
    main()
