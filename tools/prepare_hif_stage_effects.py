"""Prepare the two H.I.F. final performances independently."""
import argparse
import hashlib
import json
import math
from pathlib import Path

import UnityPy

from prepare_roar_timeline import live_monitor_camera, live_monitor_canvas
from audit_native_lives import rows_from_catalog
from native_stage_import import inspect_master, read_master, select_supported_branches, target_name, track_inventory
from prepared_bundle_source import bundle_input
from exam_profiles import HIF, SECOND, source_name
from prepare_roar_timeline import prop_constant_source_weights, streamed_keys

STAGE = "env_3d_live_hifstage-00-00-noon"
EXAM_STAGE = HIF
SOURCE = source_name(HIF)
MASTER_TRACKS = {
    "BPM": ["CampusBpmTimelineTrack"],
    "BPM Marker": ["CampusBpmMarkerTrack"],
    **{name: ["CampusDirectorControlTrack"] for name in ("Light", "EquipmentController", "Gobo")},
}
DIRECTORS = {"MasterTimeline", "Light", "EquipmentController", "Effect", "Gobo"}
MOTION_LABELS = "ABCD"
MICROPHONE = "mdl_prp_microphone-normal-00_microphone"
DISABLED_ROOTS = {"Monitor", "CameraRoot", "ActorLayout", "Environment"}


def authored_motion_duration(source):
    environment = UnityPy.load(source)
    motion, = (obj for obj in environment.objects if obj.type.name == "MonoBehaviour"
               and obj.read().m_Script.read().m_ClassName == "ActorMotionDefine")
    clips = [obj.read_typetree()["m_MuscleClip"] for obj in environment.objects if obj.type.name == "AnimationClip"]
    assert motion and clips and all(clip["m_LoopTime"] for clip in clips)
    return min(clip["m_StopTime"] - clip["m_StartTime"] for clip in clips)


def actor_mark_layouts(scene):
    root, = (obj.read() for obj in scene.objects if obj.type.name == "Transform"
             and target_name(obj.read().m_GameObject) == "ActorLayout")
    assert not root.m_Father.m_PathID
    assert all(abs(value) < 1e-6 for value in (root.m_LocalPosition.x, root.m_LocalPosition.y,
                                               root.m_LocalPosition.z, root.m_LocalRotation.y))
    # The native center mark lies on the production floor. Side marks store only XZ.
    marks = {target_name(ref.read().m_GameObject): ref.read() for ref in root.m_Children}
    result = []
    floor_height = marks["Actor_00"].m_LocalPosition.y
    for index in range(5):
        mark = marks[f"Actor_{index:02d}"]
        position = mark.m_LocalPosition
        rotation = mark.m_LocalRotation
        assert abs(rotation.x) < 1e-6 and abs(rotation.z) < 1e-6
        yaw = math.degrees(2 * math.atan2(rotation.y, rotation.w))
        result.append([[[[0, 0, 0, 0, value]] for value in (position.x, floor_height, position.z, 0, yaw, 0)]])
    return result, floor_height


def authored_camera(source):
    environment = UnityPy.load(source)
    clip, = (obj for obj in environment.objects if obj.type.name == "AnimationClip")
    data = clip.read_typetree()
    # Root position, quaternion, Camera focal length, virtual-camera focal length and scale.
    expected = [(4, 1), (4, 2), (20, 2499785852), (114, 717788758), (4, 3)]
    bindings = data["m_ClipBindingConstant"]["genericBindings"]
    if [(row["typeID"], row["attribute"]) for row in bindings] != expected or any(row["path"] for row in bindings):
        raise ValueError("Unexpected H.I.F camera curve bindings")
    channels = streamed_keys(data)
    if len(channels) != 12 or any(not keys or keys[0][0] != 0 for keys in channels[:9]):
        raise ValueError("Incomplete H.I.F camera curves")
    return {"pose": channels[:7], "focalLength": channels[7], "name": data["m_Name"]}


