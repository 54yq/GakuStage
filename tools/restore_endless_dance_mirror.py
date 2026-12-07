"""Restore the native Endless Dance mirror branch in an installed Stage timeline."""
import argparse
from pathlib import Path

import UnityPy


def director(environment, name):
    result, = (
        obj for obj in environment.objects if obj.type.name == "PlayableDirector"
        if obj.read().m_GameObject.read().m_Name == name
    )
    return result


def restore(original, installed, output):
    source = UnityPy.load(str(original))
    destination = UnityPy.load(str(installed))
    source_director = director(source, "Other")
    stage_director = director(destination, "PropPresentation")
    source_asset = source_director.read().m_PlayableAsset.deref()
    stage_asset = stage_director.read().m_PlayableAsset.deref()
    original_tracks = source_asset.read_typetree()["m_Tracks"]
    stage_tree = stage_asset.read_typetree()
    source_objects = source_asset.assets_file.objects
    stage_objects = stage_asset.assets_file.objects
    mirror, = [ref for ref in original_tracks if ref["m_FileID"] == 0 and
               source_objects[ref["m_PathID"]].read_typetree()["m_Name"] == "Mirror"]
    group = source_objects[mirror["m_PathID"]].read_typetree()
    child, = group["m_Children"]
    child_track = source_objects[child["m_PathID"]].read_typetree()
    assert child["m_FileID"] == 0 and child_track["m_Name"] == "Activation Track"
    binding, = [entry for entry in source_director.read_typetree()["m_SceneBindings"]
                if entry["key"]["m_PathID"] == child["m_PathID"]]
    target = binding["value"]
    assert target["m_FileID"] == 0
    mirror_object = stage_director.assets_file.objects[target["m_PathID"]].read()
    assert mirror_object.m_Name == "Planar Reflection" and not mirror_object.m_IsActive
    for path_id in (mirror["m_PathID"], child["m_PathID"]):
        assert source_objects[path_id].read_typetree() == stage_objects[path_id].read_typetree()
    stage_director_tree = stage_director.read_typetree()
    bindings = stage_director_tree["m_SceneBindings"]
    stage_track_file, = {entry["key"]["m_FileID"] for entry in bindings}
    binding["key"]["m_FileID"] = stage_track_file
    if mirror not in stage_tree["m_Tracks"]:
        assert all(entry["key"] != binding["key"] for entry in bindings)
        original_order = {ref["m_PathID"]: index for index, ref in enumerate(original_tracks)}
        insert = next((i for i, ref in enumerate(stage_tree["m_Tracks"])
                       if original_order.get(ref["m_PathID"], -1) > original_order[mirror["m_PathID"]]),
                      len(stage_tree["m_Tracks"]))
        stage_tree["m_Tracks"].insert(insert, mirror)
        bindings.append(binding)
        stage_asset.save_typetree(stage_tree)
        stage_director.save_typetree(stage_director_tree)
    bundle, = destination.files.values()
    output.write_bytes(bundle.save(packer="lz4"))
    saved = director(UnityPy.load(str(output)), "PropPresentation")
    assert mirror in saved.read().m_PlayableAsset.deref().read_typetree()["m_Tracks"]
    assert binding in saved.read_typetree()["m_SceneBindings"]
    clip, = child_track["m_Clips"]
    print(f"Planar Reflection active from {clip['m_Start']:.6f} for {clip['m_Duration']:.6f} seconds")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("installed", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    restore(args.original, args.installed, args.output)
