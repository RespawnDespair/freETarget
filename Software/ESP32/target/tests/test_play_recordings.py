"""The comparison itself: does it accept a good playback and refuse a bad one?"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from play_recordings import compare, hold, recordings  # noqa: E402


class Compare(unittest.TestCase):
    def setUp(self):
        self.name, self.changes, self.mapping = next(r for r in recordings() if len(r[1]) > 500)

    def test_same(self):
        for name, changes, mapping in recordings():
            self.assertEqual(compare(changes, hold(changes, 20), mapping)[0], [], name)

    def test_shifted_as_a_whole(self):
        self.assertEqual(compare(self.changes, [[t + 1000, s] for t, s in hold(self.changes, 20)], self.mapping)[0], [])

    def test_one_edge_late(self):
        late = hold(self.changes, 20)
        late[1][0] += 3
        self.assertTrue(compare(self.changes, late, self.mapping)[0])

    def test_one_microphone_lost(self):
        lost = [[t, s & 0b0111] for t, s in hold(self.changes, 20)]
        self.assertTrue(compare(self.changes, lost, self.mapping)[0])

    def test_hold(self):
        self.assertEqual(hold([[0, 1], [50, 0], [60, 1], [100, 0], [130, 1], [150, 0]], 20), [[0, 1], [120, 0], [130, 1], [170, 0]])

    def test_other_outcome(self):
        name, changes, mapping = next(r for r in recordings() if r[0] == "20261228_series1:1")
        self.assertTrue(any("outcome" in p for p in compare(changes, changes, mapping)[0]))


if __name__ == "__main__":
    unittest.main()
