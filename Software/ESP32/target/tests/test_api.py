#!/usr/bin/env python3
"""Talks to a target with this firmware over the network. Leaves shooters, settings and the open card as they were
(an open card with shots makes it stop at once: use a target nobody is shooting at).

    test_api.py --host 192.168.10.9
"""
import argparse
import http.client
import json
import socket
import sys
import threading
import time

NAME = 'Jan "Piet" <b>é😀'


class Target:
    def __init__(self, host):
        self.host, self.c = host, http.client.HTTPConnection(host, timeout=5)

    def ask(self, method, path, body=None, headers={}):
        for attempt in range(2):
            try:
                self.c.request(method, path, body, headers)
                r = self.c.getresponse()
                return r.status, r.read(), r.headers
            except (http.client.HTTPException, OSError):    # the target may close an idle connection
                self.c.close()
                if attempt:
                    raise

    def state(self):
        return json.loads(self.ask("GET", "/api/state")[1])

    def act(self, do, **more):
        status, body, _ = self.ask("POST", "/api/action", json.dumps({"do": do, **more}))
        answer = json.loads(body)
        assert (status == 200) == answer["ok"], (status, answer)
        return "ok" if answer["ok"] else answer["error"]


def check(name, fn, bad):
    try:
        fn()
        print("ok  ", name)
    except Exception as e:
        bad.append(name)
        print("FAIL", name, type(e).__name__, e)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--host", default="192.168.10.9")
    host = p.parse_args().host
    t, bad = Target(host), []
    before = t.state()
    if any(s["card"]["shots"] for s in before["shooters"]):
        sys.exit("there are shots on an open card: finish it first")
    history = [c["id"] for c in json.loads(t.ask("GET", "/api/history")[1])]
    wanted = {k: before["settings"][k] for k in ("X_OFFSET", "SENSOR", "TEMPERATURE")}

    def state():
        s = t.state()
        assert s["mode"] in ("ready", "stopped") and "WIFI_PWD" not in s["settings"], s
        assert t.ask("GET", f"/api/state?rev={s['rev']}")[0] == 204
        assert t.ask("GET", f"/api/state?rev={s['rev'] + 1}")[0] == 200

    def files():
        status, _, headers = t.ask("GET", "/")
        assert status == 200 and headers["Content-Encoding"] == "gzip" and headers["Content-Type"].startswith("text/html")
        assert t.ask("GET", "/", headers={"If-None-Match": headers["ETag"]})[0] == 304
        assert t.ask("GET", "/cards/rings-12-140.json")[0] == 200
        assert t.ask("GET", "/nothing")[0] == 404

    def buttons():
        assert t.act("stop") == "ok" and t.state()["mode"] == "stopped"
        assert t.act("start") == "ok" and t.state()["mode"] == "ready"
        assert t.act("nonsense") == "unknown_action" and t.act("new_card", card="nonsense") == "unknown_card"
        assert t.act("new_card", card="air-rifle-10m") == "ok" and t.act("new_card", card="air-rifle-10m") == "ok"
        assert t.act("change_card", card="rings-12-140") == "ok" and t.act("change_card", card="air-rifle-10m") == "ok"
        s = t.state()
        assert next(x for x in s["shooters"] if x["id"] == s["active"])["card"]["id"] == "air-rifle-10m"
        assert [c["id"] for c in json.loads(t.ask("GET", "/api/history")[1])] == history     # empty cards are not kept

    def shooters():
        assert t.act("shooter_add", name=NAME) == "ok"
        s = t.state()
        new = s["shooters"][-1]
        assert new["name"] == NAME and t.act("switch", shooter=new["id"]) == "ok"
        s = t.state()
        assert s["active"] == new["id"] and s["mode"] == "stopped"
        assert t.act("remove", shooter=new["id"], n=1, on=True) == "unknown_shot"
        assert t.act("switch", shooter=before["active"]) == "ok" and t.act("shooter_remove", shooter=new["id"]) == "ok"
        assert len(t.state()["shooters"]) == len(before["shooters"])

    def weapons():
        assert t.act("weapon_add", name="Test", type="pcp", calibre=6.35) == "ok"
        new = t.state()["weapons"][-1]
        assert (new["name"], new["type"], new["calibre"]) == ("Test", "pcp", 6.35), new
        me = next(x for x in before["shooters"] if x["id"] == before["active"])
        assert t.act("change_weapon", weapon=new["id"]) == "ok" and t.act("change_weapon", weapon=me["weapon"]) == "ok"
        assert t.act("weapon_remove", weapon=new["id"]) == "ok" and t.state()["weapons"] == before["weapons"]

    def cards():
        own = lambda: json.loads(t.ask("GET", "/api/cards")[1])
        had = own()
        rings = [{"points": p, "diameter": 60 - p * 2.5} for p in range(1, 13)]
        card = {"format": 1, "id": "x", "name": {"en": "Test", "nl": "Test"}, "width": 170, "height": 170,
                "targets": [{"x": x, "y": y, "black": 30, "rings": rings} for x in (-50, 0, 50) for y in (-50, 0, 50)]}      # the largest there can be
        assert t.act("card_add", card={"format": 1}) == "bad_card" and t.act("card_add", card=card) == "ok"
        new = own()[-1]
        assert len(own()) == len(had) + 1 and new["targets"] == card["targets"] and new["id"].startswith("own-"), new
        assert t.act("change_card", card=new["id"]) == "ok" and t.act("card_remove", id=new["id"]) == "ok" and own() == had

    def figures():
        had = json.loads(t.ask("GET", "/api/cards")[1])
        card = {"format": 1, "id": "x", "name": {"en": "Test", "nl": "Test"}, "width": 170, "height": 170,
                "targets": [{"x": i - 10, "y": 10 - i, "points": i + 1, "outline": [-10.1 - k / 10 for k in range(64)]} for i in range(20)]}      # the largest there can be
        assert t.act("card_add", card=card) == "ok"
        new = json.loads(t.ask("GET", "/api/cards")[1])[-1]
        assert new["targets"][19]["points"] == 20 and all(abs(a - b) < 0.051 for a, b in zip(new["targets"][3]["outline"], card["targets"][3]["outline"])), new
        assert t.act("card_remove", id=new["id"]) == "ok" and json.loads(t.ask("GET", "/api/cards")[1]) == had

    def photo():
        jpeg = b"\xff\xd8\xff\xe0" + bytes(range(256)) * 234                       # 60 kB, as large as the page makes them
        status, body, _ = t.ask("POST", "/api/photo", jpeg)
        new = json.loads(body)
        assert status == 200 and new["ok"], new
        status, body, headers = t.ask("GET", f"/api/photo?id={new['id']}")
        assert status == 200 and body == jpeg and headers["Content-Type"] == "image/jpeg" and "immutable" in headers["Cache-Control"]
        assert t.act("photo_remove", id=new["id"]) == "ok" and t.ask("GET", f"/api/photo?id={new['id']}")[0] == 404
        assert t.ask("POST", "/api/photo", b"no picture")[0] == 400

    def session():
        wanted = [{"id": x["id"], "weapon": x["weapon"], "card": x["card"]["id"]} for x in before["shooters"] if not x["away"]]
        assert t.act("session", shooters=[], magazine=0, temperature=8) == "bad_value"
        if wanted:
            assert t.act("session", shooters=wanted, magazine=before["magazine"], temperature=before["settings"]["TEMPERATURE"]) == "ok"
            s = t.state()
            assert s["mode"] == "stopped" and s["active"] == wanted[0]["id"] and [x["away"] for x in s["shooters"]] == [x["away"] for x in before["shooters"]], s
            assert [c["id"] for c in json.loads(t.ask("GET", "/api/history")[1])] == history

    def settings():
        assert t.act("set", X_OFFSET=-1.7, TEMPERATURE=5.5) == "ok"
        assert t.act("set", X_OFFSET=3, SENSOR=0) == "bad_value"
        s = t.state()["settings"]
        assert (s["X_OFFSET"], s["TEMPERATURE"], s["SENSOR"]) == (-1.7, 5.5, wanted["SENSOR"]), s

    def mics():
        m = json.loads(t.ask("GET", "/api/mics")[1])
        assert [x["corner"] for x in m["mics"]] == list("NESW") and "restarts" in m
        print("     restarts nobody asked for:", m["restarts"], m["last_reset"])

    def link():
        """A second target that reports, whose turn it gets, and that leaves again."""
        def report(**more):
            status, body, _ = t.ask("POST", "/api/link", json.dumps({"name": "TEST-2", "address": "1.2.3.4", "turn": 1, "finished": 0, "open": False, **more}))
            return status, json.loads(body)
        assert t.ask("POST", "/api/link", "x")[0] == 400 and t.ask("POST", "/api/link", "x" * 600)[0] == 400
        assert t.act("turn", mine=False) == "not_linked" and t.act("set", LINK_TO=t.state()["settings"]["NAME_TEXT"]) == "same_name"
        try:
            status, answer = report()
            assert status == 200 and answer["ok"] and answer["yours"] is False, answer
            assert t.state()["link"]["name"] == "TEST-2" and report(name="TEST-3", address="1.2.3.5")[0] == 400
            assert t.act("set", TOGETHER=True) == "ok" and t.act("turn", mine=False) == "not_linked"
            both = report(sounds=[1, 2, "x"])[1]
            assert both["together"] is True and isinstance(both["now"], int) and t.state()["link"]["together"] is True and t.state()["link"]["phase"] == "listen"
            assert t.act("set", TOGETHER=False) == "ok"
            assert t.act("turn", mine=False) == "ok"
            turn = report()[1]
            assert turn["yours"] is True and turn["turn"] > answer["turn"] and t.state()["link"]["mine"] is False
            assert report(turn=turn["turn"], finished=turn["turn"])[1]["yours"] is False and t.state()["link"]["mine"] is True
        finally:
            report(leaving=True)
            t.act("set", TOGETHER=False)
        assert t.state()["link"] is None
        assert not t.ask("GET", "/api/state", headers={"Origin": "http://1.2.3.4"})[2].get("Access-Control-Allow-Origin")

    def many():
        errors, slowest = [], [0.0]

        def one():
            c = Target(host)
            for _ in range(10):
                start = time.time()
                try:
                    assert c.ask("GET", "/api/state")[0] == 200
                except Exception as e:
                    errors.append(repr(e))
                slowest[0] = max(slowest[0], time.time() - start)
        threads = [threading.Thread(target=one) for _ in range(4)]
        [x.start() for x in threads]
        [x.join() for x in threads]
        assert not errors, errors
        print(f"     slowest answer {slowest[0] * 1000:.0f} ms")

    def too_long():
        status = Target(host).ask("POST", "/api/action", "x" * 25000)[0]
        assert status == 400, status

    def app():
        with socket.create_connection((host, 1090), timeout=5) as s:
            def ask(message):
                s.sendall(message)
                data = b""
                while not data.endswith(b"\n"):
                    data += s.recv(4096)
                return json.loads(data)
            answer = ask(b"?")
            assert {"NAME_ID", "SENSOR", "LED_BRIGHT", "PAPER_TIME"} <= set(answer) and "WIFI_PWD" not in answer
            assert ask(b'{"X_OFFSET":2.5,"ECHO":0}')["X_OFFSET"] == 2.5
        assert t.state()["settings"]["X_OFFSET"] == 2.5

    try:
        for f in (state, files, buttons, shooters, weapons, cards, figures, photo, session, settings, mics, link, many, too_long, app):
            check(f.__name__, f, bad)
    finally:
        t.act("set", **wanted)
        s = t.state()
        for x in s["shooters"]:
            if x["id"] not in [b["id"] for b in before["shooters"]]:
                t.act("shooter_remove", shooter=x["id"])
        t.act("switch", shooter=before["active"])
        t.act("new_card", card=next(b for b in before["shooters"] if b["id"] == before["active"])["card"]["id"])
        if before["mode"] == "stopped":
            t.act("stop")
    print("FAILED: " + ", ".join(bad) if bad else "ALL API TESTS PASS")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
