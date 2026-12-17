"""Validate or atomically upgrade a single managed Stage timeline."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
os.environ["STAGE_ZSTD"] = str(ROOT / "libzstd.dll")

from stage_timeline_delta import restore_timeline, rebuild_local
from stage_asset_store import checked


def identity(path):
    st = path.stat()
    return st.st_size, st.st_mtime_ns, st.st_ino


def stamp(root, target, sha):
    size, ns, _ = identity(target)
    ticks = ns // 100 + 116444736000000000
    folder = root / "Generated"
    folder.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as f:
        tmp = Path(f.name)
        f.write(f"{sha} {size} {ticks}\n".encode("ascii"))
    try:
        os.replace(tmp, folder / (target.name + ".stamp"))
    finally:
        tmp.unlink(missing_ok=True)


def prepare(root, name, expected=None, probe=False, mapping=None, native_path=None):
    if Path(name).name != name or not name.endswith(".bundle"):
        raise ValueError("Invalid timeline name")
    assets = root.parent / "Assets"
    cache = root.parents[3] / "octo/v1/400"
    target = assets / name
    before = None
    index = root / "versions.tsv"
    previous = []
    if index.exists():
        row, = [r.split() for r in index.read_text("ascii").splitlines() if r.startswith(name + "\t")]
        _, version, size, history = row
        previous = history.split(",")
    with ZipFile(root / "timelines.zip") as archive:
        meta = json.loads(archive.read("targets.json"))[name]
        sha = meta["sha256"]
        if (expected and expected != sha) or (index.exists() and (version != sha or int(size) != meta["bytes"])):
            raise ValueError("Inconsistent timeline index")
        if target.exists() and not mapping:
            before = identity(target)
            current = hashlib.sha256(target.read_bytes()).hexdigest()
            if before != identity(target):
                raise ValueError("Timeline changed during check")
            if current == sha:
                stamp(root, target, sha)
                return 0
            if current not in previous or target.is_symlink():
                return 11
        if probe:
            return 10
        ref = meta["ref"]
        if native_path:
            try:
                data = rebuild_local(name, meta, cache, archive, native_path)
            except (ValueError, KeyError, OSError, RuntimeError) as error:
                print(f"{name}: {error}", file=sys.stderr)
                return 12
        else:
            data = restore_timeline(name, meta, ref, cache, archive.read(ref["patch"]))
    if mapping:
        import mmap
        if not expected or not mapping.startswith("Local\\GakuStageTimeline-") or len(data) != meta["bytes"]:
            raise ValueError("Invalid timeline mapping")
        with mmap.mmap(-1, len(data), tagname=mapping, access=mmap.ACCESS_WRITE) as shared:
            shared.write(data)
        return 0
    with tempfile.NamedTemporaryFile(dir=assets, prefix=name + ".", suffix=".partial", delete=False) as f:
        tmp = Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
            f.close()
            checked(name, tmp.read_bytes(), meta)
            if before is not None:
                if identity(target) != before:
                    raise ValueError("Timeline changed during preparation")
                os.replace(tmp, target)
            elif os.name == "nt":
                tmp.rename(target)
            else:
                os.link(tmp, target)
            stamp(root, target, sha)
        finally:
            f.close()
            tmp.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--verify-native":
        with ZipFile(ROOT / "timelines.zip") as archive:
            entries = json.loads(archive.read("targets.json"))
            selected = [(n,m) for n,m in entries.items() if m["ref"]["source"] + ".bundle" == sys.argv[2]]
            if not selected:
                sys.exit(12)
            for name, meta in selected:
                rebuild_local(name, meta, ROOT.parents[3] / "octo/v1/400", archive, sys.argv[3])
        sys.exit(0)
    native_path = None
    if len(sys.argv) >= 5 and sys.argv[-2] == "--native-v2":
        native_path = sys.argv[-1]
        del sys.argv[-2:]
    if "--memory-v1" in sys.argv:
        if len(sys.argv) != 5 or sys.argv[3] != "--memory-v1":
            raise ValueError("Invalid timeline arguments")
        sys.exit(prepare(ROOT, sys.argv[1], sys.argv[2], mapping=sys.argv[4], native_path=native_path))
    sys.exit(prepare(ROOT, sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None, "--probe" in sys.argv,
                     native_path=native_path))
