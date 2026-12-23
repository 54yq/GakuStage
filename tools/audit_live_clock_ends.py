"""Inventory local Stage timeline endpoints. Static candidates need runtime confirmation."""
import argparse
import csv
import hashlib
import json
from pathlib import Path

import UnityPy


def inspect(data):
    directors = {}
    for obj in UnityPy.load(data).objects:
        if obj.type.name != "PlayableDirector":
            continue
        director = obj.read()
        name = director.m_GameObject.read().m_Name
        if not director.m_PlayableAsset.m_PathID:
            continue
        asset = director.m_PlayableAsset.deref()
        tree = asset.read_typetree()
        tracks = {}
        implicit = {}

        def visit(pointer, root=None):
            track = asset.assets_file.objects[pointer["m_PathID"]].read_typetree()
            if track.get("m_Muted"):
                return
            key = root or track["m_Name"]
            bounds = tracks.setdefault(key, [None, 0])
            for clip in track.get("m_Clips", []):
                start = clip["m_Start"]
                bounds[0] = start if bounds[0] is None else min(bounds[0], start)
                bounds[1] = max(bounds[1], start + clip["m_Duration"])
            # Animation tracks in infinite mode have no TimelineClip entries.
            animation = track.get("m_InfiniteClip", {}).get("m_PathID")
            if animation and not track.get("m_Clips"):
                clip = asset.assets_file.objects[animation].read_typetree()
                stop = clip["m_MuscleClip"]["m_StopTime"]
                implicit[key] = max(implicit.get(key, 0), stop)
            for child in track.get("m_Children", []):
                visit(child, key)

        for track in tree["m_Tracks"]:
            visit(track)
        end = max(max((item[1] for item in tracks.values()), default=0),
                  max(implicit.values(), default=0))
        if tree.get("m_DurationMode") == 1:
            end = tree["m_FixedDuration"]
        directors.setdefault(name, []).append(dict(end=end, wrap=director.m_WrapMode,
                                                    tracks=tracks, infinite=implicit))
    return directors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    requests = args.game / "GakuLoader/plugins/GakuStage/Prepare/requests.tsv"
    cache = args.game / "octo/v1/400"
    inputs = {}
    with requests.open(encoding="utf-8-sig") as src:
        for stage, variant, name, relative, size, digest, _ in csv.reader(src, delimiter="\t"):
            info = inputs.setdefault(digest, dict(name=name, relative=relative, size=int(size), stages=[]))
            info["stages"].append(stage)
    with args.output.open("w", encoding="utf-8") as out:
        for digest, info in inputs.items():
            relative = info["relative"]
            try:
                source = cache / relative
                if not source.exists():
                    source = cache / ("A" + relative[-32:])
                if not source.resolve().is_relative_to(cache.resolve()):
                    raise ValueError("unexpected cache path")
                data = source.read_bytes()
                if len(data) != info["size"] or hashlib.sha256(data).hexdigest() != digest:
                    raise ValueError("cache version mismatch")
                info["directors"] = inspect(data)
            except (OSError, KeyError, ValueError, AttributeError, TypeError) as exc:
                info["error"] = str(exc)
            print(json.dumps(info), file=out, flush=True)
    errors = sum("error" in item for item in inputs.values())
    print(f"{len(inputs)} timelines, {errors} unavailable")
    return int(errors > 0)


if __name__ == "__main__":
    raise SystemExit(main())
