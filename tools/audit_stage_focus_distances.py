"""Screen every installed Stage cut for positive axial depth that masks a distance error."""
import argparse
from collections import Counter
import csv
import json
import math
from pathlib import Path
import warnings

import UnityPy

from audit_all008_focus import focus_at, obj, path, sample
from prepare_roar_timeline import streamed_keys


def find_targets(env, names):
    targets = {}
    leaves = {name.rsplit("/", 1)[-1] for name in names}
    for item in env.objects:
        if item.type.name != "GameObject":
            continue
        go = item.read()
        if go.m_Name not in leaves:
            continue
        for ref in go.m_Component:
            if ref.component.type.name == "Transform":
                transform = ref.component.read()
                full_path = path(transform)
                if full_path in names:
                    targets[full_path] = transform
                break
    return targets


def world(point, transform):
    while transform:
        s, q, p = transform.m_LocalScale, transform.m_LocalRotation, transform.m_LocalPosition
        a, b, c = point[0]*s.x, point[1]*s.y, point[2]*s.z
        x, y, z, w = q.x, q.y, q.z, q.w
        u, v, r = y*c-z*b, z*a-x*c, x*b-y*a
        point = (p.x+a+2*(w*u+y*r-z*v), p.y+b+2*(w*v+z*u-x*r), p.z+c+2*(w*r+x*v-y*u))
        transform = transform.m_Father.read() if transform.m_Father.path_id else None
    return point


def animated_paths(env, wanted):
    animated = {}
    for item in env.objects:
        if item.type.name != "PlayableDirector":
            continue
        director = item.read()
        for pair in director.m_SceneBindings:
            if not pair.key.path_id or not pair.value.path_id:
                continue
            target = pair.value.deref()
            if target.type.name != "Animator":
                continue
            game_object = target.read().m_GameObject.read()
            transform = next((row.component.read() for row in game_object.m_Component
                              if row.component.type.name == "Transform"), None)
            if not transform:
                continue
            name = path(transform)
            if name not in wanted:
                continue
            track = pair.key.read_typetree()
            infinite = track.get("m_InfiniteClip", {})
            if not infinite.get("m_PathID"):
                if track.get("m_Clips"):
                    animated[name] = None
                continue
            clip = obj(pair.key.deref().assets_file, infinite).read_typetree()
            bindings = clip["m_ClipBindingConstant"]["genericBindings"]
            if (len(bindings) != 1 or bindings[0]["typeID"] != 4 or bindings[0]["attribute"] != 1 or
                    bindings[0]["path"] != 0 or track.get("m_InfiniteClipTimeOffset") or
                    track.get("m_InfiniteClipRemoveOffset") or
                    any(track.get("m_InfiniteClipOffsetEulerAngles", {}).values())):
                animated[name] = None
                continue
            keys = streamed_keys(clip, allow_dense=True)
            offset = track["m_InfiniteClipOffsetPosition"]
            animated[name] = (keys, tuple(offset[k] for k in "xyz")) if len(keys) == 3 and all(keys) else None
    return animated


