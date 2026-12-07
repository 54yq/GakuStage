"""Audit installed Stage playback against the native Live catalog and data."""
import argparse
import audioop
import csv
from collections import Counter
from functools import lru_cache
import json
from pathlib import Path
import wave

import UnityPy

from native_stage_import import track_inventory


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def tracks(rows):
    for row in rows:
        yield row
        yield from tracks(row.get("children", []))


def active_cast(rows):
    return sorted(row["name"] for row in tracks(rows)
                  if row["name"].startswith("Actor_") and not row["muted"]
                  and row["clipTypes"].get("MotionDefinePlayerTimelineAsset"))


def audio_details(assets, profile):
    name = profile.get("audio")
    if not name:
        return {"status": "not_in_profile"}
    path = assets / name
    if not path.is_file():
        return {"status": "file_missing", "file": name}
    try:
        with wave.open(str(path), "rb") as wav:
            duration = wav.getnframes() / wav.getframerate()
            if wav.getnchannels() != 2 or wav.getsampwidth() != 2 or duration <= 0:
                return {"status": "incompatible_pcm", "file": name}
            expected = wav.getnframes() * 4
            seconds = wav.getframerate()
            peak, received = 0, 0
            first = last = None
            while data := wav.readframes(seconds):
                magnitude = audioop.max(data, 2)
                peak = max(peak, magnitude)
                if magnitude:
                    if first is None:
                        first = received / 4 / seconds
                    last = (received + len(data)) / 4 / seconds
                received += len(data)
            status = "offline_ok"
            if received != expected or received > 128 * 1024 * 1024:
                status = "invalid_data_size"
            elif not peak:
                status = "silent_pcm"
            elif abs(duration - profile["durationSeconds"]) > 0.25:
                status = "duration_mismatch"
            return {"status": status, "file": name, "duration": duration, "firstNonzeroSecond": first,
                    "lastNonzeroSecond": last, "pcmPeak": peak}
    except (wave.Error, EOFError, OSError, ValueError) as error:
        return {"status": "read_error", "file": name, "error": str(error)}


@lru_cache(maxsize=512)
def motion_objects(bundle):
    return {(obj.assets_file.name.lower(), obj.path_id) for obj in UnityPy.load(str(bundle)).objects
            if obj.type.name in {"MonoBehaviour", "AnimationClip"}}


