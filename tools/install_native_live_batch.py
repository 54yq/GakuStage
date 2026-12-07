"""Back up and install the verified Stage batch into a closed game."""
import argparse
from collections import defaultdict
from datetime import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from verify_native_live_batch import fingerprint
from restore_old_stage_originals import INDEX, bundle_filename, original_bundle, read_index


def require_closed_game():
    subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
         "if (Get-Process -Name gakumas -ErrorAction SilentlyContinue) { exit 1 }"],
        check=True,
    )


def atomic_copy(source, destination, digest):
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, name = tempfile.mkstemp(prefix=".stage-install-", dir=destination.parent)
    os.close(fd)
    temporary = Path(name)
    try:
        shutil.copy2(source, temporary)
        if fingerprint(temporary) != digest:
            raise ValueError(f"Copy failed verification: {destination}")
        os.replace(temporary, destination)
    finally:
        if temporary.exists():
            temporary.unlink()


def same_asset_contents(source, target):
    if source.suffix == ".deps":
        return sorted(source.read_text("utf-8-sig").splitlines()) == sorted(target.read_text("utf-8-sig").splitlines())
    if source.name.endswith(".octo.tsv"):
        required = set(source.read_text("ascii").splitlines())
        existing = set(target.read_text("ascii").splitlines())
        return required <= existing
    if source.name.endswith(".performance.json"):
        return json.loads(source.read_text("utf-8-sig")) == json.loads(target.read_text("utf-8-sig"))
    return False


def fallback_bundles(assets, game, scratch):
    cache = game / "octo/v1/400"
    owners = defaultdict(set)
    for deps in assets.glob("*.bundle.deps"):
        owner = deps.name.removesuffix(".deps")
        owners[owner].add(owner)
        for dependency in deps.read_text("utf-8-sig").splitlines():
            if dependency:
                owners[dependency].add(owner)
    indexes = {p.name.removesuffix(".octo.tsv"): set(p.read_text("ascii").splitlines())
               for p in assets.glob("*.octo.tsv")}
    for name, entry in read_index(assets).items():
        bundle_filename(name)
        if (assets / name).is_file():
            continue
        locator = entry.get("runtimeLocator", "")
        raw = cache / locator.removeprefix("masked:")
        line = "\t".join((name, locator, str(entry["bytes"]), entry.get("rawSha256", "")))
        if (locator and owners[name] and all(line in indexes.get(owner, ()) for owner in owners[name])
                and raw.resolve().is_relative_to(cache.resolve()) and raw.is_file()
                and raw.stat().st_size == entry["bytes"] and fingerprint(raw) == entry["rawSha256"]):
            continue
        target = scratch / name
        target.write_bytes(original_bundle(name, entry, game))
        yield target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugins", type=Path, required=True)
    parser.add_argument("--backup-root", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--ui", type=Path, required=True)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--verified", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="gakustage-install-") as scratch:
        install(args, Path(scratch))


