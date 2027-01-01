"""Exercise both UnityFS block-table layouts, prefix patch and corruption handling."""
import struct
from pathlib import Path
import tempfile
import unittest

from stage_asset_store import digest
from stage_cache_package import paths

try:
    import stage_timeline_delta as delta
except (ModuleNotFoundError, OSError):
    delta = None


def sample(content, at_end):
    info = bytes(16) + struct.pack(">IIIH", 1, len(content), len(content), 0)
    start = b"UnityFS\0" + struct.pack(">I", 8) + b"5.x.x\x000.0.0\x00"
    header = start + struct.pack(">QIII", 48 + len(info) + len(content),
                                 len(info), len(info), 192 if at_end else 64)
    return header.ljust(48, b"\0") + (content + info if at_end else info + content)


@unittest.skipUnless(delta, "Install lz4 and set STAGE_ZSTD for timeline tests")
class TimelineTest(unittest.TestCase):
    def test_sources(self):
        self.assertEqual(delta.source_name("env_3d_prod_hifstage-00-00-noon-actor-stage-timeline.bundle"), "tln_hif_final-001_battle")
        self.assertEqual(delta.source_name("env_3d_prod_hifstage-00-00-noon-exam-final02-actor-stage-timeline.bundle"),
                         "tln_hif_final-002_battle")
        for mode in ("", "-actor"):
            key = f"env_3d_live_hifstage-00-00-noon{mode}-stage-timeline.bundle"
            self.assertEqual(delta.source_name(key), "tln_hif_final-001_battle")
        self.assertEqual(delta.source_name("roar-stage-performance.bundle"), "tln_live_jsna-006")
        self.assertIsNone(delta.source_name("external-stage-timeline.bundle"))

    def test_lossless(self):
        with tempfile.TemporaryDirectory() as tmp:
            cache = Path(tmp)
            base = bytes(range(256)) * 256
            source = sample(base, False)
            target = sample(base[:2048] + b"stage" + base[2048:], True)
            header, plain = delta.expand(target)
            patch = struct.pack(">I", len(header)) + header + delta.transform(base, plain)
            ref = dict(key=1, md5="1"*32, header="", raw=digest(source),
                       expanded=len(plain), patch=digest(patch))
            meta = dict(bytes=len(target), sha256=digest(target))
            path = cache / paths(1, ref["md5"])[1]
            path.write_bytes(source)
            self.assertEqual(delta.restore_timeline("test", meta, ref, cache, patch), target)
            with self.assertRaisesRegex(ValueError, "Damaged patch"):
                delta.restore_timeline("test", meta, ref, cache, patch[:-1])
            path.write_bytes(source[:-1])
            with self.assertRaisesRegex(ValueError, "Missing native"):
                delta.restore_timeline("test", meta, ref, cache, patch)


if __name__ == "__main__":
    unittest.main()

