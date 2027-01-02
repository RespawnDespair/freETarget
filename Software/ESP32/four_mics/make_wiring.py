"""Aansluitdiagram van four_mics op het breadboard, in dezelfde stand als dat van wave_test.

Draaien: python3 make_wiring.py   (schrijft wiring.svg)
De pinnen komen uit four_mics.ino; kloppen ze niet meer, dan stopt dit script.
"""
import re
from pathlib import Path

W, H = 2040, 1270
RED, BLACK = "#d02b2b", "#222222"
SCK, WS, SD12, SD34 = "#e06c00", "#c2368f", "#0a8f8f", "#5a7d00"
PLACE = [("noord", "#c99700"), ("oost", "#1f8a4c"), ("zuid", "#2463c9"), ("west", "#7b4bc4")]
TOP = "GND 5Vin 14 13 12 11 10 9 46 3 8 18 17 16 15 7 6 5 4 RST 3V3 3V3".split()
BOTTOM = "GND GND 19 20 21 47 48 45 0 35 36 37 38 39 40 41 42 2 1 RX TX GND".split()
PX = [106 + 24 * i for i in range(22)]
Y33, YGND, YTOP, YBOT, YEND, YMOD = 152, 180, 416, 626, 750, 850
MICS = (810, 1120, 1430, 1740)
out = []

ino = Path(__file__).with_name("four_mics.ino").read_text()
for name, gpio in (("SCK_PIN", 15), ("WS_PIN", 16), ("SD_12", 17), ("SD_34", 18)):
    assert re.search(rf"#define {name}\s+GPIO_NUM_{gpio}\b", ino), name


def add(s):
    out.append(s)


def text(x, y, s, size=15, fill="#222", anchor="middle", weight="400", extra=""):
    add(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}" {extra}>{s}</text>')


def wire(points, color):
    p = " ".join(f"{x},{y}" for x, y in points)
    for c, w in (("#ffffff", 9), (color, 4)):
        add(f'<polyline points="{p}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linejoin="round"/>')
    for x, y in (points[0], points[-1]):
        add(f'<circle cx="{x}" cy="{y}" r="5.5" fill="{color}" stroke="#fff" stroke-width="1.5"/>')


def rect(x, y, w, h, fill, stroke="none", r=0, sw=1.5):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')


def column(x):
    """Vijf doorverbonden gaten."""
    rect(x - 9, YTOP - 10, 18, 126, "none", "#b9b9b0", 9)
    for j in range(5):
        rect(x - 3.5, YTOP + 24 * j - 3.5, 7, 7, "#8d8d86")


def pin(number):
    return PX[TOP.index(str(number))]


rect(0, 0, W, H, "#ffffff")
text(40, 48, "E-target: vier INMP441 op het breadboard", 28, anchor="start", weight="700")
text(40, 78, "USB links, antenne rechts. Alles op 3V3, nooit op 5 V. Haal de USB-kabel los terwijl je draden aansluit.", 17, "#555", "start")
rect(40, 110, W - 80, YEND - 110, "#f4f4f1", "#c9c9c2", 12)
for y, c, name in ((Y33, RED, "rail 3V3"), (YGND, BLACK, "rail GND")):
    add(f'<line x1="70" y1="{y}" x2="{W - 70}" y2="{y}" stroke="{c}" stroke-width="2" opacity=".55"/>')
    text(80, y + (-8 if c == RED else 20), name, 15, c, "start", "700")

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
        hot = i == 21 or (names is TOP and names[i] in ("18", "17", "16", "15"))
        add(f'<circle cx="{x}" cy="{y}" r="4" fill="#d8b24a"/>')
        text(x, ty, names[i], 12 if hot else 10, "#fff" if hot else "#9aa0a6", weight="700" if hot else "400")

for gx in MICS:
    for k in range(6):
        column(gx + 30 * k)

# voeding van het bord naar de rails
wire([(PX[21], YTOP), (PX[21], Y33)], RED)
wire([(PX[21], YBOT), (PX[21], 666), (706, 666), (706, YGND)], BLACK)

# van het bord naar microfoon 1 en 3
LANES = [("SCK", 15, SCK, 0, 0, 300), ("WS", 16, WS, 0, 1, 275), ("SD 1 en 2", 17, SD12, 0, 2, 250), ("SD 3 en 4", 18, SD34, 2, 2, 225)]
for name, gpio, col, mic, k, lane in reversed(LANES):
    x = MICS[mic] + 30 * k
    wire([(pin(gpio), YTOP), (pin(gpio), lane), (x, lane), (x, YTOP)], col)
# voeding per microfoon, en L/R
for m, gx in enumerate(MICS):
    wire([(gx + 90, Y33), (gx + 90, YTOP)], RED)
    wire([(gx + 120, YGND), (gx + 120, YTOP)], BLACK)
    wire([(gx + 150, Y33 if m % 2 else YGND), (gx + 150, YTOP)], RED if m % 2 else BLACK)
