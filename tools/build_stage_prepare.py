"""Build a local, self-contained Stage timeline preparer from the verified native package."""
from pathlib import Path
from contextlib import closing
import json
import shutil
import sqlite3
import sys
from zipfile import ZipFile, ZIP_DEFLATED
import lz4
from stage_cache_package import paths, cached
from stage_asset_store import checked, decode, digest, validate
from stage_timeline_delta import LIB
from stage_runtime_indexes import plan


def runtime(out):
    base = Path(sys.base_prefix)
    if sys.version_info[:2] != (3, 9):
        raise ValueError("Use the workspace downloader Python 3.9 environment")
    for name in ("python.exe", "python39.dll", "vcruntime140.dll", "vcruntime140_1.dll", "LICENSE.txt",
                 "DLLs/_ctypes.pyd", "DLLs/libffi-7.dll"):
        shutil.copy2(base / name, out)
    with ZipFile(out / "python39.zip", "w", ZIP_DEFLATED) as archive:
        for path in (base / "Lib").rglob("*.py"):
            rel = path.relative_to(base / "Lib")
            if rel.parts[0] not in ("site-packages", "test", "tkinter", "idlelib", "ensurepip", "venv"):
                archive.write(path, rel.as_posix())
    (out / "python39._pth").write_text("python39.zip\n.\n", encoding="ascii")
    lib = Path(lz4.__file__).parent
    for path in lib.rglob("*"):
        if path.suffix in (".pyd", ".py") and "frame" not in path.parts:
            target = out / path.relative_to(lib.parent)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, target)
    shutil.copy2(next(lib.parent.glob("lz4-*.dist-info/licenses/LICENSE")), out / "LICENSE-lz4.txt")
    shutil.copy2(LIB, out / "libzstd.dll")
    shutil.copy2(LIB.parents[1] / "share/licenses/zstd/LICENSE", out / "LICENSE-zstd.txt")
    shutil.copy2(Path(__file__).resolve().parents[1] / "data/legacy-1.4.0.json", out)
    for script in ("stage_resources", "stage_legacy_cleanup", "stage_ui_resources", "stage_prepare_worker", "stage_cache_package", "stage_asset_store", "stage_timeline_delta"):
        shutil.copy2(Path(__file__).with_name(script + ".py"), out)


def build(package, cache, database, output):
    root = output / "GakuStage"
    out = root / "Prepare"
    out.mkdir(parents=True, exist_ok=False)
    runtime(out)
    with ZipFile(package) as z, closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro", uri=True)) as db:
        files = json.loads(z.read("catalog.json"))["files"]
        validate(files)
        refs = json.loads(z.read("cache.json"))
        timelines = json.loads(z.read("timelines.json"))
        overlay, omitted = plan(z, files, refs, cache, database)
        if omitted != refs.keys():
            raise ValueError("Build cache does not match the verified runtime inventory")
        targets, sources, requests = {}, {}, {}
        with ZipFile(out / "timelines.zip", "x") as patches:
            for name, ref in timelines.items():
                target = Path(name).name
                meta = files[name]
                targets[target] = dict(meta, ref=ref)
                patch = z.read("patches/" + ref["patch"])
                if digest(patch) != ref["patch"]:
                    raise ValueError(name)
                patches.writestr(ref["patch"], patch)
                relative = paths(ref["key"], ref["md5"])[0]
                raw = (cache / relative).read_bytes()
                if digest(raw) != ref["raw"]:
                    raise ValueError(name)
                obj, = db.execute("SELECT object_name FROM entries WHERE section=2 AND id=? AND md5=? AND name=?",
                                  (ref["key"], ref["md5"], ref["source"])).fetchone()
                prefix = "" if raw.startswith(b"UnityFS") else "masked:"
                sources[target] = [target, ref["source"] + ".bundle", prefix+relative,
                                   str(len(raw)), ref["raw"], obj]
            patches.writestr("targets.json", json.dumps(targets))
        from stage_timeline_versions import write_versions
        write_versions(out)
        for name, meta in files.items():
            if name in timelines or name in omitted or name in overlay:
                continue
            if "recipe" in meta:
                base = z.read("objects/" + files[meta["base"]]["sha256"])
                data = decode(base, z.read("objects/" + meta["recipe"]))
            else:
                data = z.read("objects/" + meta["sha256"])
            checked(name, data, meta)
            if name.endswith(".performance.json"):
                timeline = json.loads(data).get("timeline")
                if timeline in targets:
                    requests[Path(name).name[:-len(".performance.json")]] = timeline
            path = output / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        for name, data in overlay.items():
            (output / name).write_bytes(data)
        for target in targets:
            if target.startswith("env_3d_live_") and target.endswith("-stage-timeline.bundle"):
                requests.setdefault(target[:-len("-stage-timeline.bundle")], target)
        with (out / "requests.tsv").open("w", encoding="ascii", newline="\n") as stream:
            for key, timeline in sorted(requests.items()):
                stream.write("\t".join([key] + sources[timeline]) + "\n")
        print("requests", len(requests), "targets", len(set(requests.values())), "unselected",
              sorted(targets.keys()-set(requests.values())))


if __name__ == "__main__":
    build(*(Path(a).resolve() for a in sys.argv[1:]))
