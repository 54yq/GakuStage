"""Exercise the actual updater worker with offline release fixtures (Windows)."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch
from zipfile import ZipFile, ZipInfo
import stage_update as u


def rejected(fn, *args):
    try:
        fn(*args)
    except u.UpdateError:
        return
    raise AssertionError("unexpected acceptance")


def verify(previous, package, loader):
    current = "2.2.13"
    with ZipFile(package) as z:
        version = z.read("GakuStage/UI/version.txt").decode().strip()
        assert z.read("GakuStage/Prepare/stage_update.py") == Path(u.__file__).read_bytes()
        names = {u.safe_name(i) for i in z.infolist()}
    tag = "v" + version
    name = f"GakuStage-{tag}-minimal.zip"
    data = package.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    url = f"https://github.com/{u.REPO}/releases/download/{tag}/{name}"
    asset = dict(state="uploaded", name=name, digest="sha256:" + digest,
                 browser_download_url=url, size=len(data))
    doc = dict(assets=[asset], tag_name=tag, draft=False, prerelease=False,
               html_url=f"https://github.com/{u.REPO}/releases/tag/{tag}")
    assert u.select_release(doc, current, tag, digest) == (url, len(data))
    for change in (dict(prerelease=True), dict(draft=True), dict(tag_name="v9.0.0"),
                   dict(assets=[asset, asset]), dict(assets=[]), dict(assets=[dict(asset, digest=None)]),
                   dict(assets=[dict(asset, browser_download_url="https://example.org/test")])):
        rejected(u.select_release, dict(doc, **change), current, tag, digest)
    for old in (version, "99.0.0"):
        rejected(u.select_release, doc, old, tag, digest)
    for bad in ("https://github.com.example.org/", "http://github.com/repo", "https://github.com@attacker.invalid/"):
        rejected(u.allowed_url, bad, False)
    for bad in ("../x", "GakuStage/UI/../../Other.dll", "GakuStage/UI/AUX.txt", "GakuStage/UI/covers/custom.png",
                "GakuStage/UI/xx:stream", "other.dll", "GakuStage/Prepare/Generated/a", "/abs", "GakuStage/UI/a\\b"):
        rejected(u.safe_name, ZipInfo(bad))
    print("PASS release, downgrade, source, digest, duplicate, path and cache guards")

    def source(request, limit):
        if request == u.LATEST:
            yield json.dumps(doc).encode()
            return
        assert request == url and limit == len(data)
        for i in range(0, len(data), u.BLOCK):
            yield data[i:i + u.BLOCK]

    with tempfile.TemporaryDirectory() as tmp:
        game = Path(tmp)
        root = game / "GakuLoader"
        plugins = root / "plugins"
        pending = root / "Staging/pending-updates.json"
        (root / "tools").mkdir(parents=True)
        shutil.copyfile(loader.parent / "version.dll", game / "version.dll")
        exe = root / "tools/GakuUpdater.exe"
        shutil.copyfile(loader / "tools/GakuUpdater.exe", exe)
        with ZipFile(previous) as z:
            z.extractall(plugins)
        extra = [root / p for p in ("plugins/Extra.dll", "plugins/GakuStage/UI/covers/user.png",
                 "UserData/gakustage/choice", "Configs/gakustage/options", "plugins/GakuStage/ExternalStage/scene")]
        for p in extra:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b"keep")
        old = (plugins / "GakuStage.dll").read_bytes()
        phases = []
        def report(phase, *_):
            phases.append(phase)
        def run():
            u.run(root, current, tag, digest, report)
        with patch.object(u, "chunks", side_effect=source):
            with patch.object(u, "chunks", side_effect=lambda addr, n:
                              [json.dumps(doc).encode()] if addr == u.LATEST else [b"truncated"]):
                rejected(run)
            assert not pending.exists() and not list(pending.parent.glob("*.part"))
            pending.write_text("other")
            rejected(run)
            rejected(u.publish, root, package, version, report)
            assert pending.read_text() == "other" and not list((pending.parent / "payloads").iterdir())
            pending.unlink()
            run()
        assert {"checking", "extracting", "downloading"} <= set(phases)
        assert (plugins / "GakuStage.dll").read_bytes() == old
        queue = json.loads(pending.read_bytes())
        op, = queue["operations"]
        assert {f["relativeTargetPath"] for f in op["files"]} == names
        assert all(f["targetRoot"] == "plugins" for f in op["files"])
        assert op["kind"] == "plugin" and not op["requiresCoreUpdater"]
        subprocess.run([str(exe), "--game-root", str(game), "--local-root", str(root), "--silent"],
                       cwd=game, check=True, timeout=60)
        result = json.loads((pending.parent / "last-apply-result.json").read_bytes())
        assert result["appliedCount"] == 1 and not pending.exists()
        with ZipFile(package) as z:
            for name in names:
                assert (plugins / name).read_bytes() == z.read(name), name
        assert all(p.read_bytes() == b"keep" for p in extra)
        print(f"PASS truncation, concurrent queue, delayed activation, {len(names)} files applied, {len(extra)} protected")


if __name__ == "__main__":
    verify(*(Path(a).resolve() for a in sys.argv[1:]))
