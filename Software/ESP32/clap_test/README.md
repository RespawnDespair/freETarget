# clap_test

Do two INMP441 hear the same sound, and does the difference in time fit the distance between them?
`./start.sh` puts the sketch on the board and shows each clap at http://localhost:8765. Without a board:
`uv run --with numpy python claps.py recordings/20261230_beyond_L.json`.

Positive means L (L/R on GND) heard it first. 1 ms is 34.3 cm.

## 30 December 2026, loose on a desk, 36 cm apart

| Clapped | Expected | Measured |
|---|---|---|
| beyond L, 15 times | L first, at most 36 cm | L first, 29 to 33.5 cm |
| in the middle, 3 times | together | 0.3 to 2.3 cm |
| beyond R, 3 times | R first, at most 36 cm | +16, +4 and -37 cm: not reliable |

- Both work and show no fixed difference in time.
- Beyond R the two waves look too little alike to compare. The cause is not known. R was 9 to 10 dB louder there.
- A clap swells slowly. Taking the moment it passes a threshold gave 20 to 49 cm for the first row; sliding one wave
  along the other is what the table shows. Whether that also holds for the impact of a pellet has not been measured.
- Hands are not a point and were placed by eye, so this says nothing about the accuracy in millimetres.
