"""Reconstruct Stage variants from verified local Octo inputs. No network access."""
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
if __name__ == "__main__":
    os.environ["STAGE_ZSTD"] = str(ROOT / "libzstd.dll")
from stage_timeline_delta import decode_native, expand, transform, rebuild
from stage_asset_store import checked, digest


def native(cache, source):
    relative = source["relative"]
    if not re.fullmatch(r"[0-9]/[A-F0-9]+/[a-f0-9]{32}", relative):
        raise ValueError(relative)
    for path in (cache / relative, cache / ("A" + relative[-32:])):
        if path.is_file() and path.stat().st_size == source["bytes"]:
            raw = path.read_bytes()
            if digest(raw) == source["sha256"] and hashlib.md5(raw).hexdigest() == relative[-32:]:
                return decode_native(raw, source["name"].removesuffix(".bundle"))
    raise ValueError("Missing or changed native input: " + source["name"])


def restore(name, meta, archive, cache):
    inputs = (native(cache, s) for s in meta["sources"])
    if "patch" not in meta:
        return checked(name, next(inputs), meta)
    base = b"".join(expand(data)[1] for data in inputs)
    patch = archive.read(meta["patch"])
    if digest(patch) != meta["patch"]:
        raise ValueError("Invalid correction delta")
    plain = transform(base, patch, meta["expanded"])
    return checked(name, rebuild(bytes.fromhex(meta["header"]), plain), meta)


def generate(root, cache, names):
    assets = root.parent / "Assets"
    with ZipFile(root / "corrections.zip") as archive:
        targets = json.loads(archive.read("targets.json"))
        for name in names:
            if not re.fullmatch(r"[a-z0-9_-]+\.bundle", name):
                raise ValueError(name)
            meta = targets[name]
            target = assets / name
            if target.is_symlink():
                raise ValueError(name)
            if target.exists():
                checked(name, target.read_bytes(), meta)  # Never overwrite a user variant.
                continue
            data = restore(name, meta, archive, cache)
            with tempfile.TemporaryDirectory(dir=assets) as temp:
                path = Path(temp) / name
                path.write_bytes(data)
                checked(name, path.read_bytes(), meta)
                try:
                    if os.name == "nt":
                        path.rename(target)
                    else:
                        os.link(path, target)
                except FileExistsError:
                    checked(name, target.read_bytes(), meta)


if __name__ == "__main__":
    generate(ROOT, ROOT.parents[3] / "octo/v1/400", sys.argv[1:])
