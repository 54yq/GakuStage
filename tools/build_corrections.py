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


def refresh_corrections(installed, cache, assets, names, bindings=None, *, retired=()):
    """Refresh existing corrections or register explicit scene-to-source bindings."""
    source = installed / "Prepare"
    dest = assets.parent / "Prepare"
    if source.resolve() == dest.resolve():
        raise ValueError("Use an isolated build directory")
    table, archive = source / "corrections.tsv", source / "corrections.zip"
    if not bindings and not table.exists() and not archive.exists():
        return
    os.environ["STAGE_ZSTD"] = str((source / "libzstd.dll").resolve())
    from stage_corrections import digest, expand, native, restore, transform
    rows = [line.split("\t") for line in table.read_text("utf8").splitlines()]
    dest.mkdir(exist_ok=True)
    with ZipFile(archive) as old:
        targets = json.loads(old.read("targets.json"))
        # Register new outputs as well as refreshing existing ones. Several
        # selectors can share an output, and identical patches are stored once.
        if bindings:
            if set(bindings) != set(names):
                raise ValueError("Incomplete timeline bindings")
            # Only retire explicit old selector/target pairs after a migration.
            # Other selectors may still need the same target and patch.
            rows = [r for r in rows if tuple(r[:2]) not in retired]
            for key in {key for _, key in retired} - {r[1] for r in rows}:
                targets.pop(key, None)
            rows = [r for r in rows if r[1] not in bindings]
            for key, (selectors, src) in sorted(bindings.items()):
                targets[key] = dict(sources=[src])
                for selector in sorted(selectors):
                    rows.append([selector, key, "", "", src["name"], src["relative"],
                                 str(src["bytes"]), src["sha256"], str(int(src["masked"]))])
        updated = set(names).intersection(targets)
        if not updated:
            return
        patches = {}
        for key in sorted(updated):
            meta = targets[key]
            data = (assets / key).read_bytes()
            if not bindings and "patch" not in meta:
                raise ValueError("Cannot replace an unmodified source: " + key)
            header, plain = expand(data)
            base = b"".join(expand(native(cache, src))[1] for src in meta["sources"])
            patch = transform(base, plain)
            patches[digest(patch)] = patch
            meta.update(bytes=len(data), sha256=digest(data), patch=digest(patch),
                        header=header.hex(), expanded=len(plain))
        seen = set()
        for row in rows:
            key = row[1]
            meta = targets[key]
            seen.add(key)
            if key in updated:
                row[2:4] = [str(meta["bytes"]), meta["sha256"]]
            if len(row) != 9 or row[2:4] != [str(meta["bytes"]), meta["sha256"]]:
                raise ValueError("Mismatched correction index: " + key)
        if seen != set(targets):
            raise ValueError("Incomplete correction index")
        with ZipFile(dest / archive.name, "w", ZIP_DEFLATED) as out:
            for ref in sorted({m["patch"] for m in targets.values() if "patch" in m}):
                payload = patches[ref] if ref in patches else old.read(ref)
                if digest(payload) != ref:
                    raise ValueError("Invalid correction payload")
                out.writestr(ref, payload)
            out.writestr("targets.json", json.dumps(targets, sort_keys=True))
    with ZipFile(dest / archive.name) as check:
        for key in updated:
            if restore(key, targets[key], check, cache) != (assets / key).read_bytes():
                raise ValueError("Reconstruction failed: " + key)
    (dest / table.name).write_bytes("".join("\t".join(r)+"\n" for r in rows).encode())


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