# doorlussen op het breadboard
for m in range(3):
    a, b = MICS[m], MICS[m + 1]
    wire([(a, YTOP + 24), (b, YTOP + 24)], SCK)
    wire([(a + 30, YTOP + 48), (b + 30, YTOP + 48)], WS)
    if m != 1:
        wire([(a + 60, YTOP + 72), (b + 60, YTOP + 72)], SD12 if m == 0 else SD34)
for name, gpio, col, _, _, lane in LANES:
    rect(560, lane - 21, 142, 17, "#f4f4f1")
    text(700, lane - 7, f"{name}, GPIO {gpio}", 13, col, "end", "700")

for m, (gx, (place, col)) in enumerate(zip(MICS, PLACE)):
    lr, sd = (RED, "3V3") if m % 2 else (BLACK, "GND"), (SD12, 17) if m < 2 else (SD34, 18)
    rect(gx - 22, YMOD, 194, 170, "#2b2f7a", r=6)
    for k, (lab, c) in enumerate((("SCK", SCK), ("WS", WS), ("SD", sd[0]), ("VDD", RED), ("GND", BLACK), ("L/R", lr[0]))):
        wire([(gx + 30 * k, YTOP + 96), (gx + 30 * k, YMOD + 16)], c)
        text(gx + 30 * k, YMOD + 40, lab, 12, "#fff", weight="700")
    add(f'<circle cx="{gx + 10}" cy="{YMOD + 98}" r="21" fill="{col}" stroke="#fff" stroke-width="3"/>')
    text(gx + 10, YMOD + 106, str(m + 1), 22, "#fff", weight="700")
    text(gx + 100, YMOD + 94, "INMP441", 19, "#fff", weight="700")
    text(gx + 100, YMOD + 116, place, 17, "#fff")
    text(gx + 75, YMOD + 152, "geluidsgaatje naar het midden", 12, "#cfd3ff")
    text(gx + 75, YMOD + 198, f"L/R → {lr[1]}", 17, lr[0], weight="700")
    text(gx + 75, YMOD + 222, f"SD → GPIO {sd[1]}", 17, sd[0], weight="700")

# de zes aansluitingen als lijst
x0, y0 = 800, 1130
text(x0, y0, "Elke microfoon heeft zes aansluitingen", 18, anchor="start", weight="700")
for i, (a, b, c) in enumerate((("SCK", "GPIO 15, alle vier samen", SCK), ("WS", "GPIO 16, alle vier samen", WS), ("SD", "1 en 2 op GPIO 17, 3 en 4 op GPIO 18", SD12),
                               ("VDD", "3V3", RED), ("GND", "GND", BLACK), ("L/R", "1 en 3 op GND, 2 en 4 op 3V3; mag direct op het printje", BLACK))):
    x, y = x0 + (i // 3) * 420, y0 + 30 + 25 * (i % 3)
    text(x, y, a, 15, c, "start", "700")
    text(x + 45, y, b, 15, "#333", "start")

# het frame van voren
cx, cy = 340, 985
text(60, 790, "Waar hoort welke microfoon?", 18, anchor="start", weight="700")
text(60, 812, "Van voren gezien, zoals jij schiet", 15, "#555", "start")
rect(cx - 70, cy - 70, 140, 140, "none", "#8b9097", 4, 20)
text(cx, cy + 5, "kaart", 16, "#555")
for m, (sx, sy) in enumerate(((-1, -1), (1, -1), (1, 1), (-1, 1))):
    place, col = PLACE[m]
    x, y = cx + 96 * sx, cy + 96 * sy
    add(f'<line x1="{cx + 70 * sx}" y1="{cy + 70 * sy}" x2="{x}" y2="{y}" stroke="#8b9097" stroke-width="16"/>')
    add(f'<circle cx="{x}" cy="{y}" r="22" fill="{col}" stroke="#fff" stroke-width="3"/>')
    text(x, y + 8, str(m + 1), 22, "#fff", weight="700")
    text(x + 32 * sx, y + 6, place, 17, "#333", "start" if sx > 0 else "end", "700")
text(60, 1160, "In het echt zitten de zes pinnen in twee rijen van drie:", 15, "#555", "start")
text(60, 1181, "volg de namen op het printje, niet de volgorde hier.", 15, "#555", "start")
text(60, 1212, "Houd de draden kort, tot ongeveer 30 cm. Zet het breadboard dicht", 15, "#555", "start")
text(60, 1233, "onder het frame, uit de baan van het schot.", 15, "#555", "start")

Path(__file__).with_name("wiring.svg").write_text(
    f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
    f'font-family="Helvetica, Arial, sans-serif">\n' + "\n".join(out) + "\n</svg>\n")
print("wiring.svg")
