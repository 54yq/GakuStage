"""Compare all-008 focus references and DOF clips between native and installed bundles."""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path

import UnityPy
from UnityPy.classes import PPtr
from prepare_roar_timeline import streamed_keys


def obj(file, ref):
    return PPtr(assetsfile=file, **ref).deref()


def path(transform):
    names = []
    while transform:
        names.append(transform.m_GameObject.read().m_Name)
        transform = transform.m_Father.read() if transform.m_Father.path_id else None
    return "/".join(reversed(names))


def inspect_bundle(bundle, targets):
    env = UnityPy.load(str(bundle))
    clips, animation, markers, parent_positions, camera_focus = [], {}, {}, {}, {}
    target_names = {target.rsplit("/", 1)[-1] for target in targets}
    for item in env.objects:
        if item.type.name != "PlayableDirector":
            continue
        director = item.read()
        if not director.m_PlayableAsset.path_id:
            continue
        owner = director.m_GameObject.read().m_Name
        timeline = director.m_PlayableAsset.deref()
        entry = item.read_typetree()
        references = dict(entry["m_ExposedReferences"]["m_References"])
        bindings = {row["key"]["m_PathID"]: row["value"] for row in entry["m_SceneBindings"]}

        def visit(track):
            data = track.read_typetree()
            name = data["m_Name"]
            infinite = data.get("m_InfiniteClip", {})
            binding = bindings.get(track.path_id)
            if infinite.get("m_PathID") and binding and binding["m_PathID"]:
                bound = obj(item.assets_file, binding).read()
                game_object = bound.m_GameObject.read()
                for component in game_object.m_Component:
                    if component.component.type.name == "Transform":
                        target = path(component.component.read())
                        if target in targets:
                            anim = obj(track.assets_file, infinite).read_typetree()
                            curves = None
                            offset = data["m_InfiniteClipOffsetPosition"]
                            bindings_in_clip = anim["m_ClipBindingConstant"]["genericBindings"]
                            if (not data.get("m_InfiniteClipTimeOffset") and
                                    not data.get("m_InfiniteClipRemoveOffset") and
                                    not any(data["m_InfiniteClipOffsetEulerAngles"].values()) and
                                    len(bindings_in_clip) == 1 and
                                    all(bindings_in_clip[0][key] == value for key, value in
                                        {"typeID": 4, "path": 0, "attribute": 1}.items())):
                                channels = streamed_keys(anim, allow_dense=True)
                                if len(channels) == 3 and all(channels):
                                    curves = channels
                            animation[target] = {"director": owner, "track": name,
                                                 "clip": anim["m_Name"], "localPosition": curves,
                                                 "positionOffset": [offset[axis] for axis in "xyz"]}
                        break

            for row in data.get("m_Clips", []):
                asset = obj(track.assets_file, row["m_Asset"])
                if asset.type.name != "MonoBehaviour":
                    continue
                definition = asset.read_typetree()
                profile = definition.get("volumeProfile")
                priority = None
                if "volume" in definition:
                    reference = definition["volume"]
                    volume = references.get(reference["exposedName"], reference["defaultValue"])
                    if not volume["m_PathID"]:
                        continue
                    volume_obj = obj(item.assets_file, volume)
                    profile = volume_obj.read_typetree().get("sharedProfile")
                    priority = definition.get("initialVolumePriority")
                    profile_source = volume_obj.assets_file
                else:
                    profile_source = asset.assets_file
                if not profile or not profile["m_PathID"]:
                    continue
                profile_obj = obj(profile_source, profile)
                for ref in profile_obj.read_typetree().get("components", []):
                    component = obj(profile_obj.assets_file, ref).read_typetree()
                    if component.get("m_Name") == "VLDOF":
                        clips.append(dict(director=owner, track=name, start=row["m_Start"],
                                          end=row["m_Start"] + row["m_Duration"], priority=priority,
                                          easeIn=row["m_EaseInDuration"], easeOut=row["m_EaseOutDuration"],
                                          blendIn=row["m_BlendInDuration"], blendOut=row["m_BlendOutDuration"],
                                          parameters={key: value for key, value in component.items()
                                                      if key == "active" or not key.startswith("m_")}))
            for ref in data.get("m_Children", []):
                visit(obj(track.assets_file, ref))

        for ref in timeline.read_typetree().get("m_Tracks", []):
            visit(obj(timeline.assets_file, ref))

    for item in env.objects:
        if item.type.name != "GameObject":
            continue
        go = item.read()
        if go.m_Name.startswith("mot_live_all-008_in_c_"):
            for component in go.m_Component:
                if component.component.type.name != "MonoBehaviour":
                    continue
                data = component.component.read_typetree()
                target = data.get("target")
                if isinstance(target, dict) and target.get("m_PathID") and "offset" in data:
                    camera_focus[go.m_Name] = dict(path=path(obj(item.assets_file, target).read()),
                                                   offset=data["offset"])
        if go.m_Name not in target_names:
            continue
        for component in go.m_Component:
            if component.component.type.name != "Transform":
                continue
            transform = component.component.read()
            name = path(transform)
            if name in targets:
                chain = []
                while transform:
                    v, q, s = transform.m_LocalPosition, transform.m_LocalRotation, transform.m_LocalScale
                    chain.append([(v.x, v.y, v.z), (q.x, q.y, q.z, q.w), (s.x, s.y, s.z)])
                    transform = transform.m_Father.read() if transform.m_Father.path_id else None
                if all(r == (0, 0, 0, 1) and s == (1, 1, 1) for _, r, s in chain):
                    markers[name] = list(map(sum, zip(*(v for v, _, _ in chain))))
                    parent_positions[name] = [a-b for a,b in zip(markers[name], chain[0][0])]
    return dict(clips=sorted(clips, key=lambda row: (row["director"], row["track"], row["start"])),
                animatedMarkers=animation, fixedMarkerCoordinates=markers,
                markerParentCoordinates=parent_positions, cameraFocus=camera_focus)


