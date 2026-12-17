"""Regression coverage for a previously unseen Octo payload, with no original download."""
import unittest
from stage_timeline_delta import PAGE, LANES, recovery_record, recover_base


class LocalRebuild(unittest.TestCase):
    def setUp(self):
        import random
        self.base = random.Random(47).randbytes((LANES + 3) * PAGE + 63)
        self.record = recovery_record(self.base)

    def test_move_or_replace_bytes(self):
        for updated in (self.base, self.base[:4531]+b'new'+self.base[4531:],
                        self.base[:6500]+self.base[8271:], self.base[:-2]+b'xy'):
            with self.subTest(size=len(updated)):
                self.assertEqual(recover_base(updated,self.record),self.base)

    def test_two_missing_pages_in_one_lane_fail_closed(self):
        bad = bytearray(self.base)
        bad[5] ^= 1
        bad[5 + LANES * PAGE] ^= 1
        with self.assertRaises(ValueError):
            recover_base(bytes(bad), self.record)

    def test_mismatched_recovery_data_is_rejected(self):
        record = bytearray(self.record)
        record[-LANES * PAGE] ^= 1
        with self.assertRaises(ValueError):
            recover_base(b'X'+self.base[1:], bytes(record))


if __name__ == '__main__':
    unittest.main()
