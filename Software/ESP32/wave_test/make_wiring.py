"""Aansluitdiagram van wave_test op het breadboard, in dezelfde stand als dat van de microfoonproef.

Draaien: python3 make_wiring.py   (schrijft wiring.svg)
De pinnen komen uit wave_test.ino; kloppen ze niet meer, dan stopt dit script.
"""
import re
from pathlib import Path

W, H = 2040, 1230
RED, BLACK = "#d02b2b", "#222222"
SCK, WS, SD, A0, FACE = "#e06c00", "#c2368f", "#0a8f8f", "#8a5a2b", "#6b7a1e"
GROUPS = [("W", "west", 7, "#7b4bc4", "paars", 800, 290), ("Z", "zuid", 6, "#2463c9", "blauw", 955, 310),
          ("N", "noord", 4, "#c99700", "geel", 1110, 350), ("O", "oost", 5, "#1f8a4c", "groen", 1265, 330)]
SIGNALS = [("SCK", 15, SCK, 215), ("WS", 16, WS, 235), ("SD", 17, SD, 255)]
TOP = "GND 5Vin 14 13 12 11 10 9 46 3 8 18 17 16 15 7 6 5 4 RST 3V3 3V3".split()
BOTTOM = "GND GND 19 20 21 47 48 45 0 35 36 37 38 39 40 41 42 2 1 RX TX GND".split()
PX = [106 + 24 * i for i in range(22)]
Y33, YGND, YTOP, YBOT, YEND, YMOD = 152, 180, 416, 626, 750, 850
KY5, INMP = 1420, (1580, 1810)
out = []

ino = Path(__file__).with_name("wave_test.ino").read_text()
assert re.search(r"FIRST_PIN\s+4\b", ino) and "wave_pin[] = { 1, 2 }" in ino
assert all(re.search(rf"MICS_{n}\s+GPIO_NUM_{g}\b", ino) for n, g, _, _ in SIGNALS)


def add(s):
    out.append(s)


def text(x, y, s, size=15, fill="#222", anchor="middle", weight="400", extra=""):
    add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}" {extra}>{s}</text>')


def wire(points, color, dash=""):
    p = " ".join(f"{x},{y}" for x, y in points)
    for c, w, d in (("#ffffff", 9, ""), (color, 4, dash)):
        add(f'<polyline points="{p}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linejoin="round" {f"stroke-dasharray={chr(34)}{d}{chr(34)}" if d else ""}/>')
    for x, y in (points[0], points[-1]):
        add(f'<circle cx="{x}" cy="{y}" r="5.5" fill="{color}" stroke="#fff" stroke-width="1.5"/>')


def rect(x, y, w, h, fill, stroke="none", r=0, sw=1.5, extra=""):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" {extra}/>')


def column(x):
    """Vijf doorverbonden gaten."""
    rect(x - 9, YTOP - 10, 18, 126, "none", "#b9b9b0", 9)
    for j in range(5):
        rect(x - 3.5, YTOP + 24 * j - 3.5, 7, 7, "#8d8d86")


def pin(number, row=TOP):
    return PX[row.index(str(number))]


rect(0, 0, W, H, "#ffffff")
text(40, 48, "E-target: wave_test op het breadboard", 28, anchor="start", weight="700")
text(40, 78, "Zelfde stand als het vorige diagram: USB links, antenne rechts. Alles op 3V3, nooit op 5 V.", 17, "#555", "start")

rect(40, 110, W - 80, YEND - 110, "#f4f4f1", "#c9c9c2", 12)
for y, c in ((Y33, RED), (YGND, BLACK)):
    add(f'<line x1="70" y1="{y}" x2="{W - 70}" y2="{y}" stroke="{c}" stroke-width="2" opacity=".55"/>')
text(80, Y33 - 8, "rail 3V3", 15, RED, "start", "700")
text(80, YGND + 20, "rail GND", 15, BLACK, "start", "700")

# ESP32-S3
rect(84, YTOP - 20, 548, 250, "#26282c", r=6)
rect(632, YTOP + 40, 40, 130, "#111", r=2)
text(652, YTOP + 105, "antenne", 14, "#fff", extra=f'transform="rotate(-90 652 {YTOP + 105})" dominant-baseline="middle"')
rect(420, YTOP + 45, 212, 120, "#cfd2d6", r=3)
text(526, YTOP + 110, "ESP32-S3", 18, weight="700")
for y, l1, l2 in ((YTOP + 50, "USB", "native"), (YTOP + 120, "COM", "gebruik deze")):
    rect(56, y, 62, 42, "#d9dbde", "#888", 5)
    text(87, y + 26, "USB-C", 13)
    text(128, y + 18, l1, 15, "#fff", "start", "700")
    text(128, y + 36, l2, 13, "#ddd", "start")