def motion_details(assets, profile, source_slots):
    timeline = assets / profile["timeline"]
    declared = sorted(profile.get("actorTracks", []))
    row = {"sourceSlots": source_slots, "declaredSlots": declared, "timeline": timeline.name}
    if not timeline.is_file():
        return {**row, "status": "timeline_missing"}
    deps = timeline.with_name(timeline.name + ".deps")
    if not deps.is_file():
        return {**row, "status": "dependency_manifest_missing"}
    dependencies = [assets / name.strip() for name in deps.read_text(encoding="utf-8-sig").splitlines()
                    if name.strip()]
    missing = sorted(path.name for path in dependencies if not path.is_file())
    if missing:
        return {**row, "status": "dependencies_missing", "missing": missing}
    if not declared:
        return {**row, "status": "stage_only" if source_slots else "no_source_actor_track"}
    environment = UnityPy.load(str(timeline))
    directors = [obj.read() for obj in environment.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Actor"]
    if len(directors) != 1:
        return {**row, "status": "actor_director_missing_or_ambiguous"}
    director = directors[0]
    owner = director.m_PlayableAsset.deref().assets_file
    installed = list(tracks(track_inventory(director)))
    installed_slots = active_cast(installed)
    row["packagedSlots"] = installed_slots
    row["clips"] = []
    refs = dict(director.m_ExposedReferences.m_References)
    candidates = set().union(*(motion_objects(path) for path in dependencies
                               if path.name.startswith(("mot_live_", "mog_live_"))
                               and path.suffix == ".bundle"))
    for track in installed:
        if track["name"] not in installed_slots and track["name"] != "ActorLayout":
            continue
        for clip in track["clips"]:
            if clip["type"] != "MotionDefinePlayerTimelineAsset":
                continue
            reference = clip["motion"]
            exposed = clip["exposedMotion"]
            reference_owner = owner
            override = refs.get(exposed["exposedName"])
            if override and override.m_PathID:
                reference = {"m_FileID": override.m_FileID, "m_PathID": override.m_PathID}
                reference_owner = override.assetsfile
            if not reference["m_PathID"]:
                reference = exposed["defaultValue"]
            file_id, path_id = reference["m_FileID"], reference["m_PathID"]
            cab = (reference_owner.externals[file_id - 1].path.replace("\\", "/").rsplit("/", 1)[-1].lower()
                   if file_id else reference_owner.name.lower())
            resolved = bool(path_id and ((cab, path_id) in candidates if file_id
                                         else path_id in reference_owner.objects))
            row["clips"].append({"slot": track["name"], "cab": cab, "pathId": path_id,
                                 "start": clip["start"], "duration": clip["duration"], "resolved": resolved})
    if set(declared) != set(installed_slots) or (source_slots and set(source_slots) != set(installed_slots)):
        status = "cast_mismatch"
    elif len(profile.get("actorLayout", [])) != len(declared):
        status = "layout_slot_mismatch"
    elif any(not clip["resolved"] for clip in row["clips"]):
        status = "motion_reference_unresolved"
    else:
        status = "offline_ok"
    return {**row, "status": status}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugins", type=Path, required=True)
    parser.add_argument("--source-audit", type=Path, required=True)
    parser.add_argument("--batch", type=Path, action="append", default=[])
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    assets = args.plugins / "GakuStage.Assets"
    stages = read_json(args.plugins / "GakuStage.UI/native_live_stages.json")["stages"]
    native = {row["id"]: row for row in read_json(args.source_audit)["timelines"]}
    history = [(path.parent.name, read_json(path)["timelines"]) for path in args.batch]
    results = []
    for stage in stages:
        label, timeline = stage["id"], stage.get("timelineAssetKey", "")
        native_row = native.get(timeline, {})
        source = native_row.get("inspection", {}).get("directors", {})
        source_slots = active_cast(source.get("Actor", {}).get("tracks", []))
        profile_path = assets / (label + ".performance.json")
        row = {**stage, "sourceActorSlots": source_slots, "sourceAudioDirector": "Audio" in source}
        if profile_path.is_file():
            profile = read_json(profile_path)
            row["audio"] = audio_details(assets, profile)
            try:
                row["motion"] = motion_details(assets, profile, source_slots)
            except (OSError, ValueError, KeyError, IndexError, AssertionError) as error:
                row["motion"] = {"status": "inspect_error", "error": f"{type(error).__name__}: {error}"}
        else:
            status = "profile_missing" if timeline else "stage_without_catalogued_song"
            row["audio"] = row["motion"] = {"status": status}
        row["runtimeVerified"] = False
        row["buildHistory"] = [{"batch": name, "status": entry["status"],
                                "audio": entry.get("audio"), "attempt": entry.get("performanceAttempt")}
                               for name, batch in history if (entry := batch.get(timeline))]
        results.append(row)
        print(f"{label}: {row['motion']['status']}, {row['audio']['status']}", flush=True)
    summary = {"stageCount": len(results), "motion": dict(Counter(row["motion"]["status"] for row in results)),
               "audio": dict(Counter(row["audio"]["status"] for row in results)),
               "sourceTimelineCount": len(native)}
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "playback-audit.json").write_text(json.dumps(
        {"summary": summary, "stages": results,
         "sourceTimelines": [{"id": key, "linkedStages": row["catalogStageIds"], "status": row["status"],
                              "actorSlots": active_cast(row.get("inspection", {}).get("directors", {})
                                                       .get("Actor", {}).get("tracks", [])),
                              "audioDirector": "Audio" in row.get("inspection", {}).get("directors", {})}
                             for key, row in native.items()]}, ensure_ascii=False, indent=2), encoding="utf-8")
    with (args.output / "playback-audit.csv").open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["曲名", "舞台", "源时间轴", "原生角色位", "动作检查", "音频检查", "实机验收"])
        for row in results:
            writer.writerow([row["musicTitle"], row["id"], row["timelineAssetKey"],
                             ", ".join(row["sourceActorSlots"]), row["motion"]["status"],
                             row["audio"]["status"], "待验证"])
    print(json.dumps(summary, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    main()
