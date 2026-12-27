"""Tests voor de nagebouwde meetmethode van freETarget minimalist."""
import math
import unittest

from minimal import compute_hit, first_edges, simulate, speed


def exact(x, y, c, sensor=260.0, z=13.0):
    r = sensor / 2 / math.sqrt(2)
    mics = {"N": (-r, r), "E": (r, r), "S": (r, -r), "W": (-r, -r)}
    return {n: math.hypot(math.hypot(x - a, y - b), z) / c * 1000 for n, (a, b) in mics.items()}


class ComputeHit(unittest.TestCase):
    def test_exact_times_give_the_hole_back(self):
        for hole in ((0, 0), (20, -10), (-35, 25)):
            x, y = compute_hit(exact(*hole, 335.4), 335.4)
            self.assertLess(math.dist((x, y), hole), 0.5, hole)


class FirstEdges(unittest.TestCase):
    # [tijd us, stand]; bit 0..3 = N, E, S, W
    def test_takes_first_edge_of_each_mic_and_ignores_the_rest(self):
        changes = [[0, 1], [100, 3], [150, 2], [200, 6], [250, 14], [400, 15]]
        self.assertEqual(first_edges(changes, 0, "NESW", rising=True),
                         {"N": 0, "E": 100, "S": 200, "W": 250})

    def test_mic_later_than_one_ms_counts_as_missing(self):
        changes = [[0, 1], [100, 3], [200, 7], [2500, 15]]
        self.assertNotIn("W", first_edges(changes, 0, "NESW", rising=True))


class Simulate(unittest.TestCase):
    def test_sharp_loud_sound_with_equal_mics_is_accurate(self):
        r = simulate((15, -10), ratio=20, rise=0.1, spread_db=0, seed=1)
        self.assertLess(math.dist(r, (15, -10)), 3)

    def test_too_quiet_gives_nothing(self):
        self.assertIsNone(simulate((0, 0), ratio=0.5, rise=1, spread_db=0, seed=1))


if __name__ == "__main__":
    unittest.main()
