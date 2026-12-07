"""Verify offline Live packages and assemble a compatible Stage staging directory."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import shutil
import wave

from restore_old_stage_originals import INDEX, original_bundle, read_index


def fingerprint(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def inspect_package(live, result):
    package = Path(result["package"])
    assets = package / "GakuStage.Assets"
    stage = result["stage"]
    asset_files = {file.name: file for file in assets.iterdir() if file.is_file()}
    archived = read_index(assets)
    profile_name = stage + ".performance.json"
    profile = json.loads(asset_files[profile_name].read_text(encoding="utf-8")) if profile_name in asset_files else None
    if profile and profile["stage"] != stage:
        raise ValueError("Performance profile points to a different stage")
    timeline = profile["timeline"] if profile else (stage or live) + "-stage-timeline.bundle"
    for bundle in ([stage + ".bundle", timeline] if stage else [timeline]):
        if bundle in asset_files:
            with asset_files[bundle].open("rb") as stream:
                head = stream.read(8)
        else:
            head = original_bundle(bundle, archived[bundle])[:8]
        if not head.startswith((b"UnityFS", b"UnityRaw", b"UnityWeb")):
            raise ValueError(f"Invalid Unity bundle: {bundle}")
        dependencies = asset_files[bundle + ".deps"].read_text(encoding="utf-8").splitlines()
        missing = set(dependencies) - asset_files.keys() - archived.keys()
        if missing:
            raise ValueError(f"Missing bundle dependencies: {sorted(missing)}")
    if profile:
        audio = asset_files.get(profile["audio"])
        if audio:
            with wave.open(str(audio), "rb") as wav:
                if abs(wav.getnframes() / wav.getframerate() - profile["durationSeconds"]) > 0.25:
                    raise ValueError("Audio and performance duration differ")
        elif result["status"] != "performance_without_audio":
            raise ValueError("The report claims audio is present")
        tracks = package / (stage + ".tracks.json")
        if not tracks.is_file():
            raise ValueError("Missing Stage track inspector data")
    return assets, profile is not None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--results", required=True, type=Path, action="append")
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--staging", type=Path)
    parser.add_argument("--base-assets", type=Path)
    args = parser.parse_args()
    if args.base_assets and not args.staging:
        parser.error("--base-assets needs --staging")
    timelines = {}
    for path in args.results:
        entries = json.loads(path.read_text(encoding="utf-8"))["timelines"]
        for live, item in entries.items():
            if live not in timelines or "package" in item or "package" not in timelines[live]:
                timelines[live] = item
    report = {}
    staged = {}
    if args.staging:
        args.staging.mkdir(parents=True, exist_ok=False)
        assets_target = args.staging / "GakuStage.Assets"
        assets_target.mkdir()
        frontend = args.staging / "frontend"
        frontend.mkdir()
    for live, item in sorted(timelines.items()):
        if "package" not in item:
            report[live] = item
            continue
        try:
            assets, performance = inspect_package(live, item)
        except (LookupError, OSError, ValueError, wave.Error) as error:
            report[live] = {**item, "verification": "failed", "verificationError": str(error)}
            continue
        record = {**item, "verification": "offline_verified"}
        if args.staging and item["stage"]:
            files = {file.name: file for file in assets.iterdir() if file.is_file() and file.name != INDEX}
            archived = read_index(assets)
            digests = {name: metadata["sha256"] for name, metadata in archived.items()}
            digests.update({name: fingerprint(file) for name, file in files.items()})
            conflicts = sorted(name for name, digest in digests.items()
                               if name in staged and digest != staged[name])
            if conflicts:
                record["staging"] = "conflict"
                record["conflicts"] = conflicts
            else:
                for name, digest in sorted(digests.items()):
                    if name in staged:
                        continue
                    destination = assets_target / name
                    if name in files:
                        shutil.copy2(files[name], destination)
                    else:
                        destination.write_bytes(original_bundle(name, archived[name]))
                    staged[name] = digest
                if performance:
                    tracks = Path(item["package"]) / (item["stage"] + ".tracks.json")
                    shutil.copy2(tracks, frontend / tracks.name)
                record["staging"] = "staged"
        report[live] = record
    base_conflicts = []
    if args.base_assets:
        base_files = {p.name: p for p in args.base_assets.iterdir()
                      if p.is_file() and p.name.endswith((".bundle", ".bundle.deps"))}
        archived = read_index(args.base_assets)
        digests = {name: entry["sha256"] for name, entry in archived.items()}
        digests.update({name: fingerprint(path) for name, path in base_files.items()})
        for name, digest in sorted(digests.items()):
            if name in staged:
                if digest != staged[name]:
                    base_conflicts.append(name)
                continue
            destination = assets_target / name
            if name in base_files:
                shutil.copy2(base_files[name], destination)
            else:
                destination.write_bytes(original_bundle(name, archived[name]))
            staged[name] = digest
    summary = dict(Counter(row["status"] for row in report.values()))
    verification = dict(Counter(row["verification"] for row in report.values() if "verification" in row))
    staging = dict(Counter(row["staging"] for row in report.values() if "staging" in row))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps({"summary": summary, "verification": verification,
                                      "staging": staging, "baseAssetConflicts": base_conflicts, "timelines": report},
                                      ensure_ascii=False, indent=2), encoding="utf-8")
    print(summary, verification, staging, flush=True)


if __name__ == "__main__":
    main()
