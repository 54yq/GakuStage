"""Prepare photography placement and verified stage-only effects for standalone venues."""
import argparse
import hashlib
import json
from pathlib import Path

import UnityPy

from prepare_roar_timeline import live_monitor_camera, live_monitor_canvas
from audit_native_lives import rows_from_catalog
from native_stage_import import inspect_master, read_master, select_supported_branches, target_name
from prepare_hif_stage_effects import bind_exam_directors, MASTER_TRACKS, MICROPHONE, MOTION_LABELS, authored_camera, authored_motion_duration, microphone_clip
from prepared_bundle_source import bundle_input, decoder


VENUES = {
    "audition-00-00-noon": (1.2, 0, "Geo_floor0"),
    "courtyard-00-00-evening": (0, 0, "Geo_ground_01–04"),
    "courtyard-00-00-noon": (0, 0, "Geo_ground_01–04"),
    "courtyard-00-01-noon": (0, 0, "Geo_ground_01–04"),
    "rooftop-00-00-noon": (0, 0, "Geo_wood2"),
    "schoolgarden-00-00-noon": (0, -3, "Geo_ground6"),
}
EFFECT_SOURCES = {
    "audition-00-00-noon": ("tln_audition_final-001_battle", "crw_layout_env_3d_live_audition-00-00-noon"),
    "courtyard-00-00-noon": ("tln_live_cmmn_all-001-normal-001", "crw_layout_env_3d_live_courtyard-00-00-noon"),
}
AUDITION_MOTIONS = [f"mot_aud_chr_cmmn_cmmn-idle-{label.lower()}-001_lp" for label in MOTION_LABELS]
AUDITION_CAMERAS = [f"mot_aud_cmmn-idle-{label.lower()}-001_lp_cam" for label in MOTION_LABELS]
EFFECT_DIRECTORS = {"Light", "EquipmentController", "Gobo", "Effect"}
INACTIVE_ROOTS = {"CameraRoot", "ActorLayout", "Environment", "Monitor", "Mob", "Crowd",
                  "Audio", "AudioGroup", "DOFtarget", "CampusLiveAutoPhotoTimeData",
                  "VirtualActor_00", "VirtualActor_01", "VirtualActor_02"}


# Photography has no exam difficulty. Use the game's normal final clip by default.
NIA_MOVIE = "eff_cav_mov_audition_finalnormal-001"


def prepare_effects(raw, actor_lane=False, movie=None, *, movie_name=NIA_MOVIE):
    scene = UnityPy.load(raw)
    master = read_master(scene)
    select_supported_branches(master, MASTER_TRACKS)
    master.m_ExposedReferences.m_References = [
        (name, ref) for name, ref in master.m_ExposedReferences.m_References
        if ref and ref.type.name == "PlayableDirector" and target_name(ref) in MASTER_TRACKS
    ]
    master.save()
    directors = EFFECT_DIRECTORS | {"MasterTimeline"}
    actor = None
    if actor_lane:
        actor = bind_exam_directors(scene)
        directors.update({"Actor", "Monitor", "PropPresentation", "Crowd"})
        # The game normally supplies this missing external reference at exam setup.
        from copy import copy
        clip, = (obj for obj in UnityPy.load(movie).objects if obj.type.name == "VideoClip")
        player, = (obj for obj in scene.objects if obj.type.name == "VideoPlayer")
        data = player.read_typetree()
        if data["m_VideoClip"]["m_PathID"] or clip.read().m_Name != movie_name:
            raise ValueError("Unexpected NIA monitor binding")
        refs = player.assets_file.externals
        ref = copy(refs[-1])
        cab = clip.assets_file.name
        ref.path = f"archive:/{cab}/{cab}"
        refs.append(ref)
        data["m_VideoClip"] = {"m_FileID": len(refs), "m_PathID": clip.path_id}
        player.save_typetree(data)
    monitor_cameras = 0
    for obj in scene.objects:
        if obj.type.name == "PlayableDirector":
            is_actor = actor is not None and obj.path_id == actor.object_reader.path_id
            director = master if obj.path_id == master.object_reader.path_id else actor if is_actor else obj.read()
            director.m_Enabled = int(is_actor or target_name(director.m_GameObject) in directors or
                                     (actor_lane and target_name(director.m_GameObject) == "Other"))
            director.m_InitialState = 0
            director.m_DirectorUpdateMode = 3
            director.save()
        elif obj.type.name in {"Camera", "AudioSource", "AudioListener", "Canvas", "VideoPlayer"}:
            component = obj.read()
            if live_monitor_canvas(obj, directors):
                continue
            if live_monitor_camera(obj, component, directors):
                monitor_cameras += 1
                continue
            if actor_lane and obj.type.name == "VideoPlayer":
                continue
            component.m_Enabled = 0
            if obj.type.name == "VideoPlayer":
                component.m_PlayOnAwake = False
            component.save()
        elif obj.type.name == "Transform":
            transform = obj.read()
            if not transform.m_Father.m_PathID:
                root = transform.m_GameObject.read()
                if root.m_Name in INACTIVE_ROOTS - directors - ({"Environment"} if actor_lane else set()):
                    root.m_IsActive = False
                    root.save()
    assert monitor_cameras == int(actor_lane)
    bundle, = scene.files.values()
    output = bundle.save(packer="lz4")
    check = UnityPy.load(output)
    actual = {target_name(o.read().m_GameObject) for o in check.objects
              if o.type.name == "PlayableDirector" and o.read().m_Enabled}
    assert actual == directors, (actual, directors)
    axes = inspect_master(read_master(check), include_clip_details=False)
    assert axes.keys() == EFFECT_DIRECTORS - {"Effect"}
    for axis in axes.values():
        window, = axis["windows"]
        assert window["start"] == window["clipIn"] == 0 and window["timeScale"] == 1
    return output, axes["Light"]["windows"][0]["duration"], sorted(actual)


