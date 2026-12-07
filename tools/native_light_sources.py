"""Inventory native Live light bindings before generating Stage adapters."""
import argparse
import json
import math
import struct
import zlib
from collections import Counter, defaultdict
from pathlib import Path

import UnityPy
from UnityPy.enums import ClassIDType


LIGHT_WRITER_TYPES = {ClassIDType.GameObject, ClassIDType.Transform, ClassIDType.Light,
                      ClassIDType.MonoBehaviour, ClassIDType.LookAtConstraint,
                      ClassIDType.AimConstraint, ClassIDType.PositionConstraint,
                      ClassIDType.RotationConstraint, ClassIDType.ParentConstraint}


def transform_path(transform):
    parts = []
    while transform:
        parts.append(transform.m_GameObject.read().m_Name)
        transform = transform.m_Father.read() if transform.m_Father.m_PathID else None
    return tuple(reversed(parts))


def object_path(component):
    go = component.read() if component.type.name == "GameObject" else component.read().m_GameObject.read()
    transform = next((entry.component.read() for entry in go.m_Component
                      if entry.component.type.name in {"Transform", "RectTransform"}), None)
    return transform_path(transform)


def head_light_offset(position, rotation):
    """Match a head attachment that follows position and keeps authored rotation."""
    if not position or not rotation:
        return None
    for data, kind, source_weight in ((position, "Translation", 1), (rotation, "Rotation", 0)):
        if (not data["m_Enabled"] or not data["m_Active"] or data["m_Weight"] != 1
                or not all(data[f"m_Affect{kind}{axis}"] for axis in "XYZ")
                or len(data["m_Sources"]) != 1):
            return None
        source = data["m_Sources"][0]
        if source["sourceTransform"]["m_PathID"] or source["weight"] != source_weight:
            return None
    offset = position["m_TranslationOffset"]
    if offset["x"] or offset["z"] or not math.isfinite(offset["y"]):
        return None
    if any(rotation[field][axis] for field in ("m_RotationAtRest", "m_RotationOffset") for axis in "xyz"):
        return None
    return offset["y"]


def head_light_offset_from_target(transform):
    rotation = transform.m_LocalRotation
    if any((rotation.x, rotation.y, rotation.z)) or abs(rotation.w) != 1:
        return None
    owner = transform.m_GameObject.read()
    types = {"PositionConstraint", "RotationConstraint"}
    components = [entry.component.deref() for entry in owner.m_Component
                  if entry.component.type.name in types]
    if len(components) != len(types):
        return None
    data = {obj.type.name: obj.read_typetree() for obj in components}
    return head_light_offset(data.get("PositionConstraint"), data.get("RotationConstraint"))


def animation_layers(track, explicit_bindings):
    data = track.read_typetree()
    script = track.read().m_Script
    if not script.m_PathID or script.read().m_ClassName != "AnimationTrack":
        return
    yield track, data
    # Animation override layers share the parent Animator unless explicitly bound.
    for ref in data.get("m_Children", []):
        if not ref["m_FileID"] and ref["m_PathID"] not in explicit_bindings:
            yield from animation_layers(track.assets_file.objects[ref["m_PathID"]], explicit_bindings)


def bound_animation_layers(environment, descendants):
    for director in (obj.read() for obj in environment.objects if obj.type.name == "PlayableDirector"):
        explicit = {binding.key.m_PathID for binding in director.m_SceneBindings if binding.value.m_PathID}
        for binding in director.m_SceneBindings:
            if not binding.key.m_PathID or not binding.value.m_PathID:
                continue
            try:
                value = binding.value.deref()
            except FileNotFoundError:
                if binding.value.m_FileID:
                    continue
                raise
            if value.type.name not in {"Animator", "GameObject"}:
                continue
            relative_paths = descendants.get(object_path(value))
            if relative_paths:
                for track, data in animation_layers(binding.key.deref(), explicit):
                    yield director, relative_paths, track, data