for i, x in enumerate(PX):
    for y, names, ty in ((YTOP, TOP, YTOP + 23), (YBOT, BOTTOM, YBOT - 14)):
        hot = i == 21 or (names[i] in "17 16 15 7 6 5 4".split() if names is TOP else names[i] in ("1", "2"))
        add(f'<circle cx="{x}" cy="{y}" r="4" fill="#d8b24a"/>')
        text(x, ty, names[i], 12 if hot else 10, "#fff" if hot else "#9aa0a6", weight="700" if hot else "400")

# kolommen van het breadboard
for g in GROUPS:
    for k in range(3):
        column(g[5] + 30 * k)
for k in (1, 2):
    column(KY5 + 30 * k)
for gx in INMP:
    for k in range(6):
        column(gx + 30 * k)

# voeding van het bord naar de rails
wire([(PX[21], YTOP), (PX[21], Y33)], RED)
wire([(PX[21], YBOT), (PX[21], 666), (706, 666), (706, YGND)], BLACK)

# van het bord naar de kolommen
for k, (name, gpio, col, lane) in enumerate(SIGNALS):
    a, b, y = INMP[0] + 30 * k, INMP[1] + 30 * k, YTOP + 24 * (k + 1)
    wire([(pin(gpio), YTOP), (pin(gpio), lane), (a, lane), (a, YTOP)], col)
    text(717, lane - 5, f"{name}, GPIO {gpio}", 13, col, "start", "700")
for key, name, gpio, col, cname, gx, lane in GROUPS:
    wire([(pin(gpio), YTOP), (pin(gpio), lane), (gx, lane), (gx, YTOP)], col)
for gx in [g[5] for g in GROUPS] + [KY5]:
    wire([(gx + 30, Y33), (gx + 30, YTOP)], RED)
    wire([(gx + 60, YGND), (gx + 60, YTOP)], BLACK)
for gx, lr in zip(INMP, (BLACK, RED)):
    wire([(gx + 90, Y33), (gx + 90, YTOP)], RED)
    wire([(gx + 120, YGND), (gx + 120, YTOP)], BLACK)
    wire([(gx + 150, YGND if lr == BLACK else Y33), (gx + 150, YTOP)], lr)
for k, (name, gpio, col, lane) in enumerate(SIGNALS):     # de tweede INMP441 hangt aan dezelfde drie draden
    y = YTOP + 24 * (k + 1)
    wire([(INMP[0] + 30 * k, y), (INMP[1] + 30 * k, y)], col)

# de twee golven, rechtstreeks van A0 naar het bord
zx = next(g[5] for g in GROUPS if g[0] == "Z") + 90
wire([(pin(1, BOTTOM), YBOT), (pin(1, BOTTOM), 696), (zx, 696), (zx, YMOD + 16)], A0)
wire([(pin(2, BOTTOM), YBOT), (pin(2, BOTTOM), 726), (KY5 + 90, 726), (KY5 + 90, YMOD + 16)], FACE)
text(pin(2, BOTTOM) - 14, 700, "GPIO 1", 13, A0, "end", "700")
text(pin(2, BOTTOM) - 14, 731, "GPIO 2", 13, FACE, "end", "700")


def ky(gx, name, sub, foot, col, d0, a0, note):
    rect(gx - 22, YMOD, 134, 216, "#a32438", r=6)
    for k, (lab, c) in enumerate((("D0", d0), ("+", RED), ("G", BLACK), ("A0", a0))):
        if c and not (k == 3):
            wire([(gx + 30 * k, YTOP + 96), (gx + 30 * k, YMOD + 16)], c)
        add(f'<circle cx="{gx + 30 * k}" cy="{YMOD + 16}" r="6" fill="{c or "#d8b24a"}" stroke="#fff" stroke-width="1.5"/>')
        text(gx + 30 * k, YMOD + 42, lab, 15, "#fff", weight="700")
        if not c:
            text(gx + 30 * k, YMOD - 9, "vrij", 13, "#666")
    rect(gx + 2, YMOD + 56, 86, 30, "#2f6fd0", r=3)
    text(gx + 45, YMOD + 76, "potmeter", 14, "#fff")
    add(f'<circle cx="{gx + 45}" cy="{YMOD + 216}" r="36" fill="#c4c7cb" stroke="#777" stroke-width="2"/>')
    text(gx + 45, YMOD + 221, "kapsel", 14)
    text(gx + 45, YMOD + 122, name, 20, "#fff", weight="700")
    text(gx + 45, YMOD + 146, sub, 16, "#fff")
    text(gx + 45, YMOD + 278, foot, 16, col, weight="700")
    text(gx + 45, YMOD + 300, note, 14, "#555")


for key, name, gpio, col, cname, gx, lane in GROUPS:
    ky(gx, name.upper(), f"GPIO {gpio}", f"{cname} → {gpio}", col, col, A0 if key == "Z" else None, "zoals nu" + (" + golf" if key == "Z" else ""))