def sample(keys, time):
    for left, right in zip(keys, keys[1:]):
        if left[0] <= time <= right[0]:
            dt = time - left[0]
            return ((left[1] * dt + left[2]) * dt + left[3]) * dt + left[4]
    return keys[0 if time < keys[0][0] else -1][4]


def focus_at(shot, target, seconds):
    optics = shot["optics"]
    time = (seconds - shot["start"]) * optics["speed"] + optics["clipIn"]
    a, b, c, x, y, z, w = [sample(keys, time) for keys in optics["localPose"]]
    norm = x*x + y*y + z*z + w*w
    forward = (2*(x*z+y*w)/norm, 2*(y*z-x*w)/norm, 1-2*(x*x+y*y)/norm)
    delta = tuple(p-q for p, q in zip(target, (a, b, c)))
    return [sum(p*q for p, q in zip(delta, forward)), math.sqrt(sum(p*p for p in delta))]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("native", "installed", "profile", "runtime", "output"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    shots = json.loads(args.profile.read_text("utf-8-sig"))["cameraShots"]
    runtime = json.loads(args.runtime.read_text("utf-8-sig"))
    groups = defaultdict(list)
    for shot in shots:
        groups["/".join(shot["focus"]["path"])].append(shot["name"])
    native, installed = (inspect_bundle(bundle, groups.keys()) for bundle in (args.native, args.installed))
    manifest_focus = {shot["name"]: dict(path="/".join(shot["focus"]["path"]), offset=shot["focus"]["offset"])
                      for shot in shots}
    result = dict(native=native, installed=installed, sameDofClips=native["clips"] == installed["clips"],
                  sameAnimation=native["animatedMarkers"] == installed["animatedMarkers"], markers=groups,
                  cameraFocusMismatches=[name for name, binding in manifest_focus.items()
                                         if any(bundle["cameraFocus"].get(name) != binding
                                                for bundle in (native, installed))],
                  shots=[])
    for index, shot in enumerate(shots):
        name = "/".join(shot["focus"]["path"])
        start, end = shot["start"], shot["end"]
        marker = native["fixedMarkerCoordinates"].get(name)
        samples = [focus_at(shot, marker, start + (end-start)*n/100) for n in range(101)] if (
            marker and not name.startswith("VirtualActor_") and name not in native["animatedMarkers"]
        ) else []
        animated_samples = []
        animation = native["animatedMarkers"].get(name, {})
        if (curves := animation.get("localPosition")) and name in native["markerParentCoordinates"]:
            parent = [a+b for a,b in zip(native["markerParentCoordinates"][name], animation["positionOffset"])]
            times = {start + n/120 for n in range(math.ceil((end-start)*120))}
            times.update(key[0] for axis in curves for key in axis if start <= key[0] < end)
            animated_samples = [
                (t, focus_at(shot, [p+sample(keys, t) for p, keys in zip(parent, curves)], t)[0])
                for t in sorted(times)
            ]
        result["shots"].append(dict(index=index, name=shot["name"], start=start, end=end, marker=name,
                                    nativeDofClips=[i for i, row in enumerate(native["clips"])
                                                    if row["start"] < end and row["end"] > start],
                                    fixedAxialRange=[min(x[0] for x in samples), max(x[0] for x in samples)] if samples else None,
                                    fixedRadialRange=[min(x[1] for x in samples), max(x[1] for x in samples)] if samples else None,
                                    animatedAxialRange=[min(x[1] for x in animated_samples), max(x[1] for x in animated_samples)]
                                    if animated_samples else None,
                                    animatedInvalidTimes=[t for t, depth in animated_samples if depth <= .05],
                                    runtime=[row for row in runtime if row["shot"] == index]))
    selected = result["shots"][23]
    marker = native["fixedMarkerCoordinates"][selected["marker"]]
    result["at40Seconds"] = focus_at(shots[23], marker, 40.0)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2)+"\n", "utf-8")
    print(f"{len(shots)} shots, {len(groups)} targets, {len(native['clips'])} native DOF clips")
    print("Same native/installed DOF and marker animation:", result["sameDofClips"], result["sameAnimation"])
    print("Camera focus reference mismatches:", result["cameraFocusMismatches"])
    print("40 s axial/radial:", result["at40Seconds"])


if __name__ == "__main__":
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    main()