def animation_track_writers(environment, paths):
    """Find actual animation bindings on fixtures and their animated ancestors."""
    if not paths:
        return {}
    descendants = defaultdict(dict)
    for path in paths:
        for depth in range(1, len(path) + 1):
            relative = "/".join(path[depth:]).encode("utf-8")
            descendants[path[:depth]][zlib.crc32(relative)] = path
    writers = defaultdict(list)
    for director, relative_paths, track, data in bound_animation_layers(environment, descendants):
        clips = []
        infinite = data.get("m_InfiniteClip")
        if infinite and infinite["m_PathID"]:
            clips.append((track, infinite, {"infinite": True, "offsetPosition": data["m_InfiniteClipOffsetPosition"],
                                           "offsetEuler": data["m_InfiniteClipOffsetEulerAngles"]}))
        for clip in data.get("m_Clips", []):
            asset_ref = clip["m_Asset"]
            if asset_ref["m_FileID"] or not asset_ref["m_PathID"]:
                continue
            asset = track.assets_file.objects[asset_ref["m_PathID"]]
            reference = asset.read_typetree().get("m_Clip")
            if reference and reference["m_PathID"]:
                clips.append((asset, reference, {"start": clip["m_Start"], "duration": clip["m_Duration"],
                                                  "clipIn": clip["m_ClipIn"], "speed": clip["m_TimeScale"]}))
        for owner, ref, window in clips:
            if ref["m_FileID"]:
                for path in relative_paths.values():
                    writers[path].append({"trackId": track.path_id, "unresolvedExternalClip": ref})
                continue
            animation = owner.assets_file.objects[ref["m_PathID"]].read_typetree()
            write_paths = defaultdict(set)
            for channel in animation["m_ClipBindingConstant"]["genericBindings"]:
                path = relative_paths.get(channel["path"])
                if path and channel["typeID"] in LIGHT_WRITER_TYPES:
                    write_paths[path].add((channel["typeID"], channel["attribute"]))
            for path, channels in write_paths.items():
                writers[path].append({
                    "director": director.m_GameObject.read().m_Name,
                    "track": data["m_Name"], "trackId": track.path_id,
                    "clipId": ref["m_PathID"], "muted": bool(data.get("m_Muted")),
                    "channels": sorted(channels), **window,
                })
    return dict(writers)


def inspect(path):
    environment = UnityPy.load(str(path))
    counts = Counter()
    constraints = []
    fixtures = set()
    for component in environment.objects:
        kind = component.type.name
        if kind == "MonoBehaviour":
            script = component.parse_monobehaviour_head().m_Script
            if script.m_PathID:
                try:
                    name = script.read().m_ClassName
                except FileNotFoundError:
                    counts["UnresolvedExternalScript"] += 1
                    continue
                if name in {"VLActorParameter", "VLActorShadow", "CampusLightTrack", "CampusLightAnchor"}:
                    counts[name] += 1
        elif kind == "Light":
            counts[f"UnityLight:{component.read_typetree()['m_Type']}"] += 1
            fixtures.add(object_path(component))
        elif kind in {"LookAtConstraint", "AimConstraint"}:
            lamp = object_path(component)
            raw = component.read_typetree()
            targets = []
            for source in raw["m_Sources"]:
                ref = source["sourceTransform"]
                target = component.assets_file.objects.get(ref["m_PathID"]) if not ref["m_FileID"] else None
                targets.append({"path": transform_path(target.read()) if target else None, "weight": source["weight"]})
            constraints.append({"path": lamp, "type": kind, "enabled": bool(raw["m_Enabled"]),
                                "active": bool(raw["m_Active"]), "weight": raw["m_Weight"], "targets": targets})
    writers = animation_track_writers(environment, fixtures | {row["path"] for row in constraints})
    for row in constraints:
        row["unityLight"] = row["path"] in fixtures
        row["animation"] = writers.get(row["path"], [])
        for entry in row["animation"]:
            if not entry.get("infinite") or not any(kind == 4 for kind, _ in entry["channels"]):
                continue
            clip = next(animation for animation in environment.objects
                        if animation.type.name == "AnimationClip" and animation.path_id == entry["clipId"])
            words = clip.read_typetree()["m_MuscleClip"]["m_Clip"]["data"]["m_StreamedClip"]["data"]
            if words and words[0] == 0xff7fffff:
                entry["streamDefaults"] = {
                    words[i]: struct.unpack("<f", struct.pack("<I", words[i + 4]))[0]
                    for i in range(2, 2 + words[1] * 5, 5)
                }
    return {"file": str(path), "counts": dict(counts), "constraints": constraints,
            "fixtureTracks": {"/".join(path): writers[path] for path in sorted(fixtures & writers.keys())}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, nargs="+")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    inputs = {path.name: path for root in args.input for path in
              (sorted(root.glob("tln_live_*.bundle")) if root.is_dir() else [root])}
    results, errors = [], {}
    for path in sorted(inputs.values()):
        try:
            results.append(inspect(path))
        except Exception as error:
            errors[str(path)] = f"{type(error).__name__}: {error}"
    args.output.write_text(json.dumps({"sources": results, "errors": errors}, ensure_ascii=False, indent=2),
                           encoding="utf-8")
    print(f"Inspected {len(results)} native timelines; {len(errors)} failed")
    return bool(errors)


if __name__ == "__main__":
    raise SystemExit(main())
