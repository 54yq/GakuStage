
"""Apply native camera optics to all prepared performance profiles with local source data."""
import argparse
import json
from pathlib import Path

import UnityPy

from prepared_bundle_source import bundle_input

from prepare_native_camera_optics import camera_optics
from prepare_roar_timeline import camera_shots
from native_stage_import import inspect_master, read_master, referenced_tracks



def timeline_source(inputs, live):
    rows = json.loads((inputs / live / "prepared-files.json").read_text("utf-8"))
    return bundle_input(next(row for row in rows if row["id"] == live))


def camera_director(env):
    director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Camera")
    return director


def add_stage_cameras(source, installed, output, stage, live):
    original = UnityPy.load(source)
    native = camera_director(original)
    asset = native.m_PlayableAsset.deref()
    cut, = (track for track in referenced_tracks(asset, asset.read_typetree()["m_Tracks"])
            if track.read().m_Script.m_PathID and track.read().m_Script.read().m_ClassName == "CinemachineTrack"
            and track.read_typetree()["m_Clips"] and not track.read_typetree().get("m_Muted", False))
    shots, _ = camera_shots(native, len(cut.read_typetree()["m_Clips"]))
    master = inspect_master(read_master(original), include_clip_details=False)
    window, = master["Camera"]["windows"]
    if (window["start"], window["clipIn"], window["timeScale"]) != (0, 0, 1):
        raise ValueError("Camera uses a remapped master timeline window")
    camera_optics(source, shots)
    filename = stage + "-stage-timeline.bundle"
    env = UnityPy.load(str(installed / filename))
    prepared = camera_director(env)
    if native.m_PlayableAsset.m_PathID != prepared.m_PlayableAsset.m_PathID or [
            (b.key.m_PathID, b.value.m_PathID) for b in native.m_SceneBindings
            ] != [(b.key.m_PathID, b.value.m_PathID) for b in prepared.m_SceneBindings]:
        raise ValueError("Prepared Camera bindings differ from the source")
    prepared.m_Enabled = True
    prepared.m_InitialState = 0
    prepared.m_DirectorUpdateMode = 3
    prepared.save()
    shot_names = {row["name"] for row in shots}
    authored_roots = set()
    native_camera_scripts = set()
    for obj in original.objects:
        if obj.type.name == "Transform" and obj.read().m_GameObject.read().m_Name in shot_names:
            root = obj.read()
            while root.m_Father.m_PathID:
                root = root.m_Father.read()
            owner = root.m_GameObject.read()
            if owner.m_IsActive:
                authored_roots.add(root.m_GameObject.m_PathID)
        if obj.type.name != "MonoBehaviour":
            continue
        body = obj.parse_monobehaviour_head()
        if not body.m_GameObject.m_PathID or not body.m_Script.m_PathID:
            continue
        try:
            script = body.m_Script.read().m_ClassName
        except (KeyError, FileNotFoundError):
            if body.m_GameObject.read().m_Name in shot_names:
                raise
            continue
        if script.startswith("Cinemachine") or script == "VLCinemachineFocusPoint":
            native_camera_scripts.add((obj.path_id, body.m_GameObject.m_PathID))
    found_roots = set()
    for obj in env.objects:
        if obj.type.name == "GameObject" and obj.path_id in authored_roots:
            owner = obj.read()
            if not owner.m_IsActive:
                owner.m_IsActive = True
                owner.save()
            found_roots.add(obj.path_id)
        if obj.type.name == "MonoBehaviour":
            body = obj.parse_monobehaviour_head()
            if (obj.path_id, body.m_GameObject.m_PathID) not in native_camera_scripts:
                continue
            data = obj.read_typetree()
            if data["m_Enabled"]:
                data["m_Enabled"] = 0
                obj.save_typetree(data)
    if not authored_roots or found_roots != authored_roots:
        raise ValueError("Prepared camera roots differ from the source")
    bundle, = env.files.values()
    destination = output / filename
    destination.write_bytes(bundle.save(packer="lz4"))
    checked = UnityPy.load(str(destination))
    director = camera_director(checked)
    assert director.m_Enabled and director.m_DirectorUpdateMode == 3 and director.m_InitialState == 0
    assert authored_roots <= {obj.path_id for obj in checked.objects
                              if obj.type.name == "GameObject" and obj.path_id in authored_roots and obj.read().m_IsActive}

    duration = window["duration"]
    profile = {"version": 1, "stage": stage, "timeline": filename, "sourceTimeline": live,
               "durationSeconds": duration, "actorTracks": [], "cameraShots": shots,
               "nativeFocusComposition": True, "cameraOnly": True}
    (output / (stage + ".performance.json")).write_text(
        json.dumps(profile, ensure_ascii=False, separators=(",", ":")) + "\n", "utf-8")
    return len(shots)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--inputs", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--catalog", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    args.output.mkdir(parents=True, exist_ok=True)
    overlay = args.output / "GakuStage.Assets"
    overlay.mkdir(exist_ok=True)
    results = {}
    for path in sorted(args.assets.glob("*.performance.json")):
        profile = json.loads(path.read_text("utf-8-sig"))
        shots = profile.get("cameraShots", [])
        if not shots:
            results[profile["stage"]] = {"error": "Missing prepared camera cuts"}
            continue
        name = profile.get("sourceTimeline") or profile["timeline"].removesuffix("-stage-performance.bundle")
        name = "tln_live_jsna-006" if name == "roar" else name
        try:
            source = timeline_source(args.inputs, name)
            camera_optics(source, shots)
        except (KeyError, OSError, StopIteration, ValueError) as error:
            results[profile["stage"]] = {"source": name, "error": str(error) or type(error).__name__}
            continue
        profile["nativeFocusComposition"] = True
        original = path.read_bytes()
        content = (json.dumps(profile, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
        if original != content:
            (overlay / path.name).write_bytes(content)
        results[profile["stage"]] = {"source": name, "shots": len(shots)}
    if args.catalog:
        catalog = json.loads(args.catalog.read_text("utf-8"))
        for live, row in catalog["timelines"].items():
            stage = row.get("stage")
            if row["status"] != "stage" or not stage or stage in results:
                continue
            try:
                count = add_stage_cameras(timeline_source(args.inputs, live), args.assets, overlay, stage, live)
                results[stage] = {"source": live, "shots": count, "cameraOnly": True,
                                  "performanceLimit": row.get("performanceAttempt", {}).get("reason", "")}
            except (KeyError, OSError, StopIteration, ValueError, AssertionError) as error:
                results[stage] = {"source": live, "error": str(error) or type(error).__name__}
    (args.output / "camera-batch-audit.json").write_text(json.dumps(results, indent=2) + "\n", "utf-8")
    print(f'{sum("shots" in row for row in results.values())}/{len(results)} profiles with authored optics')
    for stage, row in results.items():
        if "error" in row:
            print(stage, row["error"])


if __name__ == "__main__":
    main()