def microphone_clip(source, name, index, duration):
    environment = UnityPy.load(source)
    motion, = (obj for obj in environment.objects if obj.type.name == "MonoBehaviour"
               and obj.read().m_Script.read().m_ClassName == "ActorMotionDefine")
    data = motion.read_typetree()
    selection, = (row for row in data["propConstraints"] if row["prop"] == "Prop_Microphone")
    path, = (row["path"] for row in data["baseAnimation"]["bindings"]
             if row["name"] == selection["prop"] and row["type"].endswith("ConstraintTransformBone"))
    clip_ref = data["baseAnimation"]["clip"]
    assert clip_ref["m_FileID"] == 0
    animation = motion.assets_file.objects[clip_ref["m_PathID"]].read_typetree()
    asset_bundle, = (obj.read() for obj in environment.objects if obj.type.name == "AssetBundle")
    asset, = (key for key, item in asset_bundle.m_Container if item.asset.m_PathID == motion.path_id)
    weights = prop_constant_source_weights(animation, path, len(selection["constraintTargets"]))
    if not weights:
        raise ValueError("Missing authored H.I.F microphone weights")
    return {"start": index * duration, "duration": duration, "clipIn": 0, "timeScale": 1,
            "motionBundle": name, "motionAsset": asset, "constraint": selection,
            "path": path, "branch": path.split("/")[0], "sourceWeights": weights}


def bind_exam_directors(scene):
    """Reserve the empty marker director for the actor. Keep native decoration tracks."""
    directors = {target_name(o.read().m_GameObject): o.read() for o in scene.objects
                 if o.type.name == "PlayableDirector"}
    actor = directors["Environment"]
    if any(t["type"] != "MarkerTrack" for t in track_inventory(actor, True)):
        raise ValueError("Environment contains authored tracks")
    for source, label in ((actor, "Actor"), (directors["Other"], "PropPresentation")):
        go = source.m_GameObject.read()
        go.m_Name = label
        go.save()
    return actor


