"""Derive a small verified correction set from a reference Stage package."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

from prepared_bundle_source import CATALOG
from stage_resources import Library
from stage_dependency_index import NativeIndex


def build(package, cache, output, raw_store=None):
    output.mkdir(parents=True, exist_ok=True)
    with ZipFile(package) as old, tempfile.TemporaryDirectory(dir=output) as tmp:
        work = Path(tmp)
        prefix = "GakuStage/Assets/"
        old.extract(prefix + "StageResources.gsr", work)
        root = work / "GakuStage"
        installed = cache.parents[2] / "GakuLoader/plugins/GakuStage"
        os.environ["STAGE_ZSTD"] = str((installed / "Prepare/libzstd.dll").resolve())
        from stage_corrections import decode_native, expand, transform, digest, restore
        lib = Library(root / "Assets")
        lib.dll = Library(installed / "Assets").zstd()
        index = NativeIndex(CATALOG, cache, old.read("GakuStage/StageOctoObjects.tsv").decode())
        deps = {k[:-5]: set(lib.unpack(k).decode().split()) for k in lib.entries if k.endswith(".bundle.deps")}
        profiles = {k.removesuffix(".performance.json"): json.loads(lib.unpack(k))
                    for k in lib.entries if k.endswith(".performance.json")}
        targets, rows = {}, []
        with ZipFile(work / "corrections.zip", "w", ZIP_DEFLATED) as out:
            for path in sorted(old.namelist()):
                if not path.startswith(prefix) or not path.endswith(".bundle"):
                    continue
                name = Path(path).name
                original = old.read(path)
                header, plain = expand(original)
                selectors = {k for k, values in deps.items() if name in values}
                selectors.update(k + ".bundle" for k, v in profiles.items() if v.get("timeline") == name)
                if not selectors:
                    raise ValueError("Unreferenced variant: " + name)
                if name.endswith("-venue-effects.bundle"):
                    sources = [re.search(rb"tln_[a-z0-9_-]+", plain)[0].decode() + ".bundle"]
                elif name.startswith("gakustage_face_"):
                    stem = name.removeprefix("gakustage_face_").removesuffix(".bundle").removesuffix("_vocal")
                    pattern = re.escape(stem).replace("_cmmn_", "_[a-z0-9]{4}_")
                    sources = list(dict.fromkeys(x.decode() + ".bundle" for x in re.findall(pattern.encode(), plain)))
                else:
                    sources = [name.removeprefix("gakustage_no_tongue_").removeprefix("gakustage_rig_")
                               .replace("-stage-props.bundle", ".bundle")]
                meta = dict(bytes=len(original), sha256=digest(original), sources=[])
                targets[name] = meta
                bases = []
                for source in sources:
                    key, md5, size, obj = index.rows[source]
                    rel = f"{key%10}/{('A'+str(key)).encode().hex().upper()}/{md5}"
                    candidates = [cache / rel, cache / ("A" + md5)]
                    if raw_store:
                        candidates.append(raw_store / md5)
                    path_on_disk = next((p for p in candidates if p.is_file()), None)
                    if not path_on_disk:
                        raise FileNotFoundError(f"Missing native input {source} ({rel})")
                    raw = path_on_disk.read_bytes()
                    if len(raw) != size or hashlib.md5(raw).hexdigest() != md5:
                        raise ValueError(source)
                    local = work / "cache" / rel
                    local.parent.mkdir(parents=True, exist_ok=True)
                    local.write_bytes(raw)
                    index.objects[md5] = obj
                    masked = not raw.startswith(b"UnityFS")
                    meta["sources"].append(dict(name=source, relative=rel, bytes=size, sha256=digest(raw), masked=masked))
                    data = decode_native(raw, source[:-7])
                    if source == name:
                        if data != original:
                            raise ValueError("Unexpected original bundle: " + source)
                    else:
                        bases.append(expand(data)[1])
                    for selector in sorted(selectors):
                        rows.append((selector, name, len(original), digest(original), source, rel, size, digest(raw), int(masked)))
                if bases:
                    patch = transform(b"".join(bases), plain)
                    if len(patch) + len(header) >= len(original) // 4:
                        raise ValueError("Check native sources for " + name)
                    meta.update(header=header.hex(), expanded=len(plain), patch=digest(patch))
                    out.writestr(meta["patch"], patch)
            if not targets:
                raise ValueError("Expected a reference package with corrections")
            out.writestr("targets.json", json.dumps(targets, sort_keys=True))
        with ZipFile(work / "corrections.zip") as archive:
            for name, meta in targets.items():
                if restore(name, meta, archive, work / "cache") != old.read(prefix + name):
                    raise ValueError(name)
        (work / "corrections.tsv").write_bytes("".join("\t".join(map(str, row)) + "\n" for row in rows).encode())
        (work / "StageOctoObjects.tsv").write_bytes(index.encode())
        for name in ("corrections.zip", "corrections.tsv", "StageOctoObjects.tsv"):
            (work / name).replace(output / name)
        print("Verified", len(targets), "corrections,", len(rows), "input bindings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("package", "cache", "output", "--raw-store"):
        parser.add_argument(name, type=Path)
    build(**vars(parser.parse_args()))
