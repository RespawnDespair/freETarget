"""python3 tests/test_wave.py   Draait de echte sketch op de computer, en het rapport op wat eruit komt."""
import json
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


def build(face):
    out = Path(TMP.name) / f"host{face}"
    subprocess.run(["c++", "-std=c++17", "-O2", "-w", *(["-DFACE"] if face else []), "-I", HERE / "stub", "-o", out, HERE / "host.cpp"], check=True)
    return out


HOST = {face: build(face) for face in (False, True)}


def board(blast, hit, face=False, spoil=None, decay=1500):
    """Laat de sketch één geluid horen en geeft (golf, schot) zoals het logboek ze teruggeeft."""
    text = subprocess.run([HOST[face], str(blast), str(hit), str(decay)], capture_output=True, text=True, check=True).stdout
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
        (wave, shot), = board(0, 1500, face=True)
        self.assertEqual((wave["pins"], wave["errors"]), (2, 0))
        self.assertAlmostEqual(report.measure(wave, shot, 0)["rest"], 2000, delta=3)
        self.assertAlmostEqual(report.measure(wave, shot, 1)["rest"], 2100, delta=3)

    def test_damaged_line_is_not_kept(self):
        self.assertEqual(board(0, 1500, spoil=lambda s: s[:-9] if len(s) == 192 else s), [])

    def test_report_page(self):
        board(60, 1500)
        report.main(viewer.log_file)
        self.assertIn("<polyline", viewer.log_file.with_suffix(".html").read_text())


if __name__ == "__main__":
    unittest.main()
