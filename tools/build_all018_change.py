"""Build the native all-018 change performance and selectable costume props."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import sqlite3

import UnityPy

from native_live_adjustment import apply_adjustment
from prepare_native_bundles import CATALOG
from prepare_native_camera_optics import camera_optics
from prepare_roar_timeline import prepare
from native_stage_import import referenced_tracks
from prepared_bundle_source import bundle_input, decoder


STAGE = "env_3d_live_all018-00-noon"
LIVE = "tln_live_all-018"
CHANGE = STAGE + "-change"
PROP_MOTION = "mog_live_chr_cmmn_all-018-change_01_in"
PROP_MOTION_STAGE = PROP_MOTION + "-stage-props"
VERSIONS = ("ttmrnl", "ttmrcv", "hmsznl", "hmszcv")


def read_json(path):
    return json.loads(path.read_text("utf-8-sig"))


def write_json(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(content, ensure_ascii=False, indent=2) + "\n", "utf-8")


def expose_prop_clips(source, destination):
    env = UnityPy.load(str(source))
    catalog, = (obj for obj in env.objects if obj.type.name == "AssetBundle")
    data = catalog.read_typetree()
    clips = {}
    for name, entry in data["m_Container"]:
        if name != PROP_MOTION or entry["asset"]["m_FileID"]:
            continue
        definition = catalog.assets_file.objects[entry["asset"]["m_PathID"]].read_typetree()
        animation = definition.get("baseAnimation", {}).get("clip", {})
        if not animation.get("m_PathID") or animation["m_FileID"]:
            continue
        clip = catalog.assets_file.objects[animation["m_PathID"]].read().m_Name
        if clip.endswith(("_b_grp_000", "_b_grp_001")):
            assert clip not in clips
            clips[clip] = (clip.lower(), entry)
    assert len(clips) == 2
    data["m_Container"] = sorted(data["m_Container"] + list(clips.values()), key=lambda row: row[0])
    catalog.save_typetree(data)
    destination.write_bytes(next(iter(env.files.values())).save(packer="lz4"))
    verified = UnityPy.load(str(destination))
    entries = next(obj.read().m_Container for obj in verified.objects if obj.type.name == "AssetBundle")
    for clip, (alias, _) in clips.items():
        ref, = (row.asset for name, row in entries if name == alias)
        definition = ref.deref()
        pointer = definition.read_typetree()["baseAnimation"]["clip"]
        assert definition.assets_file.objects[pointer["m_PathID"]].read().m_Name == clip
    return {clip: alias for clip, (alias, _) in clips.items()}


def export_change_camera_bundle(source, destination):
    env = UnityPy.load(str(source))
    director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Camera")
    timeline = director.m_PlayableAsset.deref()
    data = timeline.read_typetree()
    ordinary, change = [track for track in referenced_tracks(timeline, data["m_Tracks"])
                        if track.read_typetree()["m_Name"] in ("Cinemachine", "Cinemachine_change")]
    assert ordinary.read_typetree()["m_Name"] == "Cinemachine" and ordinary.read_typetree()["m_Muted"]
    assert change.read_typetree()["m_Name"] == "Cinemachine_change" and not change.read_typetree()["m_Muted"]
    # Stage binds the first Cinemachine output. Keep the active cut track as the
    # sole output of that type, so the Brain evaluates native height correction.
    data["m_Tracks"] = [ref for ref in data["m_Tracks"] if ref["m_PathID"] != ordinary.path_id]
    timeline.save_typetree(data)
    director.m_SceneBindings = [binding for binding in director.m_SceneBindings
                                if binding.key.m_PathID != ordinary.path_id]
    director.save()
    destination.write_bytes(next(iter(env.files.values())).save(packer="lz4"))


def build(plugins, raw_dir, output):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    game = plugins.parents[1]
    installed = plugins / "GakuStage.Assets"
    ui = plugins / "GakuStage.UI"
    work = output / "work"
    assets = output / "GakuStage.Assets"
    work.mkdir(parents=True, exist_ok=True)
    install_index = installed / (LIVE + "-stage-performance.bundle.octo.tsv")
    old_bundle = LIVE + "-stage-performance.bundle"
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as db:
        rows = dict(db.execute("SELECT name, md5 FROM entries WHERE section=2 AND "
                               "(name=? OR name LIKE 'loa_live_all-018_change_%')", (LIVE,)))
    source = bundle_input({"id": LIVE, "path": str(work / LIVE), "octoMd5": rows[LIVE]}, game)
    hierarchies = {}
    adjusted = None
    for version in VERSIONS:
        name = f"loa_live_all-018_change_{version}-00"
        digest = rows[name]
        raw = (raw_dir / digest).read_bytes()
        if hashlib.md5(raw).hexdigest() != digest:
            raise ValueError(f"Invalid original adjustment: {name}")
        env = UnityPy.load(source)
        hierarchies[version] = apply_adjustment(env, decoder()(raw, name))
        content = next(iter(env.files.values())).save(packer="lz4")
        if adjusted is not None and hashlib.sha256(adjusted).digest() != hashlib.sha256(content).digest():
            raise ValueError(f"{name} uses a different timeline")
        adjusted = content

    input_timeline = work / (LIVE + ".bundle")
    input_timeline.write_bytes(adjusted)
    inputs = [{"id": LIVE, "path": str(input_timeline)}]
    for line in install_index.read_text("utf-8-sig").splitlines():
        filename, relative, _, _ = line.split("\t")
        digest = Path(relative.removeprefix("masked:")).name
        inputs.append({"id": filename.removesuffix(".bundle"),
                       "path": str(installed / filename), "octoMd5": digest})
    write_json(work / "prepared-files.json", inputs)
    spec = {
        "stage": STAGE, "sourceTimeline": LIVE, "outputPrefix": LIVE + "-change",
        "layoutSource": "mot_live_all-018-change_in_layout", "actorTracks": ["Actor_00", "Actor_01"],
        "expectedCameraShots": 4, "actorRigMotionBundles": [], "audio": LIVE + ".wav",
        "cameraRenderShadows": True, "directionalController": "Directional Light",
        "mixedDirector": {"source": "Other", "output": "PropPresentation", "branches": {}},
    }
    config = work / "profile.json"
    write_json(config, spec)
    scratch = work / "GakuStage.Assets"
    prepare(work, scratch, True, game_cache=game, profile_path=config)
    profile = read_json(scratch / (STAGE + ".performance.json"))
    camera_optics(adjusted, profile["cameraShots"])
    profile["nativeFocusComposition"] = True
    timeline = profile["timeline"]
    assets.mkdir(exist_ok=True)
    export_change_camera_bundle(scratch / timeline, assets / timeline)
    aliases = expose_prop_clips(scratch / (PROP_MOTION + ".bundle"),
                               assets / (PROP_MOTION_STAGE + ".bundle"))
    deps = (installed / (old_bundle + ".deps")).read_text("utf-8-sig").splitlines()
    deps[deps.index(PROP_MOTION + ".bundle")] = PROP_MOTION_STAGE + ".bundle"
    (assets / (timeline + ".deps")).write_text("\n".join(deps) + "\n", "utf-8")
    index = (installed / (old_bundle + ".octo.tsv")).read_text("utf-8-sig").splitlines()
    index = [line for line in index if not line.startswith(PROP_MOTION + ".bundle\t")]
    (assets / (timeline + ".octo.tsv")).write_text("\n".join(index) + "\n", "utf-8")

    catalog = read_json(ui / "native_live_stages.json")
    stages = catalog["stages"]
    assert sum(item["id"] == STAGE for item in stages) == 1
    audio = read_json(plugins / "GakuStage.AudioRecipes.json")
    stage_tracks = read_json(work / (STAGE + ".tracks.json"))
    edition = copy.deepcopy(profile)
    edition["actorProps"] = []
    for version in VERSIONS:
        visible = "Root_Wanpi" + version
        overrides, = hierarchies[version]
        assert overrides["actorIndex"] == 1
        hidden = {row["hierarchyName"] for row in overrides["hierarchyTransforms"]
                  if row["applyScale"] and not any(row["localScale"].values())}
        assert len(hidden) == 3 and visible not in hidden
        prop, = [copy.deepcopy(row) for row in profile["actorProps"]
                 if row["clips"] and row["clips"][0]["branch"] not in hidden]
        assert prop["slot"] == 1 and len(prop["clips"]) == 2
        assert all(clip["branch"] == visible for clip in prop["clips"])
        prop["dropChoice"] = version
        prop["dropLabel"] = version
        prop["displayPath"] = f"{prop['clips'][0]['path']}/base1_wanpi{version}/base2_wanpi{version}"
        for clip in prop["clips"]:
            clip["motionBundle"] = PROP_MOTION
            clip["motionAsset"] = aliases[clip["animation"]]
        edition["actorProps"].append(prop)

    render_keys = ("timeline", "durationSeconds", "actorTracks", "cameraShots", "actorProps",
                   "actorSweat", "actorLayout", "actorLightAnchors", "nativeFocusComposition")
    originals = [installed / (STAGE + ".performance.json"),
                 *sorted(installed.glob(STAGE + "-vocal-*.performance.json"))]
    for original in originals:
        current = read_json(original)
        assert current["stage"] == STAGE
        for key in render_keys:
            current[key] = edition[key]
        write_json(assets / original.name, current)
    write_json(output / "GakuStage.UI" / (STAGE + ".tracks.json"), stage_tracks)
    obsolete = {CHANGE, *(CHANGE + "-" + version for version in VERSIONS)}
    audio = {key: value for key, value in audio.items() if key not in obsolete}
    stages = [item for item in stages if item["id"] not in obsolete]
    write_json(output / "GakuStage.UI/native_live_stages.json",
               dict(catalog, stages=stages, count=len(stages)))
    write_json(output / "GakuStage.AudioRecipes.json", audio)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugins", type=Path)
    parser.add_argument("original_adjustments", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.plugins.resolve(), args.original_adjustments.resolve(), args.output.resolve())
