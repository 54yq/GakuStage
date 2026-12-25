"""Offline tests with synthetic curves and feature vectors (no game files required)."""
import unittest
import numpy as np
from vocal_mouth import MOUTH, fit_duplicates, keys, mouth_groups, sample


def track(singer):
    return dict(character=singer, weights=[[idx, [[0, 0, 0, 0, 100 if idx == 42 else 0],
                                                   [1, 0, 0, 0, 0]]] for idx in range(84)])


class MouthTest(unittest.TestCase):
    def test_plateau(self):
        values = np.array([0., 0., 1., 1., 1., 0., 0.])
        actual = sample(dict(weights=[[61, keys(values)]]), np.arange(len(values))/30, [61])
        np.testing.assert_allclose(actual[:, 0], values*100, atol=.001)

    def test_eyes_and_redundant_keys_do_not_disguise_a_duplicate(self):
        a, b = track("a"), track("b")
        b["weights"][0][1][0][-1] = 88
        b["weights"][42][1].insert(1, [.5, 0, 0, 0, 100])
        self.assertEqual(mouth_groups([a, b]), [["a", "b"]])

    def test_fit_only_requested_duplicate(self):
        a, b, c = [track(s) for s in "abc"]
        c["weights"][64][1][0][-1] = 90
        a["weights"][0][1][0][-1] = 99
        color = np.ones((30, 2))
        gate = np.zeros(30)
        gate[10:20] = 1
        who = fit_duplicates([a, b, c], track("base")["weights"],
                             {"a": ([61, 64], np.eye(2), np.zeros(2))},
                             {"a": (gate, color)}, {"a", "c"})
        self.assertEqual(who, ["a"])
        self.assertEqual(b, track("b"))
        self.assertEqual(c["weights"][64][1][0][-1], 90)
        self.assertEqual(a["weights"][0][1][0][-1], 99)
        poses = sample(a, np.arange(30)/30, MOUTH)
        self.assertTrue(np.allclose(poses.sum(axis=1), 100, atol=1.01))
        self.assertAlmostEqual(poses[0, 1], 100)
        self.assertAlmostEqual(poses[14, 1], 0)
        self.assertAlmostEqual(poses[-1, 1], 100)


if __name__ == "__main__":
    unittest.main()
