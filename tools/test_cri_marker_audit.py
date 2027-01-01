import unittest
from cri_marker_audit import verify_cuts, verify_exam_binding
from exam_profiles import LOCATIONS


class ExamBindings(unittest.TestCase):
    def test_request_and_scene_are_both_required(self):
        for entry, scene in LOCATIONS.items():
            with self.subTest(entry=entry):
                label = entry + ".performance.json"
                selector = (scene if entry.endswith("-exam") else entry) + ".bundle"
                profile = {"stage": scene, "timeline": "selected.bundle"}
                bindings = {selector: {"selected.bundle"}}
                verify_exam_binding(label, profile, bindings)
                with self.assertRaisesRegex(ValueError, "mismatched scene"):
                    verify_exam_binding(label, dict(profile, stage="other"), bindings)
                with self.assertRaisesRegex(ValueError, "no scene binding"):
                    verify_exam_binding(label, dict(profile, timeline="other.bundle"), bindings)
                if selector != scene + ".bundle":
                    with self.assertRaisesRegex(ValueError, "no scene binding"):
                        verify_exam_binding(label, profile, {scene + ".bundle": {"selected.bundle"}})

    def test_unregistered_exam(self):
        profile = {"stage": "unknown", "timeline": "selected.bundle"}
        with self.assertRaisesRegex(ValueError, "unknown exam entry"):
            verify_exam_binding("unknown.performance.json", profile, {"unknown.bundle": {"selected.bundle"}})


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
