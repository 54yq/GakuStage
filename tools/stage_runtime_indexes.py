"""Generate Stage native mount indexes from verified cache package references."""
from contextlib import closing
from pathlib import Path
import json
import re
import sqlite3
from zipfile import ZipFile

from stage_asset_store import checked, digest, validate

ASSETS = "GakuStage/Assets/"
OBJECTS = "GakuStage/StageOctoObjects.tsv"


def compatible(name, raw, header):
    if not header:
        return raw.startswith(b"UnityFS")
    stem = Path(name).stem.encode("ascii")
    if not stem or len(raw) < 256 or raw.startswith(b"UnityFS"):
        return False
    mask = bytearray(len(stem) * 2)
    for i, value in enumerate(stem):
        mask[i * 2] = value
        mask[-1 - i * 2] = 255 - value
    seed = 0x9b
    for value in mask:
        seed = ((seed >> 1) | ((seed & 1) << 7)) ^ value
    decoded = bytes(b ^ seed ^ mask[i % len(mask)] for i, b in enumerate(raw[:256]))
    return decoded.startswith(b"UnityFS") and decoded == bytes.fromhex(header)


def plan(z, files, refs, cache, database):
    from stage_cache_package import paths
    validate(files)

    def read(name):
        if name not in files:
            return b""
        meta = files[name]
        return checked(name, z.read("objects/" + meta["sha256"]), meta)

    owners = {}
    for path in files:
        if path.startswith(ASSETS) and path.endswith(".bundle.deps"):
            root = path[:-5]
            names = read(path).decode("utf-8-sig").splitlines()
            if Path(root).name.startswith("env_3d_live_") and not root.endswith(
                    ("-stage-performance.bundle", "-stage-timeline.bundle")):
                names.append(Path(root).name)
            for name in names:
                if name:
                    owners.setdefault(ASSETS + name, set()).add(root + ".octo.tsv")
    objects = dict(line.split() for line in read(OBJECTS).decode("ascii").splitlines())
    changes = {}
    omitted = set()
    with closing(sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True)) as db:
        for name in sorted(refs.keys() & owners.keys()):
            ref = refs[name]
            key, md5 = ref["key"], ref["md5"]
            choices = paths(key, md5)
            for relative in choices:
                path = cache / relative
                if path.is_file():
                    raw = path.read_bytes()
                    if digest(raw) == ref["raw"]:
                        break
            else:
                continue
            if not compatible(name, raw, ref["header"]):
                continue
            header = bytes.fromhex(ref["header"])
            checked(name, header + raw[len(header):], files[name])
            row = db.execute("SELECT object_name FROM entries WHERE section=2 AND id=? "
                             "AND name=? AND md5=? AND size=? ORDER BY object_name LIMIT 1",
                             (key, Path(name).stem, md5, len(raw))).fetchone()
            if not row or not re.fullmatch(r"[a-zA-Z0-9_-]+", row[0] or ""):
                continue
            objects.setdefault(md5, row[0])
            prefix = "masked:" if header else ""
            line = f"{Path(name).name}\t{prefix}{choices[0]}\t{len(raw)}\t{ref['raw']}"
            for target in owners[name]:
                changes.setdefault(target, {})[Path(name).name] = line
            omitted.add(name)
    overlay = {}
    for target, replacements in changes.items():
        before = read(target)
        lines = before.decode("utf-8-sig").splitlines()
        out = []
        for line in lines:
            if line.strip():
                key = line.split()[0]
                out.append(replacements.pop(key, line))
        out.extend(replacements.values())
        after = ("\n".join(out) + "\n").encode("ascii")
        if after.splitlines() != before.splitlines():
            overlay[target] = after
    out = "".join(f"{k}\t{v}\n" for k, v in sorted(objects.items())).encode("ascii")
    if out != read(OBJECTS):
        overlay[OBJECTS] = out
    return overlay, omitted


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("package", "cache", "database", "output"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    with ZipFile(args.package) as z:
        files = json.loads(z.read("catalog.json"))["files"]
        refs = json.loads(z.read("cache.json"))
        overlay, omitted = plan(z, files, refs, args.cache, args.database)
    args.output.mkdir(parents=True, exist_ok=False)
    for name, data in overlay.items():
        path = args.output / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    print("indexes", len(overlay), "reusable", len(omitted),
          "bytes", sum(files[n]["bytes"] for n in omitted))

