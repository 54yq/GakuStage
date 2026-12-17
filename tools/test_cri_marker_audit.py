import unittest
from cri_marker_audit import verify_cuts


class MarkerParity(unittest.TestCase):
    native = {"a.usm": [0, 2.5], "b.usm": [3], "empty.usm": []}

    def profile(self, **changes):
        rows = {**self.native, **changes}
        return {"nativeScreenSources": [{"movieName": k, "markers": v}
                                        for k, v in rows.items() if v is not None]}

    def test_exact_and_zero(self):
        self.assertEqual(verify_cuts(self.native, self.profile(), "live"), 3)
        self.assertEqual(verify_cuts({}, {}, "without_video"), 0)

    def test_wrong_video_same_global_times(self):
        with self.assertRaisesRegex(ValueError, r"a.usm: missing seconds \[2.5\]"):
            verify_cuts(self.native, self.profile(**{"a.usm": [0], "b.usm": [2.5, 3]}), "live")

    def test_missing_binding_or_adapter(self):
        for p in [self.profile(**{"empty.usm": None}), {}]:
            with self.assertRaisesRegex(ValueError, "missing video"):
                verify_cuts(self.native, p, "live")

    def test_wrong_times(self):
        for times in [[0], [0, 2.51], [0, 2.5, 2.5], [0, float("nan")], ["0", 2.5]]:
            with self.subTest(times=times), self.assertRaises(ValueError):
                verify_cuts(self.native, self.profile(**{"a.usm": times}), "live")

    def test_duplicate_or_extra_video(self):
        p = self.profile()
        p["nativeScreenSources"] *= 2
        for bad in [p, self.profile(**{"extra.usm": []})]:
            with self.assertRaises(ValueError):
                verify_cuts(self.native, bad, "live")


if __name__ == "__main__":
    unittest.main()
