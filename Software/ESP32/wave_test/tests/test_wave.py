"""python3 tests/test_wave.py   Draait de echte sketch op de computer, en het rapport op wat eruit komt."""
import json
import math
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE.parent.parent / "shot_test")]
import shot_viewer as viewer
import wave_report as report

PEAK = .876                       # zo hoog komt de golf van host.cpp, als deel van zijn sterkte
TMP = tempfile.TemporaryDirectory()


def build(option):
    out = Path(TMP.name) / f"host{option}"
    subprocess.run(["c++", "-std=c++17", "-O2", "-w", *([f"-D{option}"] if option else []), "-I", HERE / "stub", "-o", out, HERE / "host.cpp"], check=True)
    return out


HOST = {option: build(option) for option in ("", "FACE", "INMP")}


def board(blast, hit, option="", spoil=None, decay=1500, loud=0):
    """Laat de sketch één geluid horen en geeft (golf, schot) zoals het logboek ze teruggeeft."""
    text = subprocess.run([HOST[option], str(blast), str(hit), str(decay), str(loud)], capture_output=True, text=True, check=True).stdout
    viewer.log_file = Path(TMP.name) / "log.jsonl"
    viewer.log_file.write_text("")
    viewer.args = type("A", (), {"first": True, "temp": 5.0})
    part = {"shot": None, "wave": None}
    for line in text.splitlines():
        if line.strip():
            viewer.take(spoil(line.strip()) if spoil else line.strip(), part)
    return report.load(viewer.log_file)


class T(unittest.TestCase):
    def test_hit(self):
        (wave, shot), = board(60, 1500)
        self.assertEqual((wave["board"], wave["errors"]), (1, 0))
        self.assertLess(wave["t0"], -39900)
        self.assertGreater(wave["t0"] + wave["dt"] * wave["count"], 99900)
        self.assertAlmostEqual(wave["dt"], 12.0, delta=.01)
        r = report.measure(wave, shot)
        self.assertEqual(r["pin"], 2)
        self.assertAlmostEqual(r["rest"], 2000, delta=3)
        self.assertAlmostEqual(r["level"], 1680, delta=30)
        self.assertLessEqual(abs(r["lag"]), 12)
        self.assertAlmostEqual(r["top"], 1500 * PEAK, delta=20)
        self.assertAlmostEqual(r["early"], 60 * PEAK, delta=4)
        self.assertAlmostEqual(r["period"], 100, delta=3)

    def test_dry_shot_is_a_wave_of_its_own(self):
        (wave, shot), = board(250, 0)
        self.assertEqual(wave["board"], 0)
        self.assertIsNone(shot)

    def test_soft_blast_does_not_hide_the_hit(self):
        (wave, shot), = board(250, 1500)
        self.assertEqual(wave["board"], 1)
        self.assertAlmostEqual(report.measure(wave, shot)["early"], 250 * PEAK, delta=8)

    def test_long_echo_does_not_overwrite_the_impact(self):
        (wave, shot), = board(60, 1500, decay=60000)       # duizenden omslagen: ruim een seconde over de lijn
        self.assertGreater(len(shot["changes"]), 3000)
        self.assertLess(wave["t0"], -39900)
        self.assertGreater(wave["t0"] + wave["dt"] * wave["count"], 99900)
        self.assertEqual(report.measure(wave, shot)["pin"], 2)

    def test_too_loud(self):
        (wave, shot), = board(0, 4000)
        self.assertTrue(report.measure(wave, shot)["clipped"])
        (wave, shot), = board(0, 1000)
        self.assertFalse(report.measure(wave, shot)["clipped"])

    def test_sensor_on_the_frame(self):
        (wave, shot), = board(0, 1500, "FACE")
        self.assertEqual((wave["pins"], wave["errors"]), (2, 0))
        self.assertAlmostEqual(report.measure(wave, shot, 0)["rest"], 2000, delta=3)
        self.assertAlmostEqual(report.measure(wave, shot, 1)["rest"], 2100, delta=3)

    def test_loudness_from_far_away(self):
        # 126 dB voor de nabije, die maar tot 120 dB gaat; de verre zit vier keer zo ver en hoort 12 dB minder
        (wave, shot), = board(60, 1500, "INMP", loud=2)
        self.assertLess(wave["mics"]["t0"], -39900)
        self.assertGreater(wave["mics"]["t0"] + wave["mics"]["dt"] * wave["mics"]["count"], 29900)
        shot["result"].update(x=0, y=0, status="good")
        near, far = report.loud(wave["mics"], shot, (100, 400))
        self.assertTrue(near["full"])
        self.assertFalse(far["full"])
        true = 120 + 20 * math.log10(2 * PEAK)
        self.assertAlmostEqual(near["expected"], true, delta=1)
        self.assertAlmostEqual(far["ky"], true - 20 * math.log10(130 / 100), delta=1)
        self.assertAlmostEqual(far["apart"], 300, delta=12)

    def test_loudness_without_overload(self):
        (wave, shot), = board(60, 1500, "INMP", loud=.5)
        shot["result"].update(x=0, y=0, status="good")
        near, far = report.loud(wave["mics"], shot, (100, 400))
        self.assertFalse(near["full"] or far["full"])
        self.assertAlmostEqual(near["db"], near["expected"], delta=1.5)

    def test_stick_on_the_other_side(self):
        (wave, shot), = board(60, 1500, "INMP", loud=.5)
        shot["result"].update(x=30, y=0, status="good")     # 30 mm naar rechts: dichter bij de ene, verder van de andere
        near, far = report.loud(wave["mics"], shot, (100, -400))
        self.assertAlmostEqual(near["dist"], math.hypot(70, 13), delta=.1)
        self.assertAlmostEqual(far["dist"], math.hypot(430, 13), delta=.1)

    def test_one_of_the_two_missing(self):
        (wave, shot), = board(60, 1500, "INMP", loud=-.5)
        near, far = report.loud(wave["mics"], shot, (100, 400))
        self.assertEqual((near["there"], far["there"]), (True, False))
        report.main(viewer.log_file)

    def test_mics_after_a_long_echo_and_a_dry_shot(self):
        (wave, shot), = board(60, 1500, "INMP", decay=60000, loud=1)
        self.assertLess(wave["mics"]["t0"], -39900)
        (wave, shot), = board(250, 0, "INMP", loud=.01)
        self.assertEqual((wave["board"], wave["mics"]["board"]), (0, 0))

    def test_damaged_line_is_not_kept(self):
        self.assertEqual(board(0, 1500, spoil=lambda s: s[:-9] if len(s) == 192 else s), [])

    def test_report_page(self):
        board(60, 1500)
        report.main(viewer.log_file)
        self.assertIn("<polyline", viewer.log_file.with_suffix(".html").read_text())


if __name__ == "__main__":
    unittest.main()
