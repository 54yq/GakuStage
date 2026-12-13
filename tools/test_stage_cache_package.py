import json
from pathlib import Path
import sqlite3
import tempfile
import unittest

from stage_asset_store import build, digest
from stage_cache_package import pack, paths, restore


class CachePackageTest(unittest.TestCase):
    def test_cache_and_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            db = root / "db"
            cache = root / "cache"
            store = root / "store"
            source = root / "input"
            package = root / "example.stagecache"
            files = {}
            conn = sqlite3.connect(db)
            conn.execute("CREATE TABLE entries(section,name,size,id,md5,object_name)")
            for key in range(3):
                name = f"GakuStage/Assets/{key}.bundle"
                data = b"UnityFS" + bytes([key]) * 512
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                files[name] = dict(bytes=len(data), sha256=digest(data))
                md5 = str(key) * 32
                conn.execute("INSERT INTO entries VALUES (2,?,?,?,?,'example')", (str(key), len(data), key, md5))
                raw = [data, bytes(256) + data[256:], data[:-1] + b"x"][key]
                obj = cache / paths(key, md5)[key % 2]
                obj.parent.mkdir(parents=True, exist_ok=True)
                obj.write_bytes(raw)
                if key == 1:
                    masked = obj
            conn.commit()
            conn.close()
            deps = "GakuStage/Assets/env_3d_live_test.bundle.deps"
            data = b"0.bundle\n1.bundle\n2.bundle\n"
            (source / deps).write_bytes(data)
            files[deps] = dict(bytes=len(data), sha256=digest(data))
            manifest = root / "manifest"
            manifest.write_text(json.dumps(dict(files=files)))
            build(store, manifest, source)
            pack(store, next(store.glob("catalogs/*.json")), db, cache, package)
            restore(package, cache, check_only=True)
            restore(package, cache, root / "out")
            for name in files:
                self.assertEqual((root / "out" / name).read_bytes(), (source / name).read_bytes())
            runtime = root / "runtime"
            restore(package, cache, runtime, db)
            self.assertFalse((runtime / "GakuStage/Assets/0.bundle").exists())
            self.assertTrue((runtime / "GakuStage/Assets/1.bundle").exists())
            self.assertTrue((runtime / "GakuStage/Assets/2.bundle").exists())
            index = (runtime / deps).with_suffix(".octo.tsv").read_text()
            self.assertEqual(index.split()[0], "0.bundle")
            masked.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "Missing or changed"):
                restore(package, cache, check_only=True)
            with self.assertRaisesRegex(ValueError, "Missing or changed"):
                restore(package, cache, root / "failed")
            self.assertFalse((root / "failed").exists())


if __name__ == "__main__":
    unittest.main()



