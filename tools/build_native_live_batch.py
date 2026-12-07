"""Build separate Stage packages from the local native Live catalog."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
import wave

from audit_native_lives import dependency_closure, local_source, rows_from_catalog
from prepare_native_bundles import PROJECT
from native_live_audio import export_bgm
from restore_old_stage_originals import stage_bundle_input
from restore_native_prop_tracks import BRANCHES as NATIVE_PROP_BRANCHES, KINDS as NATIVE_PROP_TRACK_TYPES


LIBRARY = PROJECT / "build/internal-library/GakuStage.Assets"
PREPARED = (LIBRARY, PROJECT / "build/jsna006-timeline-audit/prepared")
PROFILES = PROJECT / "data/native-stage-profiles"
EXPORTER = PROJECT / "tools/prepare_roar_timeline.py"


def write_json(path, data):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
    for attempt in range(12):
        try:
            temporary.replace(path)
            return
        except PermissionError:
            if attempt == 11:
                raise
            time.sleep(0.1)


def tree_types(track):
    yield track["type"]
    for child in track["children"]:
        yield from tree_types(child)


def make_profile(entry, stage, dependency_names):
    timeline = entry["id"]
    configured = PROFILES / (timeline.removeprefix("tln_live_").replace("-", "") + ".json")
    if configured.is_file():
        return json.loads(configured.read_text(encoding="utf-8"))

    directors = entry["inspection"]["directors"]
    actors = [track["name"] for track in directors["Actor"]["tracks"]
              if re.fullmatch(r"Actor_\d{2}", track["name"]) and track["clipCount"] and not track["muted"]]
    cameras = [track for track in directors["Camera"]["tracks"]
               if track["type"] == "CinemachineTrack" and track["clipCount"] and not track["muted"]]
    layouts = sorted(set(dependency_names) & {"mot_live_" + timeline.removeprefix("tln_live_") + "_in_layout"})
    if not 1 <= len(actors) <= 3 or len(cameras) != 1 or len(layouts) != 1:
        raise ValueError(f"Need a compatible cast, camera and layout (found {actors}, {len(cameras)}, {layouts})")

    branches = {}
    native_props = NATIVE_PROP_BRANCHES.get(timeline, set())
    for track in directors.get("Other", {}).get("tracks", []):
        kinds = set(tree_types(track))
        if track["name"] in ({"Deco", "dice"} | native_props) and kinds <= NATIVE_PROP_TRACK_TYPES:
            branches[track["name"]] = sorted(kinds)
        if (timeline == "tln_live_all-019" and track["name"] == "Wind"
                and kinds == {"GroupTrack", "ControlTrack", "AnimationTrack"}):
            branches[track["name"]] = sorted(kinds)
        if track["name"] == "Mirror" and kinds == {"GroupTrack", "ActivationTrack"}:
            children = track["children"]
            if len(children) == 1 and children[0]["target"] == "Planar Reflection":
                branches["Mirror"] = sorted(kinds)
    return {
        "stage": stage, "sourceTimeline": timeline, "layoutSource": layouts[0],
        "actorTracks": actors, "expectedCameraShots": cameras[0]["clipCount"],
        "actorRigMotionBundles": [], "audio": timeline + ".wav", "cameraRenderShadows": True,
        "directionalController": "Directional Light",
        # The original all001 Light stays at 0.10 where the equipment cue reads 0.60.
        "directionalRotationOnly": timeline == "tln_live_all-001",
        "timelineOwnsSpotlightRotation": json.loads(
            (PROFILES / "spotlight-rotation-owners.json").read_text(encoding="utf-8")
        ).get(timeline, []),
        "allowPartialAdapters": True,
        "mixedDirector": {"source": "Other", "output": "PropPresentation", "branches": branches},
    }


def prepare_inputs(timeline_id, keys, rows, args):
    files = []
    for key in keys:
        row = rows[key]
        source = local_source(key, row, args.cache, PREPARED, args.raw_cache)
        if not source:
            raise FileNotFoundError(row["name"])
        origin, path = source
        source = {"id": row["name"], "path": str(path.resolve()), "source": origin}
        if origin == "octo":
            source["octoMd5"] = row["md5"]
        files.append(source)
    inputs = args.output / "inputs" / timeline_id
    inputs.mkdir(parents=True, exist_ok=True)
    write_json(inputs / "prepared-files.json", files)
    return inputs


def copy_environment(stage, assets, game_root):
    scene = stage + ".bundle"
    manifest = LIBRARY / (scene + ".deps")
    for name in [scene, *manifest.read_text(encoding="utf-8").splitlines()]:
        source = stage_bundle_input(LIBRARY / name, game_root)
        target = assets / name
        if target.is_file():
            bundle = source if isinstance(source, bytes) else Path(source).read_bytes()
            if hashlib.sha256(target.read_bytes()).digest() != hashlib.sha256(bundle).digest():
                raise ValueError(f"Environment dependencies disagree with performance: {name}")
        elif isinstance(source, bytes):
            target.write_bytes(source)
        else:
            shutil.copy2(source, target)
    shutil.copy2(manifest, assets / manifest.name)


def export(entry, inputs, spec, args, performance):
    live = entry["id"]
    stage = spec["stage"]
    mode = "performance" if performance else "stage"
    draft = Path(tempfile.mkdtemp(prefix=f"{live}-{mode}-", dir=args.output / "work"))
    config = draft / "profile.json"
    write_json(config, spec)
    assets = draft / "GakuStage.Assets"
    command = [sys.executable, str(EXPORTER), str(inputs), str(assets), "--profile", str(config)]
    game_root = args.cache.parents[2]
    if stage:
        command += ["--environment", str(LIBRARY / (stage + ".bundle"))]
    if stage or performance:
        command += ["--game-cache", str(game_root)]
    audio = (PROJECT / "build/roar-sample/GakuStage.Assets/roar-live.wav"
             if live == "tln_live_jsna-006" else args.audio_dir / (live + ".wav"))
    audio_result = {}
    if performance:
        if not audio.is_file():
            audio = draft / "authored-bgm.wav"
            windows = entry["inspection"]["directors"]["Audio"]["windows"]
            try:
                if len(windows) != 1 or windows[0]["start"] != 0 or windows[0]["clipIn"] != 0 or windows[0]["timeScale"] != 1:
                    raise ValueError("Audio director needs parent time remapping")
                audio_result = export_bgm(inputs, live, audio, windows[0]["duration"])
            except (LookupError, OSError, RuntimeError, TypeError, ValueError, wave.Error) as error:
                if audio.is_file():
                    audio.unlink()
                audio_result = {"reason": f"{type(error).__name__}: {error}"}
        command += ["--performance"]
        if audio.is_file():
            command += ["--audio-source", str(audio)]
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = args.output / "logs" / f"{live}-{mode}.log"
    log.write_bytes(result.stdout)
    try:
        if result.returncode:
            lines = result.stdout.decode("utf-8", errors="replace").splitlines()
            return {"status": "blocked", "reason": lines[-1] if lines else str(result.returncode),
                    "log": str(log), "audio": audio_result}
        if stage:
            copy_environment(stage, assets, game_root)
        status = mode if stage else "timeline_only"
        details = json.loads((draft / "native-import-report.json").read_text(encoding="utf-8"))
        unavailable = details["unavailableAdapters"]
        if performance:
            if not audio.is_file():
                status = "performance_without_audio"
            elif unavailable or audio_result.get("unmixedAudioTracks"):
                status = "performance_partial"
            if audio == draft / "authored-bgm.wav" and audio.is_file():
                audio.unlink()
        target = args.output / "packages" / live
        for retry in range(4):
            try:
                draft.rename(target)
                break
            except PermissionError:
                if target.exists() or retry == 3:
                    raise
                time.sleep(0.25)
        return {"status": status, "package": str(target), "log": str(log), "runtimeVerified": False,
                "audio": audio_result, "unavailableAdapters": unavailable}
    finally:
        if draft.is_dir():
            # Only this invocation's freshly allocated scratch directory.
            shutil.rmtree(draft)


def build_entry(entry, index, rows, args):
    if entry["status"] != "timeline_audited":
        return {"status": entry["status"], "missingDependencies": entry.get("missingDependencies", []),
                "reason": entry.get("error", "")}
    live = entry["id"]
    stages = entry["catalogStageIds"]
    directors = entry["inspection"]["directors"]
    if not any(name in directors for name in ("EquipmentController", "Light", "Environment", "Effect", "Gobo")):
        return {"status": "no_stage_tracks", "stageHints": entry["sourceStageHints"]}
    stage = stages[0] if len(stages) == 1 else ""
    keys = sorted(dependency_closure(index[live], rows)) + [index[live]]
    inputs = prepare_inputs(live, keys, rows, args)
    stage_spec = {"stage": stage, "sourceTimeline": live, "outputPrefix": stage or live,
                  "mixedDirector": {"source": "Other", "output": "PropPresentation", "branches": {}},
                  "actorTracks": []}
    if not stage:
        return {"stage": stage, "stageHints": entry["sourceStageHints"],
                **export(entry, inputs, stage_spec, args, performance=False)}
    try:
        spec = make_profile(entry, stage, [rows[key]["name"] for key in keys])
        attempt = export(entry, inputs, spec, args, performance=True)
    except (LookupError, OSError, ValueError) as error:
        attempt = {"status": "blocked", "reason": str(error)}
    if attempt["status"] != "blocked":
        return {"stage": stage, **attempt}
    fallback = export(entry, inputs, stage_spec, args, performance=False)
    return {"stage": stage, **fallback, "performanceAttempt": attempt}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audit", required=True, type=Path)
    parser.add_argument("--cache", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--raw-cache", action="append", type=Path, default=[])
    parser.add_argument("--audio-dir", type=Path, default=PROJECT / "build/native-live-audio")
    parser.add_argument("--only", nargs="+", help="Build selected native timeline IDs.")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    for name in ("work", "packages", "logs"):
        (args.output / name).mkdir(exist_ok=True)
    if any((args.output / "packages").iterdir()):
        parser.error("Use a new output directory to avoid replacing existing packages.")
    audit = json.loads(args.audit.read_text(encoding="utf-8"))
    rows = rows_from_catalog()
    index = {row["name"]: key for key, row in rows.items()}
    run = {}
    selected = [entry for entry in audit["timelines"] if not args.only or entry["id"] in args.only]
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        tasks = {executor.submit(build_entry, entry, index, rows, args): entry
                 for entry in selected}
        for task in as_completed(tasks):
            entry = tasks[task]
            try:
                result = task.result()
            except Exception as error:
                result = {"status": "blocked", "reason": f"{type(error).__name__}: {error}"}
            run[entry["id"]] = result
            if entry["status"] == "timeline_audited":
                print(entry["id"], result["status"], result.get("reason", ""), flush=True)
    write_json(args.output / "batch-results.json", {
        "summary": dict(Counter(row["status"] for row in run.values())),
        "timelines": dict(sorted(run.items())),
    })


if __name__ == "__main__":
    main()
