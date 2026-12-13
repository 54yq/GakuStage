"""Exercise upgrades with a private copy of the Stage runtime and disposable assets."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile


def verify(harness, prepare, store, cache):
    index = {r[0]: r[1:] for r in map(str.split, (prepare / "versions.tsv").read_text().splitlines())}
    rows = [r.split() for r in (prepare / "requests.tsv").read_text().splitlines()]
    with tempfile.TemporaryDirectory() as tmp:
        game = Path(tmp)
        plugins = game / "GakuLoader/plugins"
        assets = plugins / "GakuStage/Assets"
        assets.mkdir(parents=True)
        worker = assets.parent / "Prepare"
        shutil.copytree(prepare, worker)

        def run(*keys, fail=False):
            p = subprocess.run([harness, plugins, *keys], capture_output=True, timeout=60)
            assert p.returncode == (4 if fail else 0), (keys, p.stdout, p.stderr)
            return [json.loads(r) for r in p.stdout.splitlines()]

        tested = set()
        for key, name, _, rel, *_ in rows:
            sha, size, old = index[name]
            if name in tested or old == "-":
                continue
            source = Path(rel.removeprefix("masked:"))
            local = game / "octo/v1/400" / source
            local.parent.mkdir(exist_ok=True, parents=True)
            target = assets / name
            old = old.split(",")[0]
            shutil.copyfile(store / "objects" / old[:2] / old, target)
            if not tested:
                failed = subprocess.run([worker / "python.exe", "-I", "-B", worker / "stage_prepare_worker.py", name, sha],
                                        capture_output=True)
                assert failed.returncode and hashlib.sha256(target.read_bytes()).hexdigest() == old
            shutil.copyfile(cache / source, local)
            first, repeat = run(key, key)
            assert first["timelineVersion"] == sha and len(first["packageVersion"]) == 64
            assert first["activity"] == "timeline" and repeat["checked"] == 0
            assert hashlib.sha256(target.read_bytes()).hexdigest() == sha
            local.unlink()
            if not tested:
                receipt = worker / "Generated" / (name + ".stamp")
                receipt.unlink()
                assert run(key)[0]["checked"] == 0 and receipt.exists()
                exe = worker / "python.exe"
                exe.rename(worker / "disabled.exe")
                aliases = [r[0] for r in rows if r[1] == name]
                assert all(r["checked"] == 0 for r in run(*aliases))
                (worker / "disabled.exe").rename(exe)
                data = target.read_bytes()
                target.write_bytes(b"x" + data[1:])
                assert run(key, fail=True)[0]["error"] and target.read_bytes() == b"x" + data[1:]
            tested.add(name)
            print(len(tested), name, flush=True)
            target.unlink()
        assert tested == {r[1] for r in rows if index[r[1]][2] != "-"}
        print("verified upgrades", len(tested))


if __name__ == "__main__":
    verify(*(Path(a).resolve() for a in sys.argv[1:]))

