"""Read live timeline structure and classify bindings for the Stage importer."""
import argparse
import json
from collections import Counter
from pathlib import Path


STAGE_ADAPTERS = {"Light", "EquipmentController", "Effect", "Environment", "Gobo"}
SPECIAL_ADAPTERS = {
    "Actor": "actor",
    "Camera": "camera",
    "Audio": "external_audio",
    "Monitor": "screen_render",
    "Mob": "crowd",
    "Titan": "interactive_live",
    "Subtitle": "subtitle",
    "Other": "mixed",
}


def target_name(reference):
    if not reference or not reference.m_PathID:
        return None
    value = reference.read()
    go = getattr(value, "m_GameObject", None)
    return go.read().m_Name if go and go.m_PathID else getattr(value, "m_Name", None)


def referenced_tracks(asset, records):
    for ref in records:
        if ref["m_FileID"] != 0:
            raise ValueError(f"External timeline track {ref}")
        yield asset.assets_file.objects[ref["m_PathID"]]


def track_inventory(director, include_clip_details=True):
    asset = director.m_PlayableAsset.deref()
    bindings = {entry.key.m_PathID: entry.value for entry in director.m_SceneBindings}

    def component_type(obj):
        data = obj.read()
        script = getattr(data, "m_Script", None)
        if script is None:
            return obj.type.name
        return script.read().m_ClassName if script.m_PathID else "UnresolvedMonoBehaviour"

    def read(track):
        data = track.read_typetree()
        clip_types = Counter()
        clips = []
        for clip in data.get("m_Clips", []):
            for child in referenced_tracks(track, [clip["m_Asset"]]):
                authored = child.read_typetree()
                script = authored.get("m_Script")
                kind = child.type.name
                if script and script["m_PathID"]:
                    kind = next(referenced_tracks(track, [script])).read().m_ClassName
                clip_types[kind] += 1
                if not include_clip_details:
                    continue
                row = {"type": kind, "pathId": child.path_id,
                       "start": clip["m_Start"], "duration": clip["m_Duration"],
                       "clipIn": clip["m_ClipIn"], "timeScale": clip["m_TimeScale"],
                       "blendIn": clip.get("m_BlendInDuration"), "blendOut": clip.get("m_BlendOutDuration"),
                       "preExtrapolation": clip.get("m_PreExtrapolationMode"),
                       "postExtrapolation": clip.get("m_PostExtrapolationMode")}
                if kind.startswith("LiveEquipment"):
                    row["equipmentParameters"] = {key: value for key, value in authored.items()
                                                  if not key.startswith("m_")}
                if kind == "MotionDefinePlayerTimelineAsset":
                    row["motion"] = authored["motion"]
                    row["exposedMotion"] = authored["exposedMotion"]
                if kind == "CampusVolumeProfileTimelineAsset":
                    reference = authored["volumeProfile"]
                    row["volumeProfile"] = reference
                    if reference["m_PathID"] and reference["m_FileID"] == 0:
                        profile, = referenced_tracks(child, [reference])
                        settings = []
                        for component in referenced_tracks(profile, profile.read_typetree()["components"]):
                            name = component.read().m_Script.read().m_ClassName
                            if name in ("VLDOF", "VLActorShadow"):
                                values = component.read_typetree()
                                settings.append({"type": name, "pathId": component.path_id,
                                                 "parameters": {k: v for k, v in values.items() if not k.startswith("m_")}})
                        if settings:
                            row["renderParameters"] = settings
                clips.append(row)
        markers = []
        for marker in referenced_tracks(track, data.get("m_Markers", {}).get("m_Objects", [])):
            value = marker.read_typetree()
            markers.append({"pathId": marker.path_id, "type": component_type(marker),
                            "time": value.get("m_Time"), "name": value.get("m_Name")})
        target = bindings.get(track.path_id)
        return {
            "name": data["m_Name"], "pathId": track.path_id, "type": component_type(track),
            "clipTypes": dict(clip_types), "clips": clips, "target": target_name(target),
            "targetPathId": target.m_PathID if target else 0,
            "targetType": target.type.name if target and target.m_PathID else None,
            "bindingComponent": component_type(target.deref())
                                if target and target.m_PathID and target.type.name == "MonoBehaviour" else None,
            "markers": markers,
            "infiniteClip": data.get("m_InfiniteClip"),
            "muted": bool(data.get("m_Muted", False)),
            "children": [read(t) for t in referenced_tracks(track, data.get("m_Children", []))],
        }

    content = asset.read_typetree()
    refs = list(content["m_Tracks"])
    marker_track = content.get("m_MarkerTrack")
    if marker_track and marker_track["m_PathID"] and marker_track not in refs:
        refs.append(marker_track)
    return [read(t) for t in referenced_tracks(asset, refs)]


def read_master(environment):
    masters = [obj.read() for obj in environment.objects if obj.type.name == "PlayableDirector"
               and target_name(obj.read().m_GameObject) == "MasterTimeline"]
    if len(masters) != 1:
        raise ValueError(f"Expected one MasterTimeline, found {len(masters)}")
    return masters[0]


