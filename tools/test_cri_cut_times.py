import unittest
from prepare_roar_timeline import cri_cut_times


def marker(kind, time):
    return {"type": f"CampusCriVideo{kind}Marker", "time": time}


class CriCuts(unittest.TestCase):
    def test_aliases_on_same_track(self):
        self.assertEqual(cri_cut_times([marker("Sync", 2), marker("Reset", 0),
                                        marker("Reset", 2), marker("Sync", 2.001)]),
                         [0, 2, 2.001])

    def test_unrelated_marker_name_is_not_a_type(self):
        self.assertEqual(cri_cut_times([{"type": "Other", "time": 1,
                                         "name": "CampusCriVideoResetMarker"}]), [])
        self.assertEqual(cri_cut_times([]), [])

    def test_unknown_or_invalid_does_not_drop_video(self):
        for bad in [marker("Unknown", 1), marker("Reset", None),
                    marker("Sync", float("nan")), marker("Sync", float("inf"))]:
            with self.assertWarns(RuntimeWarning):
                self.assertEqual(cri_cut_times([bad, marker("Sync", 3)]), [3])


if __name__ == "__main__":
    unittest.main()
