"""Restore the original Agitato wind controls to the installed Stage graph."""
import argparse
import json
from pathlib import Path

import UnityPy

from native_stage_import import track_inventory
from prepared_bundle_source import bundle_input
from restore_endless_dance_mirror import director


def restore(source, installed, output):
    original_scene = UnityPy.load(source)
    stage_scene = UnityPy.load(str(installed))
    original = director(original_scene, "Other")
    stage = director(stage_scene, "PropPresentation")
    original_asset = original.read().m_PlayableAsset.deref()
    stage_asset = stage.read().m_PlayableAsset.deref()
    original_graph = original.read_typetree()
    stage_graph = stage.read_typetree()
    stage_timeline = stage_asset.read_typetree()

    wind, = [row for row in track_inventory(original.read()) if row["name"] == "Wind"]
    controls = [track for track in wind["children"] if track["type"] == "ControlTrack"]
    assert [track["name"] for track in controls] == ["Wind_01", "Wind_02"]
    animation, = [track for track in wind["children"] if track["type"] == "AnimationTrack"]
    assert animation["target"] == "Wind_02_anim"
    assert stage_graph["m_Enabled"] and stage_asset.path_id == original_asset.path_id

    stage_refs = dict(stage_graph["m_ExposedReferences"]["m_References"])
    original_refs = dict(original_graph["m_ExposedReferences"]["m_References"])
    for track in controls:
        clip, = track["clips"]
        control = original_asset.assets_file.objects[clip["pathId"]].read_typetree()
        assert control == stage_asset.assets_file.objects[clip["pathId"]].read_typetree()
        key = control["sourceGameObject"]["exposedName"]
        target = original_refs[key]
        assert target == stage_refs[key] and target["m_FileID"] == 0 and target["m_PathID"]
        assert stage.assets_file.objects[target["m_PathID"]].read().m_Name == track["name"]

    for track in [wind, *wind["children"]]:
        ident = track["pathId"]
        assert original_asset.assets_file.objects[ident].read_typetree() == (
            stage_asset.assets_file.objects[ident].read_typetree())
    binding, = [row for row in original_graph["m_SceneBindings"]
                if row["key"]["m_PathID"] == animation["pathId"]]
    target = stage.assets_file.objects[binding["value"]["m_PathID"]]
    assert target.read().m_GameObject.read().m_Name == animation["target"]
    wind_ref, = [ref for ref in original_asset.read_typetree()["m_Tracks"]
                 if ref["m_PathID"] == wind["pathId"]]
    if wind_ref not in stage_timeline["m_Tracks"]:
        stage_timeline["m_Tracks"].append(wind_ref)
    if binding not in stage_graph["m_SceneBindings"]:
        stage_graph["m_SceneBindings"].append(binding)
    stage_asset.save_typetree(stage_timeline)
    stage.save_typetree(stage_graph)
    bundle, = stage_scene.files.values()
    output.write_bytes(bundle.save(packer="lz4"))

    result = director(UnityPy.load(str(output)), "PropPresentation")
    restored, = [row for row in track_inventory(result.read()) if row["name"] == "Wind"]
    assert restored == wind


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prepared", type=Path)
    parser.add_argument("installed", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = json.loads(args.prepared.read_text(encoding="utf-8-sig"))
    source, = [row for row in rows if row["id"] == "tln_live_all-019"]
    restore(bundle_input(source), args.installed, args.output)
