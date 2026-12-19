"""Build a compact, cache-backed photography acceptance package."""
import argparse
import hashlib
import json
from pathlib import Path
from stage_licenses import license_files, check_licenses
import shutil
import zipfile

KIT_STAGES = {
    "env_3d_live_jsna006-00-noon": (),
    "env_3d_live_all001-00-noon": ("vocal-fktn",),
    "env_3d_live_all004-00-noon": (),
}


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def cache_index(assets, root, cache):
    records = {}
    path = assets / (root + ".octo.tsv")
    if path.is_file():
        for line in path.read_text(encoding="ascii").splitlines():
            name, rel, size, sha = line.split("\t")
            source = cache / rel.removeprefix("masked:")
            if source.is_file() and source.stat().st_size == int(size) and hashlib.sha256(source.read_bytes()).hexdigest() == sha:
                records[name] = line
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("dll", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--stage", choices=KIT_STAGES, action="append", help="Limit the sample to selected stages.")
    parser.add_argument("--all-configured-versions", action="store_true")
    parser.add_argument("--audio-config", type=Path)
    parser.add_argument("--full-library", action="store_true")
    args = parser.parse_args()
    plugins = args.game / "GakuLoader/plugins"
    source = plugins / "GakuStage.Assets"
    cache = args.game / "octo/v1/400"
    seed_config = read(args.audio_config or plugins / "GakuStage.AudioCache.json")
    if args.full_library and not args.audio_config:
        routes = Path(__file__).resolve().parent.parent / "data/native_live_audio_recipes.json"
        if routes.is_file():
            seed_config["stages"] = read(routes)
    selected = {stage: KIT_STAGES[stage] for stage in (args.stage or KIT_STAGES)}
    if args.full_library:
        if args.stage:
            parser.error("--full-library cannot be combined with --stage")
        selected = {}
        missing_audio = []
        for path in sorted(source.glob("*.performance.json")):
            profile = read(path)
            stage = profile["stage"]
            version = path.name.removesuffix(".performance.json").removeprefix(stage).removeprefix("-")
            stage_recipe = seed_config["stages"].get(stage, {})
            recipe = stage_recipe.get("versions", {}).get(version, {}) if version else stage_recipe
            if not recipe.get("audioResource"):
                missing_audio.append(path.name)
            editions = selected.setdefault(stage, [])
            if version:
                editions.append(version)
        if missing_audio:
            parser.error(f"{len(missing_audio)} profiles lack game audio routes; refusing to ship WAV files")
    elif args.all_configured_versions:
        selected = {stage: tuple(seed_config["stages"].get(stage, {}).get("versions", {})) for stage in selected}
    payload = args.output / "package"
    assets = payload / source.name
    assets.mkdir(parents=True, exist_ok=False)
    keep, cache_names, wavs = set(), set(), set()
    checked_roots = set()
    detached_music = {}
    recipes = {}
    for stage, editions in selected.items():
        for edition in ("", *editions):
            name = stage + ("-" + edition if edition else "") + ".performance.json"
            profile = read(source / name)
            keep.add(name)
            stage_recipe = seed_config["stages"].get(stage, {})
            audio_recipe = stage_recipe.get("versions", {}).get(edition) if edition else stage_recipe
            if audio_recipe and audio_recipe.get("audioResource"):
                shared = recipes.setdefault(stage, {k: v for k, v in stage_recipe.items() if k != "versions"})
                if edition:
                    shared.setdefault("versions", {})[edition] = audio_recipe
            else:
                if args.full_library:
                    raise ValueError(f"Missing verified game audio route for {name}")
                wavs.add(profile["audio"])
                keep.add(profile["audio"])

            for video in profile.get("nativeScreenSources", []):
                resource = video.get("cachePath")
                if resource and (args.game / resource).is_file():
                    continue
                fallback = video.get("stageMovie")
                if fallback:
                    keep.add(fallback)
                else:
                    raise FileNotFoundError(f"Required background movie missing: {resource}")

            for root in (stage + ".bundle", profile["timeline"]):
                if root in checked_roots:
                    continue
                checked_roots.add(root)
                deps = root + ".deps"
                indexed = cache_index(source, root, cache)
                names = [name for name in (source / deps).read_text(encoding="utf-8-sig").splitlines() if name]
                music = {name for name in names if name.startswith("sud_music_live_")} if args.full_library else set()
                roots_to_copy = [root]
                if music:
                    from audit_unused_music_dependencies import audit
                    detached_music[root] = audit(source, root, music, assets / root)
                    if set(detached_music[root]["unused"]) != music:
                        raise ValueError(f"Could not detach every song bundle from {root}")
                    names = [name for name in names if name not in music]
                    (assets / deps).write_text("\n".join(names) + "\n", encoding="ascii")
                    roots_to_copy = []
                    indexed.pop(root, None)
                else:
                    keep.add(deps)
                for name in [*names, *roots_to_copy]:
                    if Path(name).name != name:
                        raise ValueError(f"Unexpected bundle name: {name}")
                    if name in indexed:
                        cache_names.add(name)
                    else:
                        keep.add(name)
                if indexed:
                    (assets / (root + ".octo.tsv")).write_text(
                        "\n".join(indexed[name] for name in [*names, *roots_to_copy] if name in indexed) + "\n", encoding="ascii")
    for name in sorted(keep):
        shutil.copy2(source / name, assets / name)
    shutil.copy2(args.dll, payload / "GakuStage.dll")
    def skip_unselected_tracks(_directory, names):
        return [name for name in names if name.endswith(".tracks.json")
                and name.removesuffix(".tracks.json") not in selected]

    ui = payload / "GakuStage.UI"
    shutil.copytree(plugins / "GakuStage.UI", ui, ignore=skip_unselected_tracks)
    native_versions = ui / "native_performance_versions.json"
    if native_versions.is_file():
        old = read(native_versions)
        write(native_versions, {stage: [row for row in old.get(stage, []) if row["id"] in ("", *editions)]
                                for stage, editions in selected.items() if stage in old})
    write(payload / "GakuStage.AudioRecipes.json", recipes)
    write(args.output / "local-test-audio.json", {**seed_config, "stages": recipes})
    zip_path = args.output / "GakuStage-compact-acceptance.zip"
    for name, source_path in license_files().items():
        (payload / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source_path, payload / name)
    files = [p for p in payload.rglob("*") if p.is_file()]
    if args.full_library and any(path.suffix == ".wav" or path.name.startswith("sud_music_live_") for path in files):
        raise RuntimeError("A song asset was found in the full package")
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=5) as archive:
        for path in sorted(files):
            archive.write(path, path.relative_to(payload).as_posix())
    with zipfile.ZipFile(zip_path) as archive:
        check_licenses(archive)
        if archive.testzip():
            raise RuntimeError("The compact archive did not pass its integrity check")
    write(args.output / "package-report.json", {
        "stages": list(selected), "keptWavs": sorted(wavs), "files": len(files),
        "payloadBytes": sum(path.stat().st_size for path in files),
        "zipBytes": zip_path.stat().st_size, "gameBundleReferences": len(cache_names),
        "externalAudioWorkerRequired": True,
        "patchedTimelineBundles": len(detached_music),
    })
    if detached_music:
        write(args.output / "timeline-music-dependencies.json", detached_music)
    print((args.output / "package-report.json").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
