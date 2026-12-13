"""Run the native preparation integration harness with isolated game fixtures."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile


def verify(harness, prepare, cache):
    rows = [line.split() for line in (prepare / "requests.tsv").read_text().splitlines()]
    with ZipFile(prepare / "timelines.zip") as archive:
        targets = json.loads(archive.read("targets.json"))
    with tempfile.TemporaryDirectory() as tmp:
        game = Path(tmp)
        plugins = game / "GakuLoader/plugins"
        assets = plugins / "GakuStage/Assets"
        assets.mkdir(parents=True)
        worker = assets.parent / "Prepare"
        shutil.copytree(prepare, worker)
        tested = set()
        for key, name, _, rel, size, sha, _ in rows:
            if name in tested:
                continue
            source = Path(rel.removeprefix("masked:"))
            local = game / "octo/v1/400" / source
            local.parent.mkdir(exist_ok=True, parents=True)
            target = assets / name
            if not tested:
                failed = subprocess.run([worker / "python.exe", "-I", "-B", worker / "stage_prepare_worker.py", name],
                                        capture_output=True)
                assert failed.returncode and not target.exists()
            shutil.copyfile(cache / source, local)
            assert local.stat().st_size == int(size) and hashlib.sha256(local.read_bytes()).hexdigest() == sha
            process = subprocess.run([harness, plugins, key, key], capture_output=True, timeout=60)
            assert not process.returncode, (key, process.stdout, process.stderr)
            first, repeat = map(json.loads, process.stdout.splitlines())
            assert first["activity"] == "timeline" and repeat["checked"] == 0
            assert hashlib.sha256(target.read_bytes()).hexdigest() == targets[name]["sha256"]
            tested.add(name)
            print(len(tested), key, name, flush=True)
            target.unlink()
            local.unlink()
        assert not list(assets.iterdir())
        print("verified", len(tested), "unique targets", len(rows), "requests")


if __name__ == "__main__":
    verify(*(Path(a).resolve() for a in sys.argv[1:]))