def inspect_master(master, include_clip_details=True):
    asset = master.m_PlayableAsset.deref()
    references = dict(master.m_ExposedReferences.m_References)
    found = {}
    for track in referenced_tracks(asset, asset.read_typetree()["m_Tracks"]):
        data = track.read_typetree()
        for clip in data.get("m_Clips", []):
            child, = referenced_tracks(track, [clip["m_Asset"]])
            link = child.read_typetree().get("directorReference")
            if not link:
                continue
            ref = references.get(link["exposedName"])
            name = target_name(ref)
            if not name or ref.type.name != "PlayableDirector":
                raise ValueError(f"Unresolved Live director reference for {data['m_Name']}")
            window = {"start": clip["m_Start"], "duration": clip["m_Duration"],
                      "clipIn": clip["m_ClipIn"], "timeScale": clip["m_TimeScale"]}
            if name not in found:
                adapter = "stage" if name in STAGE_ADAPTERS else SPECIAL_ADAPTERS.get(name, "unsupported")
                found[name] = {"name": name, "adapter": adapter, "windows": [],
                               "tracks": track_inventory(ref.read(), include_clip_details)}
            found[name]["windows"].append(window)
    if not found:
        raise ValueError("MasterTimeline has no resolved director controls")
    return found


def select_supported_branches(director, supported, extra_roots=None):
    """Keep only explicitly supported track types and their scene bindings."""
    asset = director.m_PlayableAsset.deref()
    content = asset.read_typetree()
    kept = []
    bindings = set()

    def supported_tree(track, kinds):
        if track.read().m_Script.read().m_ClassName not in kinds:
            return None
        out = {track.path_id}
        for child in referenced_tracks(track, track.read_typetree().get("m_Children", [])):
            ids = supported_tree(child, kinds)
            if ids is None:
                return None
            out.update(ids)
        return out

    expected = set(supported)
    for ref in content["m_Tracks"]:
        track, = referenced_tracks(asset, [ref])
        if extra_roots and track.path_id in extra_roots:
            expected.add(track.read().m_Name)
            kept.append(ref)
            bindings.update(item.path_id for item in extra_roots[track.path_id])
            continue
        kinds = supported.get(track.read().m_Name)
        ids = supported_tree(track, kinds) if kinds else None
        if ids:
            kept.append(ref)
            bindings.update(ids)
    names = [track.read().m_Name for track in referenced_tracks(asset, kept)]
    if set(names) != expected or (not extra_roots and len(names) != len(supported)):
        raise ValueError(f"Mixed director branches drifted: expected {list(supported)}, got {names}")
    content["m_Tracks"] = kept
    marker_ref = content.get("m_MarkerTrack")
    if marker_ref and marker_ref["m_PathID"]:
        marker_track, = referenced_tracks(asset, [marker_ref])
        markers = marker_track.read_typetree().get("m_Markers", {}).get("m_Objects", [])
        if all(marker.read().m_Script.read().m_ClassName == "CampusCutMarker"
               for marker in referenced_tracks(marker_track, markers)):
            if marker_ref not in kept:
                names.append(marker_track.read().m_Name)
        else:
            content["m_MarkerTrack"] = {"m_FileID": 0, "m_PathID": 0}
    asset.save_typetree(content)
    director.m_SceneBindings = [entry for entry in director.m_SceneBindings if entry.key.m_PathID in bindings]
    return names