ky(KY5, "FRAME", "alleen A0", "A0 → GPIO 2", FACE, None, FACE, "optioneel: --face")

for gx, title, lr, foot, note in ((INMP[0], "OP HET FRAME", BLACK, "L/R → GND", "--inmp, ± 10 cm rechts van het hart"),
                                  (INMP[1], "OP DE STOK", RED, "L/R → 3V3", "--inmp, ± 40 cm links van het hart")):
    rect(gx - 22, YMOD, 194, 180, "#2b2f7a", r=6)
    for k, (lab, c) in enumerate((("SCK", SCK), ("WS", WS), ("SD", SD), ("VDD", RED), ("GND", BLACK), ("L/R", lr))):
        wire([(gx + 30 * k, YTOP + 96), (gx + 30 * k, YMOD + 16)], c)
        text(gx + 30 * k, YMOD + 40, lab, 12, "#fff", weight="700")
    text(gx + 75, YMOD + 80, "INMP441", 20, "#fff", weight="700")
    text(gx + 75, YMOD + 106, title, 16, "#fff")
    add(f'<circle cx="{gx + 75}" cy="{YMOD + 145}" r="8" fill="#d8b24a" stroke="#fff" stroke-width="2"/>')
    text(gx + 75, YMOD + 170, "geluidsgaatje naar de kaart", 12, "#cfd3ff")
    text(gx + 75, YMOD + 206, foot, 16, lr, weight="700")
    text(gx + 75, YMOD + 228, note, 14, "#555")
text(INMP[0] - 22, YMOD + 262, "In het echt zitten de zes pinnen in twee rijen van drie:", 14, "#555", "start")
text(INMP[0] - 22, YMOD + 281, "volg de namen op het printje, niet de volgorde hier.", 14, "#555", "start")

# het frame van voren, met de plek van de INMP441's ongeveer op schaal
cx, cy = 520, 985
text(60, 790, "Waar hoort welke microfoon?", 18, anchor="start", weight="700")
text(60, 812, "Van voren gezien, ongeveer op schaal", 15, "#555", "start")
rect(cx - 70, cy - 70, 140, 140, "none", "#8b9097", 4, 20)
text(cx, cy + 5, "kaart", 16, "#555")
colors = {g[0]: g for g in GROUPS}
for key, sx, sy in (("N", -1, -1), ("O", 1, -1), ("Z", 1, 1), ("W", -1, 1)):
    g, x, y = colors[key], cx + 96 * sx, cy + 96 * sy
    add(f'<line x1="{cx + 70 * sx}" y1="{cy + 70 * sy}" x2="{x}" y2="{y}" stroke="#8b9097" stroke-width="16"/>')
    add(f'<circle cx="{x}" cy="{y}" r="20" fill="{g[3]}" stroke="#fff" stroke-width="3"/>')
    text(x, y + 7, key, 19, "#fff", weight="700")
    text(x + (28 if sx > 0 else -28), y + 5, f"GPIO {g[2]}", 14, "#555", "start" if sx > 0 else "end")
far = cx - 400
add(f'<line x1="{cx - 80}" y1="{cy}" x2="{far + 18}" y2="{cy}" stroke="#8b9097" stroke-width="2" stroke-dasharray="6 5"/>')
add(f'<line x1="{far}" y1="{cy}" x2="{far}" y2="{cy + 130}" stroke="#a9825a" stroke-width="8"/>')
for x, a, b in ((cx + 100, "± 10 cm", "INMP441"), (far, "± 40 cm", "INMP441")):
    rect(x - 13, cy - 13, 26, 26, "#2b2f7a", "#fff", 5, 3)
    text(x + (18 if x > far else 0), cy - 38, b, 14, "#2b2f7a", "start" if x > far else "middle", "700")
    text(x + (18 if x > far else 0), cy - 20, a, 14, "#555", "start" if x > far else "middle")
text((cx + far) / 2 - 20, cy + 20, "recht naar links, zelfde hoogte", 13, "#555")
text((cx + far) / 2 - 20, cy + 37, "vrij zicht op de achterkant van de kaart", 13, "#555")
text(far, cy + 150, "stok, los van het frame", 13, "#555")
text(60, 1190, "De vier KY-037 blijven zitten zoals ze zaten. In de proef bleken noord en oost omgewisseld; het schotscherm onthoudt dat en rekent het goed. "
     "Haal de voeding eraf terwijl je draden aansluit.", 15, "#555", "start")
text(60, 1212, "Korte draden naar de INMP441: tot ongeveer 30 cm. Zet het breadboard daarom onder het frame, iets naar links, uit de baan van het schot.", 15, "#555", "start")

Path(__file__).with_name("wiring.svg").write_text(
    f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
    f'font-family="Helvetica, Arial, sans-serif">\n' + "\n".join(out) + "\n</svg>\n")
print("wiring.svg")