def install(args, scratch):
    plugins = args.plugins.resolve(strict=True)
    if plugins.name.lower() != "plugins" or plugins.parent.name.lower() != "gakuloader":
        raise ValueError("Expected the game's GakuLoader/plugins folder.")
    old_dll = plugins / "GakuStage.dll"
    old_ui = plugins / "GakuStage.UI"
    config = plugins / "GakuStage.Downloader.json"
    if not old_dll.is_file() or not old_ui.is_dir():
        raise ValueError("Expected an existing GakuStage install.")
    verified = json.loads(args.verified.read_text("utf-8"))
    if verified["baseAssetConflicts"] or verified["staging"].get("conflict"):
        raise ValueError("Unresolved conflicts in the verified package")
    linked = {row["stage"]: row for row in verified["timelines"].values() if row.get("staging") == "staged"}
    if len(linked) != verified["staging"]["staged"] or not linked:
        raise ValueError("Incomplete staging manifest")
    for stage, row in linked.items():
        if row["status"] == "stage":
            if not (args.assets / (stage + "-stage-timeline.bundle")).is_file():
                raise FileNotFoundError(stage)
        elif not (args.assets / (stage + ".performance.json")).is_file() or not (args.ui / (stage + ".tracks.json")).is_file():
            raise FileNotFoundError(stage)
    require_closed_game()

    files = [file for file in sorted(args.assets.iterdir()) if file.is_file() and file.name != INDEX]
    files.extend(fallback_bundles(args.assets, plugins.parent.parent, scratch))
    pairs = [(file, Path("GakuStage.Assets") / file.name) for file in files]
    pairs.extend((file, Path("GakuStage.UI") / file.relative_to(args.ui))
                 for file in sorted(args.ui.rglob("*")) if file.is_file() and file.name != "index.html")
    pairs.extend(((args.ui / "index.html", Path("GakuStage.UI/index.html")), (args.dll, Path("GakuStage.dll"))))
    plan = []
    for source, relative in pairs:
        target = plugins / relative
        if not target.resolve().is_relative_to(plugins):
            raise ValueError(f"Path resolves outside the game plugin folder: {relative}")
        expected = fingerprint(source)
        old = fingerprint(target) if target.is_file() else None
        action = "keep" if expected == old else "install"
        if relative.parts[0] == "GakuStage.Assets" and old and expected != old:
            if not same_asset_contents(source, target):
                raise ValueError(f"Installed asset differs from batch: {relative}")
            expected, action = old, "keep_equivalent"
        plan.append((source, relative, expected, old, action))

    stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")[:19]
    backup = args.backup_root / ("GakuStage-alpha.69-Live批量-安装前-" + stamp)
    backup.mkdir(parents=True, exist_ok=False)
    shutil.copytree(old_ui, backup / old_ui.name)
    shutil.copy2(old_dll, backup / old_dll.name)
    if config.is_file():
        shutil.copy2(config, backup / config.name)
    for _, relative, _, old, action in plan:
        if old and action == "install" and fingerprint(backup / relative) != old:
            raise ValueError(f"Backup failed verification: {relative}")

    manifest = {"pluginFolder": str(plugins), "backup": str(backup.resolve()),
                "files": [{"path": relative.as_posix(), "installedSha256": expected, "previousSha256": old,
                           "action": action} for _, relative, expected, old, action in plan]}
    report = backup / "install-manifest.json"
    report.write_text(json.dumps({**manifest, "status": "prepared"}, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Backup verified: {backup.resolve()}", flush=True)
    require_closed_game()
    applied = []
    try:
        for source, relative, expected, old, action in plan:
            if action != "install":
                continue
            target = plugins / relative
            current = fingerprint(target) if target.is_file() else None
            if current != old:
                raise ValueError(f"Installed file changed during preparation: {relative}")
            if relative.parts[0] != "GakuStage.Assets":
                require_closed_game()
            atomic_copy(source, target, expected)
            applied.append((relative, old))
        for _, relative, expected, _, _ in plan:
            if fingerprint(plugins / relative) != expected:
                raise ValueError(f"Installed file failed SHA-256 verification: {relative}")
        if (backup / config.name).is_file() and fingerprint(backup / config.name) != fingerprint(config):
            raise ValueError("Downloader configuration changed during install")
    except BaseException:
        for relative, old in reversed(applied):
            if old:
                atomic_copy(backup / relative, plugins / relative, old)
            else:
                (plugins / relative).unlink()
        report.write_text(json.dumps({**manifest, "status": "rolled_back"}, ensure_ascii=False, indent=2),
                          encoding="utf-8")
        raise
    report.write_text(json.dumps({**manifest, "status": "installed"}, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Installed {len(applied)} files, verified {len(plan)}, linked {len(linked)} stages", flush=True)


if __name__ == "__main__":
    main()
