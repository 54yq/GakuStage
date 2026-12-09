"""Apply native Live track and actor-motion overrides before Stage export."""
from pathlib import Path

import UnityPy

from native_stage_import import referenced_tracks


def apply_adjustment(environment, source):
    owner = next(obj for obj in UnityPy.load(source).objects if obj.type.name == "MonoBehaviour")
    adjustment = owner.read_typetree()
    active = set(adjustment["activeTrackNames"])
    muted = set(adjustment["muteTrackNames"])
    if active & muted:
        raise ValueError("Live adjustment enables and mutes the same track")
    motions = {
        (track["trackName"], clip["clipName"]): clip["motionDefine"]
        for track in adjustment["overrideActorMotionTracks"] for clip in track["clips"]
    }
    remaining = set(motions)

    def cab(file, index):
        return Path(file.externals[index - 1].path).name.lower()

    def visit(track, path):
        data = track.read_typetree()
        path = (*path, data["m_Name"])
        name = "/".join(path)
        if name in active or name in muted:
            data["m_Muted"] = int(name in muted)
            track.save_typetree(data)
            active.discard(name)
            muted.discard(name)
        if path[0] == "Actor":
            for clip in data["m_Clips"]:
                key = (path[-1], clip["m_DisplayName"])
                if key not in motions:
                    continue
                child, = referenced_tracks(track, [clip["m_Asset"]])
                value = child.read_typetree()
                ref = motions[key]
                target_cab = cab(owner.assets_file, ref["m_FileID"])
                file_id, = [i for i in range(1, len(child.assets_file.externals) + 1)
                            if cab(child.assets_file, i) == target_cab]
                value["motion"] = {"m_FileID": file_id, "m_PathID": ref["m_PathID"]}
                value["exposedMotion"]["exposedName"] = ""
                child.save_typetree(value)
                remaining.remove(key)
        for child in referenced_tracks(track, data.get("m_Children", [])):
            visit(child, path)

    for obj in environment.objects:
        if obj.type.name != "PlayableDirector":
            continue
        director = obj.read()
        if not director.m_PlayableAsset.m_PathID:
            continue
        name = director.m_GameObject.read().m_Name
        if name not in {"Actor", "Camera", "Light", "Effect", "EquipmentController"}:
            continue
        asset = director.m_PlayableAsset.deref()
        for track in referenced_tracks(asset, asset.read_typetree()["m_Tracks"]):
            visit(track, (name,))
    if active or muted or remaining:
        raise ValueError(f"Unresolved Live adjustment: {sorted(active | muted)}, {sorted(remaining)}")
    return adjustment["overrideActorHierarchyTransforms"]
