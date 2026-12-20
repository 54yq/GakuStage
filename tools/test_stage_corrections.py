"""Offline integration test. Only a temporary game layout is writable."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile


def test(package, reference, cache, raw_store, runner):
    with tempfile.TemporaryDirectory(dir=package.parent) as temp, ZipFile(package) as z, ZipFile(reference) as old:
        game = Path(temp).resolve()
        plugins = game / "GakuLoader/plugins"
        stage = plugins / "GakuStage"
        assets = stage / "Assets"
        root = stage / "Prepare"
        assets.mkdir(parents=True)
        assert not any(n.lower().endswith(".bundle") for n in z.namelist())
        for path in z.namelist():
            if path.startswith("GakuStage/Prepare/"):
                z.extract(path, plugins)
        # Empty download index keeps this fixture offline even for missing inputs.
        (stage / "StageOctoObjects.tsv").write_bytes(b"")
        outputs = {Path(n).name: old.read(n) for n in old.namelist() if n.endswith(".bundle")}
        selectors, samples = {}, {}
        def provide(rel, sha):
            rel = rel.removeprefix("masked:")
            original = cache / rel
            raw = (original if original.is_file() else raw_store / original.name).read_bytes()
            assert hashlib.sha256(raw).hexdigest() == sha, rel
            dst = game / "octo/v1/400" / rel
            dst.parent.mkdir(exist_ok=True, parents=True)
            dst.write_bytes(raw)
            (dst.parent / ".meta").write_bytes(bytes(8))
            return dst

        for line in (root / "corrections.tsv").read_text().splitlines():
            selector, name, _, _, source, rel, _, raw, _ = line.split()
            selectors.setdefault(selector, set()).add(name)
            samples[name] = provide(rel, raw)
        assert len(outputs) == 9 and set.union(*selectors.values()) == set(outputs)
        requests = {}
        control = None
        for line in (root / "requests.tsv").read_text().splitlines():
            key, target, _, rel, _, sha, _ = line.split()
            if (control is None and target not in selectors and "-ending-" not in key
                    and not any(key.startswith(k[:-7]) for k in selectors)
                    and (cache / rel.removeprefix("masked:")).is_file()):
                control = key
                provide(rel, sha)
            if target in selectors and target not in requests:
                requests[target] = key
                provide(rel, sha)

        def invoke(*names, valid=True):
            result = subprocess.run([runner, plugins, *names], capture_output=True, timeout=120)
            if (result.returncode == 0) != valid:
                raise AssertionError((names, result.returncode, result.stdout, result.stderr))
        assert control
        invoke(control)
        print("Unmodified control:", control)
        assert not list(assets.glob("*.bundle"))
        done = set()
        for selector, names in selectors.items():
            invoke(requests.get(selector, selector[:-7]))
            done.update(names)
            assert {p.name for p in assets.glob("*.bundle")} == done
            for name in names:
                assert (assets / name).read_bytes() == outputs[name], name
        stamps = {p.name: p.stat().st_mtime_ns for p in assets.glob("*.bundle")}
        invoke(*(requests.get(k,k[:-7]) for k in selectors))
        assert stamps == {p.name: p.stat().st_mtime_ns for p in assets.glob("*.bundle")}
        # Remove exactly one local output and one input in this private fixture.
        selector = next(k for k in selectors if k in requests and len(selectors[k]) == 1)
        name, = selectors[selector]
        file = assets / name
        file.unlink()
        sample = samples[name]
        saved = sample.read_bytes()
        sample.unlink()
        invoke(requests.get(selector,selector[:-7]), valid=False)
        assert not file.exists()
        sample.write_bytes(bytes(len(saved)))
        invoke(requests[selector], valid=False)
        assert not file.exists()
        sample.write_bytes(saved)
        delta = root / "corrections.zip"
        good = delta.read_bytes()
        delta.write_bytes(b"broken archive")
        invoke(requests[selector], valid=False)
        assert not file.exists()
        delta.write_bytes(good)
        invoke(requests.get(selector,selector[:-7]))
        assert file.read_bytes() == outputs[name]
        file.write_bytes(b"user override")
        invoke(requests.get(selector,selector[:-7]), valid=False)
        assert file.read_bytes() == b"user override"
        print("PASS", len(outputs), "byte-identical bundles, scoped requests, reuse, missing/corrupt input, corrupt patch, retry, conflict")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("package", "reference", "cache", "raw_store", "runner"):
        parser.add_argument(key, type=Path)
    test(**vars(parser.parse_args()))
