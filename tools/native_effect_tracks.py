"""Retain authored presentation tracks without reactivating the actor or audio directors."""


def tree(asset, ref):
    obj = asset.assets_file.objects[ref["m_PathID"]]
    yield obj
    for child in obj.read_typetree().get("m_Children", []):
        yield from tree(asset, child)


def kind(obj):
    return obj.parse_monobehaviour_head().m_Script.read().m_ClassName


def effect_roots(director):
    asset = director.m_PlayableAsset.deref()
    result = {}
    for ref in asset.read_typetree()["m_Tracks"]:
        objects = list(tree(asset, ref))
        root = objects[0]
        name = root.parse_monobehaviour_head().m_Name
        track_type = kind(root)
        if not (track_type in ("CampusCrossFadeTrack", "CampusVolumeTimelineTrack", "ActivationTrack")
                or (track_type == "GroupTrack" and name in ("Wind", "Mirror", "TRANSITION"))
                or (track_type == "ControlTrack" and name == "Wind")):
            continue
        types = {kind(obj) for obj in objects}
        if not types <= {"GroupTrack", "CampusCrossFadeTrack", "CampusVolumeTimelineTrack",
                         "ActivationTrack", "ControlTrack", "AnimationTrack"}:
            raise ValueError(f"Unexpected presentation branch {name}: {types}")
        result[root.path_id] = objects
    return result


def restore_wind_links(director, roots):
    # Preserve valid exposed references. Repair a dangling key only when another
    # binding already identifies the sole matching native GlobalWindVolume.
    refs = director.m_ExposedReferences.m_References
    known = dict(refs)
    fixed = []
    for objects in roots.values():
        for obj in objects:
            if kind(obj) != "CampusVolumeTimelineTrack":
                continue
            for clip in obj.read_typetree()["m_Clips"]:
                asset = obj.assets_file.objects[clip["m_Asset"]["m_PathID"]].read_typetree()
                ref = asset.get("volume")
                if not ref or ref["defaultValue"]["m_PathID"]:
                    continue
                key, label = ref["exposedName"], clip["m_DisplayName"]
                if key in known and known[key].path_id:
                    continue
                if not key or not label.startswith("Wind"):
                    continue
                candidates = {}
                for _, ptr in refs:
                    if (ptr.path_id and ptr.type.name == "MonoBehaviour"
                            and kind(ptr.deref()) == "GlobalWindVolume"
                            and ptr.read().m_GameObject.read().m_Name == label):
                        candidates[ptr.path_id] = ptr
                if len(candidates) != 1 or key in known:
                    raise ValueError(f"Unresolved volume {label} at {clip['m_Start']}")
                known[key] = next(iter(candidates.values()))
                refs.append((key, known[key]))
                fixed.append((key, label, clip["m_Start"]))
    return fixed

