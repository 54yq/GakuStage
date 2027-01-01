"""Exercise the shipped worker with no pre-existing Stage assets."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from stage_resources import Library, NAME
from exam_profiles import HIF, NIA, LOCATIONS, NIA_OUTDOOR, request_key, source_name


def check(package, reference, game, native_test=None):
    with TemporaryDirectory(dir=package.parent) as tmp, ZipFile(package) as z:
        root = Path(tmp)
        plugins = root / "GakuLoader/plugins"
        stage = plugins / "GakuStage"
        assets = stage / "Assets"
        prepare = stage / "Prepare"
        names = z.namelist()
        assert len(names) == len(set(n.casefold() for n in names))
        assert not any(n.lower().endswith((".bundle", ".wav", ".loop")) for n in names)
        for n in names:
            if n.startswith("GakuStage/Prepare/") or n == "GakuStage/Assets/"+NAME:
                z.extract(n, plugins)
        library = Library(assets)
        # Load the test reader from the installed runtime, outside the temporary tree.
        library.dll = Library(game/"GakuLoader/plugins/GakuStage/Assets").zstd()
        bindings = [line.split() for line in (prepare/"corrections.tsv").read_text().splitlines()]
        profiles = list(reference.glob("*.performance.json"))
        assert {p.name.removesuffix(".performance.json") for p in profiles} == set(LOCATIONS)
        targets = set()
        for path in profiles:
            assert library.unpack(path.name) == path.read_bytes()
            profile = json.loads(path.read_bytes())
            target = profile["timeline"]
            targets.add(target)
            for bundle in (profile["stage"]+".bundle", target):
                for suffix in (".deps", ".octo.tsv"):
                    side = reference/(bundle+suffix)
                    if side.exists():
                        assert library.unpack(side.name) == side.read_bytes()
            key = path.name.removesuffix(".performance.json")
            selected = [row for row in bindings if row[:2] == [request_key(key)+".bundle", target]]
            assert all(row[4] == source_name(key)+".bundle" for row in selected)
            assert selected, path
            if key in NIA_OUTDOOR:
                assert {row[1] for row in bindings if row[0] == key+".bundle"} == {target}
                shared = json.loads(library.unpack(NIA_OUTDOOR[key]+".performance.json"))
                assert shared["timeline"] == target
            for row in selected:
                relative = Path("octo/v1/400")/row[5]
                (root/relative).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(game/relative, root/relative)
        assert len(targets) == 11 and "exam-actor-only.bundle" not in targets
        cmd = [str((prepare/"python.exe").resolve()), "-B", "stage_corrections.py"]
        def run(*args):
            return subprocess.run(cmd+list(args), cwd=prepare, capture_output=True)
        for _ in range(2):
            result = run(*sorted(targets))
            assert not result.returncode, result.stderr
            for name in targets:
                assert (assets/name).read_bytes() == (reference/name).read_bytes(), name
        if native_test:
            for key in (HIF, NIA):
                original = json.loads(library.unpack(key+".performance.json"))["timeline"]
                (assets/original).write_bytes(b"user variant")
            subprocess.run([str(native_test.resolve()), "--exam-selectors",
                            str(assets.relative_to(root))], cwd=root, check=True)
        name = min(targets)
        (assets/name).write_bytes(b"user variant")
        assert run(name).returncode and (assets/name).read_bytes() == b"user variant"
        print(f"PASS {len(profiles)} profiles, {len(targets)} exact timelines, repeat preparation and custom file protection")


if __name__ == "__main__":
    check(*(Path(arg) for arg in sys.argv[1:]))
