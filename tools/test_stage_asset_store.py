import json
from pathlib import Path
import tempfile
import unittest

import stage_asset_store as assets


class AssetTest(unittest.TestCase):
    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "input"
            store = root / "store"
            manifest = root / "manifest.json"
            files = {}
            for stage, indent in [("a", None), ("b", 2)]:
                for suffix in ["", "-vocal-alt"]:
                    name = f"GakuStage/Assets/{stage}{suffix}.performance.json"
                    text = json.dumps({"audio": suffix, "data": ["音" * 512]},
                                      ensure_ascii=False, indent=indent, separators=(",", ":"))
                    data = text.replace("\n", "\r\n").encode()
                    path = source / name
                    path.parent.mkdir(exist_ok=True, parents=True)
                    path.write_bytes(data)
                    files[name] = dict(bytes=len(data), sha256=assets.digest(data))
            manifest.write_text(json.dumps(dict(files=files)))
            assets.build(store, manifest, source)
            assets.build(store, manifest, source)
            catalog, = (store / "catalogs").glob("*.json")
            entries = json.loads(catalog.read_bytes())["files"]
            self.assertEqual(sum("recipe" in v for v in entries.values()), 2)
            assets.export(store, catalog, root / "full")
            for key in files:
                self.assertEqual((root / "full" / key).read_bytes(), (source / key).read_bytes())
            files[name]["sha256"] = "0" * 64
            manifest.write_text(json.dumps(dict(files=files)))
            assets.export(store, catalog, root / "patch", manifest)
            self.assertEqual(list((root / "patch").rglob("*.json")), [root / "patch" / name])
            files["GakuStage/obsolete"] = files[name]
            manifest.write_text(json.dumps(dict(files=files)))
            with self.assertRaises(ValueError):
                assets.export(store, catalog, root / "invalid", manifest)
            assets.blob(store, entries[name]["recipe"]).write_bytes(b"bad")
            with self.assertRaises(ValueError):
                assets.export(store, catalog)


if __name__ == "__main__":
    unittest.main()
