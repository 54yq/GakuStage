"""Create and restore a cache-dependent Stage release using the verified asset store."""
import argparse
from contextlib import closing
import json
from pathlib import Path
import re
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

from stage_asset_store import blob, checked, decode, digest, validate


def paths(key, md5):
    if not re.fullmatch("[a-f0-9]{32}", md5) or not isinstance(key, int) or key < 0:
        raise ValueError("Invalid Octo entry")
    return [f"{key % 10}/{('A' + str(key)).encode().hex().upper()}/{md5}", "A" + md5]


def match(cache, rows, data):
    for key, md5 in rows:
        for relative in paths(key, md5):
            path = cache / relative
            if not path.is_file() or path.stat().st_size != len(data):
                continue
            raw = path.read_bytes()
            if raw == data:
                header = ""
            elif (len(data) > 256 and data.startswith(b"UnityFS") and
                  memoryview(raw)[256:] == memoryview(data)[256:]):
                header = data[:256].hex()
            else:
                continue
            return dict(key=key, md5=md5, raw=digest(raw), header=header)


def pack(store, catalog, db, cache, output):
    import sqlite3
    raw = catalog.read_bytes()
    index = json.loads(raw)
    if index["format"] != 1 or digest(raw) != catalog.stem:
        raise ValueError("Invalid asset catalog")
    files = index["files"]
    validate(files)
    candidates = {}
    with closing(sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)) as conn:
        for name, size, key, md5 in conn.execute(
                "SELECT name,size,id,md5 FROM entries WHERE section=2 AND length(md5)=32 ORDER BY id"):
            candidates.setdefault((name, size), []).append((key, md5))
    refs = {}
    stored = set()
    partial = output.with_suffix(output.suffix + ".partial")
    with ZipFile(partial, "x", ZIP_DEFLATED, compresslevel=1) as z:
        for name, meta in sorted(files.items()):
            key = meta.get("recipe", meta["sha256"])
            data = blob(store, key).read_bytes()
            if digest(data) != key:
                raise ValueError(name)
            if name.endswith(".bundle") and "recipe" not in meta:
                rows = candidates.get((Path(name).stem, len(data)), ())
                ref = match(cache, rows, data)
                if ref:
                    refs[name] = ref
                    continue
            if key not in stored:
                z.writestr("objects/" + key, data)
                stored.add(key)
        z.writestr("catalog.json", raw)
        z.writestr("cache.json", json.dumps(refs, sort_keys=True))
    if output.exists():
        raise FileExistsError(output)
    partial.rename(output)
    print("cached", len(refs), "bytes", sum(files[n]["bytes"] for n in refs),
          "archive", output.stat().st_size)


def cached(cache, ref):
    for relative in paths(ref["key"], ref["md5"]):
        path = cache / relative
        if path.is_file():
            raw = path.read_bytes()
            if digest(raw) == ref["raw"]:
                header = bytes.fromhex(ref["header"])
                return header + raw[len(header):] if header else raw


def check_sources(cache, refs, timelines):
    seen = set()
    failed = []
    for group in (refs, timelines):
        for name, ref in group.items():
            key = (ref["key"], ref["md5"], ref["raw"])
            if key in seen:
                continue
            seen.add(key)
            if cached(cache, ref) is None:
                failed.append(ref.get("source", name))
    if failed:
        raise ValueError(f"Missing or changed cache ({len(failed)}). Use full package.\n"
                         + "\n".join(failed))
    print("cache sources verified", len(seen))


def restore(package, cache, output=None, runtime_db=None, *, check_only=False):
    if output and output.exists():
        raise FileExistsError(output)
    with ZipFile(package) as z:
        index = json.loads(z.read("catalog.json"))
        if index["format"] != 1:
            raise ValueError("Unsupported catalog")
        files = index["files"]
        validate(files)
        refs = json.loads(z.read("cache.json"))
        if not refs.keys() <= files.keys():
            raise ValueError("Unknown cache entry")
        timelines = json.loads(z.read("timelines.json")) if "timelines.json" in z.namelist() else {}
        if timelines:
            if not timelines.keys() <= files.keys() or refs.keys() & timelines.keys():
                raise ValueError("Invalid timeline references")
        if check_only or (output and timelines):
            check_sources(cache, refs, timelines)
            if check_only:
                return
        if timelines:
            from stage_timeline_delta import restore_timeline
        overlay, omitted = {}, set()
        if runtime_db:
            from stage_runtime_indexes import plan
            overlay, omitted = plan(z, files, refs, cache, runtime_db)
            validate({**files, **{k: {} for k in overlay}})
        if output:
            output.parent.mkdir(parents=True, exist_ok=True)
            temp = Path(tempfile.mkdtemp(dir=output.parent, prefix=output.name + ".partial-"))
        last = None
        missing = []
        for name, meta in sorted(files.items(), key=lambda i: i[0] not in refs):
            if name in refs:
                data = cached(cache, refs[name])
                if data is None:
                    missing.append(name)
                    continue
            elif missing:
                break
            elif name in timelines:
                ref = timelines[name]
                data = restore_timeline(name, meta, ref, cache, z.read("patches/" + ref["patch"]))
            elif "recipe" in meta:
                parent = meta["base"]
                if parent != last:
                    base = z.read("objects/" + files[parent]["sha256"])
                    last = parent
                recipe = z.read("objects/" + meta["recipe"])
                if digest(recipe) != meta["recipe"]:
                    raise ValueError(name)
                data = decode(base, recipe)
            else:
                data = z.read("objects/" + meta["sha256"])
            checked(name, data, meta)
            if name in omitted or name in overlay:
                continue
            if output and not missing:
                path = temp / name
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open("xb") as f:
                    f.write(data)
        if missing:
            raise ValueError(f"Missing or changed cache ({len(missing)}). Use full package.\n"
                             + "\n".join(missing))
        if output:
            for name, data in overlay.items():
                path = temp / name
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open("xb") as f:
                    f.write(data)
            temp.rename(output)
        if runtime_db:
            print("runtime indexes", len(overlay), "omitted", len(omitted),
                  "saved bytes", sum(files[k]["bytes"] for k in omitted))
        print("verified", len(files), "cached", len(refs), "timelines", len(timelines))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    for action in ("pack", "check", "verify", "restore"):
        cmd = sub.add_parser(action)
        cmd.add_argument("package", type=Path)
        cmd.add_argument("cache", type=Path)
        if action == "pack":
            for arg in ("store", "catalog", "db"):
                cmd.add_argument(arg, type=Path)
        if action in ("verify", "restore"):
            cmd.add_argument("--runtime-db", type=Path)
        if action == "restore":
            cmd.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.action == "pack":
        pack(args.store, args.catalog, args.db, args.cache, args.package)
    elif args.action == "check":
        restore(args.package, args.cache, check_only=True)
    else:
        restore(args.package, args.cache, getattr(args, "output", None), args.runtime_db)