def constrained(transform):
    while transform:
        if any(row.component.type.name in {"PositionConstraint", "ParentConstraint", "LookAtConstraint"}
               for row in transform.m_GameObject.read().m_Component):
            return True
        transform = transform.m_Father.read() if transform.m_Father.path_id else None
    return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("catalog", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--include-all-stages", action="store_true")
    parser.add_argument("--near-meters", type=float, default=0,
                        help="Use only the relative cutoff at spatial distances up to this limit.")
    args = parser.parse_args()
    titles = {row["id"]: row.get("musicTitle", "") for row in json.loads(args.catalog.read_text("utf-8"))["stages"]}
    profiles = {}
    counts = Counter()
    for file in sorted(args.assets.glob("*.performance.json")):
        p = json.loads(file.read_text("utf-8-sig"))
        counts["profiles"] += 1
        editions = profiles.setdefault(p["stage"], [])
        if not any(prior["cameraShots"] == p["cameraShots"] for prior in editions):
            editions.append(p)
    table, deferred = [], []
    for stage, editions in profiles.items():
        if stage == "env_3d_live_all008-00-noon" and not args.include_all_stages:
            continue
        for profile in editions:
            counts["distinct_camera_sets"] += 1
            shots = profile["cameraShots"]
            counts["shots"] += len(shots)
            selected = []
            for index, shot in enumerate(shots):
                focus = shot.get("focus", {})
                names = focus.get("path", [])
                if isinstance(names, str) or not names or any(n.startswith("VirtualActor_") for n in names):
                    continue
                selected.append((index, shot, "/".join(names)))
            counts["stage_marker_shots"] += len(selected)
            if not selected:
                continue
            env = UnityPy.load(str(args.assets / profile["timeline"]))
            targets = find_targets(env, {name for _, _, name in selected})
            ancestors = {"/".join(name.split("/")[:i]) for name in targets for i in range(1,len(name.split("/"))+1)}
            animation = animated_paths(env, ancestors)
            for index, shot, name in selected:
                base = dict(Stage=stage, Live=titles.get(stage, ""), Index=index, Shot=shot["name"],
                            Marker=name, Start=shot["start"], End=shot["end"])
                transform = targets.get(name)
                pose = shot.get("optics", {}).get("localPose")
                if not transform or not pose or not all(pose) or constrained(transform) or any(
                    name.startswith(n + "/") for n in animation
                ) or (name in animation and animation[name] is None):
                    deferred.append(base)
                    continue
                if name in animation:
                    keys, offsets = animation[name]
                    parent = transform.m_Father.read() if transform.m_Father.path_id else None
                    position = lambda t: world(tuple(o+sample(k,t) for o,k in zip(offsets,keys)),parent)
                    kind = "animated"
                else:
                    fixed = world((0, 0, 0), transform)
                    position = lambda _: fixed
                    kind = "fixed"
                points = []
                gap = shot["focus"].get("offset", 0)
                next_start = shots[index + 1]["start"] if index + 1 < len(shots) else shot["end"]
                cut_end = min(shot["end"], next_start)
                for i in range(math.ceil((cut_end-shot["start"])*30)):
                    t = shot["start"] + i/30
                    if t >= cut_end:
                        break
                    depth, distance = focus_at(shot, position(t), t)
                    depth, distance = depth+gap, distance+gap
                    if depth > .05 and distance > .05:
                        points.append((distance-depth, (distance-depth)/distance, t, depth, distance))
                counts["sampled_stage_marker_shots"] += 1
                if not points:
                    continue
                large = [row for row in points if row[1] >= .10 and
                         (row[0] >= .5 or row[4] <= args.near_meters)]
                if not large:
                    continue
                delta, relative, t, axial, radial = max(large, key=lambda r: r[1] if args.near_meters else r[0])
                near_only = [row for row in large if row[0] < .5]
                table.append(dict(**base, Kind=kind, Time=t, AxialMeters=axial, SpatialMeters=radial,
                                  DifferenceMeters=delta, RelativeDifference=relative, AffectedSamples=len(large),
                                  NearOnlySamples=len(near_only)))
        print(stage, len(table), flush=True)
    table.sort(key=lambda r:r["DifferenceMeters"], reverse=True)
    args.output.mkdir(parents=True, exist_ok=True)
    with (args.output / "positive-depth-candidates.csv").open("w",encoding="utf-8-sig",newline="") as file:
        writer=csv.DictWriter(file,fieldnames=list(table[0]))
        writer.writeheader()
        writer.writerows(table)
    result=dict(stages=len(profiles) - int(not args.include_all_stages and "env_3d_live_all008-00-noon" in profiles),
                nearMeters=args.near_meters, counts=dict(counts), candidates=len(table),
                candidateStages=len({r["Stage"] for r in table}), deferred=deferred)
    (args.output / "screening-summary.json").write_text(json.dumps(result,ensure_ascii=False,indent=2)+"\n","utf-8")
    print({**result, "deferred":len(deferred)})


if __name__ == "__main__":
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    warnings.filterwarnings("ignore", message="No valid Unity version found.*")
    main()