def prepare(game, raw_cache, output, report, only=None):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = rows_from_catalog()
    index = {row["name"]: row for row in rows.values()}

    def original(row):
        name, digest = row["name"], row["md5"]
        path = raw_cache / digest
        if path.is_file():
            raw = path.read_bytes()
            if hashlib.md5(raw).hexdigest() != digest:
                raise ValueError(f"Octo hash mismatch for {name}")
            return decoder()(raw, name)
        return bundle_input({"id": name, "path": "", "octoMd5": digest}, game)

    output.mkdir(parents=True, exist_ok=True)
    results = {}
    for venue, (y, z, ground) in VENUES.items():
        if only and venue != only:
            continue
        asset = "env_3d_live_" + venue
        scene = UnityPy.load(original(index[asset]))
        assert not any(o.type.name in {"PlayableDirector", "Animator", "AnimationClip"} for o in scene.objects)
        layout = [[[[0, 0, 0, 0, component]] for component in (x, y, z, 0, 0, 0)]
                  for x in (0, -1.2, 1.2)]
        venue_profile = {"version": 1, "stage": asset, "actorLayout": layout}
        (output / (asset + ".venue.json")).write_text(json.dumps(venue_profile, separators=(",", ":")) + "\n",
                                                     encoding="utf-8")
        result = {"floor": ground, "height": y, "marks": [[x, y, z] for x in (0, -1.2, 1.2)],
                  "environmentParticles": sum(o.type.name == "ParticleSystem" for o in scene.objects)}
        if venue in EFFECT_SOURCES:
            source, required_crowd_layout = EFFECT_SOURCES[venue]
            row = index[source]
            assert required_crowd_layout in [rows[key]["name"] for key in row["children"]]
            actor_lane = venue.startswith("audition-")
            movie = original(index[NIA_MOVIE]) if actor_lane else None
            prepared, duration, directors = prepare_effects(original(row), actor_lane, movie)
            actor_profile = {}
            audition_assets = {}
            if actor_lane:
                audition_assets = {key: original(index[key]) for key in (*AUDITION_MOTIONS, MICROPHONE)}
                actor_duration = min(authored_motion_duration(audition_assets[key]) for key in AUDITION_MOTIONS)
                actor_profile = {
                    "offscreenMonitor": True, "cameraRenderShadows": True, "hifActorDuration": actor_duration, "hifActorMotions": AUDITION_MOTIONS,
                    "hifActorMarks": [[mark] for mark in layout],
                    "hifCameras": [authored_camera(original(index[key])) for key in AUDITION_CAMERAS],
                    "actorProps": [{"slot": 0, "prefab": MICROPHONE, "prefabBundle": MICROPHONE,
                        "clips": [microphone_clip(audition_assets[key], key, slot, actor_duration)
                                  for slot, key in enumerate(AUDITION_MOTIONS)]}],
                }
            name = asset + "-venue-effects.bundle"
            dependencies = {}
            pending = list(row["children"])
            while pending:
                dep = rows[pending.pop()]
                key = dep["name"]
                if key in dependencies or (not actor_lane and not key.startswith(("shader", "t_evm_", "fbx_mdl_env_", "eff_flare_"))):
                    continue
                dependencies[key] = original(dep)
                pending.extend(dep["children"])
            if actor_lane:
                dependencies[NIA_MOVIE] = movie
            dependencies.update(audition_assets)
            for dep, original_bytes in dependencies.items():
                (output / (dep + ".bundle")).write_bytes(original_bytes)
            (output / (name + ".deps")).write_text(
                "".join(dep + ".bundle\n" for dep in sorted(dependencies)), encoding="utf-8")
            (output / name).write_bytes(prepared)
            (output / (asset + ".performance.json")).write_text(json.dumps({
                "version": 1, "stage": asset, "timeline": name, "durationSeconds": duration,
                "nativeLightingMaster": True, "venueEffects": True,
                **({"venueAudio": True} if venue == "courtyard-00-00-noon" else {}),
                **actor_profile,
            }, separators=(",", ":")) + "\n", encoding="utf-8")
            result.update(effectSource=source, durationSeconds=duration, directors=directors,
                          sha256=hashlib.sha256(prepared).hexdigest(),
                          **({"cameraSources": AUDITION_CAMERAS, "actorMotions": AUDITION_MOTIONS,
                              "actorDuration": actor_duration} if actor_lane else {}))
        results[asset] = result
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps(results, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    for asset, result in results.items():
        print(asset, result["floor"], result.get("effectSource", "environment"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-root", type=Path, required=True)
    parser.add_argument("--raw-cache", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--only", choices=VENUES)
    args = parser.parse_args()
    prepare(args.game_root, args.raw_cache, args.output, args.report, args.only)