def prepare(game_root, output, report_path, actor_lane=False, *, second_mark=None):
    second = second_mark is not None
    if second and not actor_lane:
        raise ValueError("Second battle requires a verified examination layout")
    performance = SECOND if second else EXAM_STAGE if actor_lane else STAGE
    source = source_name(SECOND) if second else SOURCE
    motion_set = "final02" if second else "final01"
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = rows_from_catalog()
    by_name = {row["name"]: key for key, row in rows.items()}
    source_key, = (key for key, row in rows.items() if row["name"] == source)

    def original(key):
        row = rows[key]
        return bundle_input({"id": row["name"], "path": "", "octoMd5": row["md5"]}, game_root)

    original_bytes = original(source_key)
    scene = UnityPy.load(original_bytes)
    master = read_master(scene)
    select_supported_branches(master, MASTER_TRACKS)
    master.m_ExposedReferences.m_References = [
        (key, ref) for key, ref in master.m_ExposedReferences.m_References
        if target_name(ref) in MASTER_TRACKS and ref.type.name == "PlayableDirector"
    ]
    master.save()

    actor_assets = {}
    actor_duration = None
    directors = DIRECTORS
    if actor_lane:
        for label in MOTION_LABELS:
            name = f"mot_aud_chr_cmmn_cmmn-hif-{motion_set}-idle-{label.lower()}-001_lp"
            actor_assets[name] = original(by_name[name])
        destination = bind_exam_directors(scene)
        actor_duration = min(authored_motion_duration(source) for source in actor_assets.values())
        directors = DIRECTORS | {"Actor", "Monitor", "PropPresentation"}
    monitor_cameras = 0
    for obj in scene.objects:
        kind = obj.type.name
        if kind == "PlayableDirector":
            director = obj.read()
            is_actor = actor_lane and obj.path_id == destination.object_reader.path_id
            if is_actor:
                director = destination
            director.m_Enabled = int(is_actor or target_name(director.m_GameObject) in directors or
                                     (actor_lane and target_name(director.m_GameObject) == "Other"))
            director.m_InitialState = 0
            director.m_DirectorUpdateMode = 3
            director.save()
        elif kind in {"Camera", "AudioSource", "AudioListener", "Canvas", "VideoPlayer"}:
            component = obj.read()
            if live_monitor_canvas(obj, directors):
                continue
            if live_monitor_camera(obj, component, directors):
                monitor_cameras += 1
                continue
            if actor_lane and obj.type.name == "VideoPlayer":
                continue
            if kind == "VideoPlayer":
                component.m_PlayOnAwake = False
            component.m_Enabled = 0
            component.save()
        elif kind == "Transform":
            transform = obj.read()
            if not transform.m_Father.m_PathID and target_name(transform.m_GameObject) in DISABLED_ROOTS - ({"Monitor", "Environment"} if actor_lane else set()):
                root = transform.m_GameObject.read()
                root.m_IsActive = False
                root.save()

    assert monitor_cameras == int(actor_lane)
    bundle, = scene.files.values()
    prepared = bundle.save(packer="lz4")
    reloaded = UnityPy.load(prepared)
    actual = {}
    for obj in reloaded.objects:
        if obj.type.name == "PlayableDirector":
            director = obj.read()
            assert not director.m_InitialState and director.m_DirectorUpdateMode == 3
            if director.m_Enabled:
                name = target_name(director.m_GameObject)
                actual[name] = (list(actor_assets) if name == "Actor" else track_inventory(director, False))
        elif obj.type.name in {"Camera", "AudioSource", "AudioListener", "Canvas"}:
            assert bool(obj.read().m_Enabled) == (live_monitor_camera(obj, obj.read(), directors) or live_monitor_canvas(obj, directors))
    assert actual.keys() == directors
    master_tracks = inspect_master(read_master(reloaded), False)
    assert master_tracks.keys() == {"Light", "EquipmentController", "Gobo"}
    for entry in master_tracks.values():
        window, = entry["windows"]
        assert window["start"] == window["clipIn"] == 0 and window["timeScale"] == 1

    dependencies = {}
    movies = set() if actor_lane else {"eff_cav_mov_hif_final-001_ingame"}
    pending = list(rows[source_key]["children"])
    while pending:
        key = pending.pop()
        name = rows[key]["name"]
        if name in movies or name in dependencies:
            continue
        dependencies[name] = original(key)
        pending.extend(rows[key]["children"])

    dependencies.update(actor_assets)
    if actor_lane:
        dependencies[MICROPHONE] = original(by_name[MICROPHONE])
    stage = EXAM_STAGE if actor_lane else STAGE
    filename = performance + ("-actor-stage-timeline.bundle" if actor_lane else "-stage-timeline.bundle")
    output.mkdir(parents=True, exist_ok=True)
    for name, content in dependencies.items():
        (output / (name + ".bundle")).write_bytes(content)
    (output / (filename + ".deps")).write_text(
        "".join(name + ".bundle\n" for name in sorted(dependencies)), encoding="utf-8")
    (output / filename).write_bytes(prepared)
    if actor_lane:
        if second:
            # 002 has no ActorLayout. The solo mark comes from the production layout.
            marks = [[[[[0, 0, 0, 0, v]] for v in (*second_mark, 0, 0, 0)]]]
            floor_height = second_mark[1]
        else:
            marks, floor_height = actor_mark_layouts(reloaded)
        cameras = [authored_camera(original(by_name[f"mot_aud_cmmn-hif-{motion_set}-idle-{label.lower()}-001_lp_cam"]))
                   for label in MOTION_LABELS]
        microphone = {"slot": 0, "prefab": MICROPHONE, "prefabBundle": MICROPHONE,
                      "clips": [microphone_clip(source, name, index, actor_duration)
                                for index, (name, source) in enumerate(actor_assets.items())]}
        (output / (performance + ".performance.json")).write_text(json.dumps({
            "version": 1, "stage": stage, "timeline": filename, "durationSeconds": master_tracks["Light"]["windows"][0]["duration"],
            "offscreenMonitor": True, "cameraRenderShadows": True, "nativeLightingMaster": True, "hifActorDuration": actor_duration,
            "hifActorMotions": list(actor_assets),
            "hifActorMarks": marks, "hifCameras": cameras, "actorProps": [microphone],
        }, indent=2) + "\n", encoding="utf-8")
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps({
        "stage": stage, "source": source, "sourceOctoMd5": rows[source_key]["md5"],
        "sourceSha256": hashlib.sha256(original_bytes).hexdigest(),
        "preparedSha256": hashlib.sha256(prepared).hexdigest(),
        "dependencies": sorted(dependencies),
        "masterWindows": {name: entry["windows"] for name, entry in master_tracks.items()},
        "directors": actual,
        **({"actorDuration": actor_duration, "actorMarkLayouts": marks,
            "stageFloorHeight": floor_height, "cameras": [item["name"] for item in cameras],
            "microphone": microphone} if actor_lane else {}),
    }, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Prepared {filename}: {', '.join(sorted(actual))}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--actor-lane", action="store_true")
    args = parser.parse_args()
    prepare(args.game_root, args.output, args.report, args.actor_lane)