def scene_inventory(environment):
    """Inventory components outside the timeline as well as unbound director objects."""
    counts = Counter()
    renderer_modes = Counter()
    errors = []
    rendering = []
    selectors = ("Light", "Shadow", "DOF", "Focus", "Render", "Volume", "Probe",
                 "Camera", "PlayableDirector", "Video", "Cri", "Force", "Collider",
                 "Rigid", "Particle", "Audio", "Constraint", "Wind", "Canvas", "Physics",
                 "Laser", "Flare", "Equipment", "Prop", "Decal", "TimelineController")
    builtin_details = {
        "LiveLaser": ("id", "_renderer", "horizontal", "vertical", "laserType", "lightType", "animationTime",
                      "color", "laserCount", "laserAngle", "radius", "length", "randomSpeed"),
        "LiveLightBasic": ("id", "horizontal", "vertical", "beam", "flares", "renderer"),
        "LiveLightComponent": ("id", "_light", "_intensityScale"),
        "LiveDirectionalLight": ("id", "_light", "master"),
        "LiveEquipmentReceiver": ("_equipments",),
        "LiveEquipmentController": ("_director",),
        "EquipmentValue": ("id", "reverseId", "targetTransform"),
        "CampusLiveTimelineController": ("_equipmentController", "_equipmentReceiver", "_actorPropSettings"),
        "Light": ("m_Type", "m_Intensity", "m_Shadows", "m_CullingMask"),
        "Camera": ("m_ClearFlags", "m_BackGroundColor", "m_CullingMask", "m_FocalLength"),
        "RenderSettings": ("m_SkyboxMaterial", "m_Sun", "m_AmbientMode", "m_AmbientIntensity", "m_Fog"),
        "UniversalAdditionalCameraData": ("m_RenderShadows", "m_RendererIndex", "m_VolumeLayerMask", "m_RenderPostProcessing"),
        "VLCinemachineFocusPoint": ("target", "offset"),
        "CampusLiveVolumeController": ("_priority", "_volumeProfileData"),
        "VLActorShadow": ("active", "shadowStrength", "lightDirectional", "directionalType", "useOffset"),
        "VLDOF": ("active", "focalPoint", "fNumber", "maxBlurSpread", "focalSize", "useFNumber"),
    }
    for obj in environment.objects:
        kind = obj.type.name
        try:
            if kind == "MonoBehaviour":
                value = obj.parse_monobehaviour_head()
                script = value.m_Script.read()
                name = script.m_ClassName
                kind = f"{script.m_Namespace}.{name}".lstrip(".")
            else:
                name = kind
                value = None
            counts[kind] += 1
            if not any(part.lower() in name.lower() for part in selectors):
                continue
            value = value or obj.read()
            if hasattr(value, "m_CastShadows"):
                renderer_modes[(kind, value.m_CastShadows, value.m_ReceiveShadows)] += 1
                continue
            data = obj.read_typetree() if name in builtin_details else {}
            owner = getattr(value, "m_GameObject", None)
            entry = {"type": kind, "pathId": obj.path_id,
                     "owner": target_name(owner),
                     "ownerPathId": owner.m_PathID if owner else 0,
                     "enabled": getattr(value, "m_Enabled", None),
                     "settings": {key: data[key] for key in builtin_details.get(name, ()) if key in data}}
            if name == "VLCinemachineFocusPoint" and data.get("target", {}).get("m_FileID") == 0:
                target = obj.assets_file.objects.get(data["target"]["m_PathID"])
                if target:
                    entry["focusTarget"] = target_name(target.read().m_GameObject)
            rendering.append(entry)
        except (AttributeError, KeyError, FileNotFoundError, TypeError, ValueError) as error:
            errors.append({"pathId": obj.path_id, "type": kind, "error": str(error)})
    return {
        "objectTypes": dict(sorted(counts.items())),
        "rendererShadowModes": [{"type": kind, "cast": cast, "receive": receive, "count": count}
                                for (kind, cast, receive), count in sorted(renderer_modes.items())],
        "components": rendering,
        "unresolved": errors,
    }


def equipment_bindings(directors, scene):
    """Resolve EquipmentValue bit positions against authored receiver component IDs."""
    components = {c["pathId"]: c for c in scene["components"] if c["enabled"] is not None}
    controllers = [c for c in scene["components"] if c["type"].endswith(".CampusLiveTimelineController")]
    if len(controllers) != 1:
        return []
    receiver_ref = controllers[0]["settings"]["_equipmentReceiver"]
    receiver = components.get(receiver_ref["m_PathID"]) if receiver_ref["m_FileID"] == 0 else None
    if not receiver:
        return []
    devices = {}
    for reference in receiver["settings"]["_equipments"]:
        device = components.get(reference["m_PathID"]) if reference["m_FileID"] == 0 else None
        if device and "id" in device["settings"]:
            devices.setdefault(device["settings"]["id"], []).append({
                "componentPathId": device["pathId"], "owner": device["owner"], "type": device["type"]})

    def resolve(tracks, parents=()):
        for track in tracks:
            path = (*parents, track["name"])
            if track["bindingComponent"] == "EquipmentValue":
                value = components.get(track["targetPathId"])
                if not value:
                    raise ValueError(f"Missing source EquipmentValue for {path}")
                ids = [64 * word + bit for word in range(7) for bit in range(64)
                       if value["settings"]["id"][f"id{word}"] & (1 << bit)]
                yield {"path": list(path), "trackPathId": track["pathId"], "type": track["type"],
                       "equipmentValuePathId": track["targetPathId"], "ids": ids,
                       "devices": [device for device_id in ids for device in devices.get(device_id, [])],
                       "unresolvedIds": [device_id for device_id in ids if device_id not in devices]}
            yield from resolve(track["children"], path)

    return list(resolve(directors.get("EquipmentController", {}).get("tracks", [])))


if __name__ == "__main__":
    import UnityPy

    from restore_old_stage_originals import stage_bundle_input

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("timeline", type=Path)
    parser.add_argument("--environment", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    timeline = UnityPy.load(stage_bundle_input(args.timeline))
    master = read_master(timeline)
    result = {
        "schemaVersion": 1,
        "sourceTimeline": args.timeline.name,
        "masterTracks": track_inventory(master),
        "directors": list(inspect_master(master).values()),
        "timelineScene": scene_inventory(timeline),
    }
    if args.environment:
        result["sourceEnvironment"] = args.environment.name
        result["environmentScene"] = scene_inventory(UnityPy.load(stage_bundle_input(args.environment)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False), encoding="utf-8")
