"""python3 -m unittest test_shot_analysis"""
import unittest
from shot_analysis import MICS, NAMES, judge, judge_first, ranges, repair, speed


def recording(events, chatter=20):
    """events: [(t0_us, {naam: vertraging_us})] -> omslagen zoals de sketch ze stuurt."""
    ev = []
    for t0, delays, n in [(e + (chatter,))[:3] for e in events]:
        for name, d in delays.items():
            for k in range(2 * n):
                ev.append((t0 + d + 40 * k, NAMES.index(name)))
    ev.sort()
    state, out = 0, []
    for t, bit in ev:
        state ^= 1 << bit
        out.append((t - ev[0][0], state))
    return out


def hit(x, y, temp=5.0, **late):
    return {n: r / speed(temp) + late.get(n, 0) for n, r in zip(NAMES, ranges(x, y))}


class T(unittest.TestCase):
    def test_positions(self):
        for p in ((0, 0), (40, -25), (-60, 60), (12, 55)):
            r = judge(recording([(0, hit(*p))]), 0)
            self.assertEqual(r["status"], "good")
            self.assertAlmostEqual(r["x"], p[0], delta=0.3)
            self.assertAlmostEqual(r["y"], p[1], delta=0.3)

    def test_muzzle_blast_before_and_after(self):
        muzzle = {n: 0 for n in NAMES}
        for t_m, t_h in ((0, 8000), (12000, 0)):
            r = judge(recording([(t_m, muzzle, 8), (t_h, hit(30, 20), 40)]), 0)
            self.assertAlmostEqual(r["x"], 30, delta=0.3)
            self.assertEqual(len(r["candidates"]), 2)

    def test_skipped_wave_is_bad(self):
        self.assertEqual(judge(recording([(0, hit(0, 0, N=130))]), 0)["status"], "bad")

    def test_limits(self):
        for late, status in ((12, 'good'), (30, 'fair'), (90, 'bad')):
            self.assertEqual(judge(recording([(0, hit(10, -20, E=late))]), 0)['status'], status)

    def test_missing_and_noise(self):
        d = hit(10, 10); d.pop("W")
        r = judge(recording([(0, d)]), 0)
        self.assertEqual((r["status"], r["missing"]), ("bad", "W"))
        self.assertEqual(judge(recording([(0, {"S": 0})]), 0)["status"], "noise")

    def test_idle_high(self):
        rec = [(t, s ^ 15) for t, s in recording([(0, hit(-20, 5))])]
        self.assertAlmostEqual(judge(rec, 15)["x"], -20, delta=0.3)

    def test_first_sound_is_the_shot(self):
        r = judge_first(recording([(0, hit(30, 20), 3)]), 0)       # ook met maar een paar pulsen
        self.assertEqual((r["status"], r["early_ms"]), ("good", None))
        self.assertAlmostEqual(r["x"], 30, delta=0.3)
        self.assertAlmostEqual(r["y"], 20, delta=0.3)

    def test_first_sound_reports_the_rifle(self):
        for muzzle in ({n: 0 for n in NAMES}, {"E": 0}):           # knal op alle vier, of op een
            r = judge_first(recording([(0, muzzle, 2), (6000, hit(30, 20), 40)]), 0)
            self.assertEqual(r["status"], "bad")
            self.assertAlmostEqual(r["early_ms"], 6.0, delta=0.5)
            self.assertIn("te gevoelig", r["reason"])

    def test_first_sound_missing_and_noise(self):
        d = hit(10, 10); d.pop("W")
        r = judge_first(recording([(0, d)]), 0)
        self.assertEqual((r["status"], r["missing"]), ("bad", "W"))
        self.assertEqual(judge_first(recording([(0, {"S": 0})]), 0)["status"], "noise")

    def test_one_microphone_too_early_is_repaired(self):
        """Eén microfoon slaat al om op een zwak geluid vooraf; zijn latere puls is de echte."""
        d = hit(-38, 36)
        p = {n: [t, t + 105, t + 215] for n, t in d.items()}
        p["N"] = [d["N"] - 215, d["N"] - 150, d["N"], d["N"] + 110]
        fix = repair(p, speed(5))
        self.assertEqual(fix["early"], "N")
        self.assertAlmostEqual(fix["x"], -38, delta=0.3)
        self.assertAlmostEqual(fix["y"], 36, delta=0.3)

    def test_nothing_to_repair_with(self):
        self.assertIsNone(repair({n: [t] for n, t in hit(0, 0, N=-60).items()}, speed(5)))

    def test_repair_shows_in_the_verdict(self):
        d = hit(-38, 36)
        early = {"N": d["N"] - 215}
        r = judge_first(recording([(0, early, 1), (0, d, 20)]), 0)
        self.assertEqual((r["status"], r["early"]), ("fair", "N"))
        self.assertAlmostEqual(r["x"], -38, delta=0.3)

    def test_small_deviation_is_repaired_too(self):
        """45 us te vroeg heet nog 'matig', maar schuift de plek al bijna een centimeter op."""
        d = hit(-24, -15)
        r = judge_first(recording([(0, {"W": d["W"] - 45}, 1), (0, d, 20)]), 0)
        self.assertEqual((r["status"], r["early"]), ("fair", "W"))
        self.assertAlmostEqual(r["x"], -24, delta=0.3)
        self.assertAlmostEqual(r["y"], -15, delta=0.3)


if __name__ == "__main__":
    unittest.main()
