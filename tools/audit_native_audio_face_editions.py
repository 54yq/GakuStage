"""Audit every native vocal edition and stage compatible full-Live choices from local assets."""
import argparse
import audioop
from collections import Counter, defaultdict
from hashlib import md5
import json
from pathlib import Path
import re
import runpy
import tempfile
import wave

import UnityPy

from audit_native_lives import local_source, rows_from_catalog
from native_live_audio import export_bgm
from native_stage_import import track_inventory
from prepare_native_bundles import WORKSPACE
from prepare_native_faces import make_pack, motion, verify_stage_clock
from prepare_native_vocal_versions import NAMES

AUDIO = re.compile(r"sud_music_live_([a-z0-9]+-\d+)-([a-z0-9]+)_(true|normal)-(\d+)")
FACE = re.compile(r"mot_live_chr_([a-z0-9]+)_(.+)_00_in")


def read(path):
    return json.loads(path.read_text("utf-8-sig"))


def save(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", "utf-8")


def playable_pcm(path, duration):
    if not path.is_file():
        return False
    with wave.open(str(path)) as audio:
        width = audio.getsampwidth()
        length = audio.getnframes()
        if (audio.getnchannels() != 2 or width != 2 or length * 4 > 128 * 1024 * 1024
                or abs(length / audio.getframerate() - duration) > .25):
            return False
        consumed = peak = 0
        while block := audio.readframes(8192):
            consumed += len(block)
            peak = max(peak, audioop.max(block, width))
        return consumed == length * 4 and peak > 0


def asset_key(owner, file_id, path_id):
    cab = owner.externals[file_id - 1].path.replace("\\", "/").rsplit("/", 1)[-1] if file_id else owner.name
    return cab.lower(), path_id


def flattened(tracks):
    for track in tracks:
        if not track["muted"]:
            yield track
            yield from flattened(track["children"])


def native_references(data):
    bindings = {}
    for obj in UnityPy.load(data).objects:
        if obj.type.name != "PlayableDirector":
            continue
        director = obj.read()
        name = director.m_GameObject.read().m_Name
        if name not in ("Audio", "Actor"):
            continue
        serialized = director.m_PlayableAsset.deref().assets_file
        overrides = dict(director.m_ExposedReferences.m_References)
        values = bindings.setdefault(name, [])
        for track in flattened(track_inventory(director)):
            for clip in track["clips"]:
                owner = serialized
                if name == "Audio" and track["name"] == "BGM" and clip["type"] == "AudioPlayableAsset":
                    ref = serialized.objects[clip["pathId"]].read_typetree()["m_Clip"]
                elif name == "Actor" and track["name"].startswith("Actor_") and "motion" in clip:
                    exposed = clip["exposedMotion"]
                    override = overrides.get(exposed["exposedName"])
                    ref = clip["motion"]
                    if override and override.m_PathID:
                        owner = override.assetsfile
                        ref = {"m_FileID": override.m_FileID, "m_PathID": override.m_PathID}
                    elif not ref["m_PathID"]:
                        ref = exposed["defaultValue"]
                else:
                    continue
                if ref["m_PathID"]:
                    values.append({"track": track["name"],
                                   "key": asset_key(owner, ref["m_FileID"], ref["m_PathID"]),
                                   **{key: clip[key] for key in ("start", "duration", "clipIn", "timeScale")}})
    return bindings


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--plugins", type=Path, required=True)
    cli.add_argument("--audit", type=Path, required=True)
    cli.add_argument("--cache", type=Path, required=True)
    cli.add_argument("--raw-cache", type=Path, action="append", default=[])
    cli.add_argument("--output", type=Path, required=True)
    cli.add_argument("--prepare", action="store_true")
    args = cli.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    inventory = read(args.audit)
    timeline_rows = {row["id"]: row for row in inventory["timelines"]}
    assets = args.plugins / "GakuStage.Assets"
    rows = rows_from_catalog()
    by_name = {row["name"]: key for key, row in rows.items()}
    source_cache = {}
    groups, faces, direct = defaultdict(list), defaultdict(dict), defaultdict(list)
    objects_by_resource = {}
    unmask = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"

    def source(name):
        if name not in source_cache:
            key = by_name[name]
            source_cache[name] = local_source(key, rows[key], args.cache, (), args.raw_cache)
        return source_cache[name]

    def decode(name):
        _, path = source(name)
        raw = path.read_bytes()
        if md5(raw).hexdigest() != rows[by_name[name]]["md5"]:
            raise ValueError(f"Catalog MD5 mismatch for {name}")
        return unmask(raw, name)

    def lookup(name, type_name):
        if name not in objects_by_resource:
            if not source(name):
                objects_by_resource[name] = {}
            else:
                raw_objects = UnityPy.load(decode(name)).objects
                objects = {}
                if type_name == "AudioClip":
                    objects = {(obj.assets_file.name.lower(), obj.path_id): {} for obj in raw_objects
                               if obj.type.name == type_name}
                else:
                    for obj in raw_objects:
                        if obj.type.name != "MonoBehaviour":
                            continue
                        header = obj.parse_monobehaviour_head()
                        if header.m_Name != name or header.m_Script.read().m_ClassName != "ActorMotionDefine":
                            continue
                        face = obj.read_typetree()["faceAnimation"]
                        objects[(obj.assets_file.name.lower(), obj.path_id)] = {
                            "faceClipPathId": face["clip"]["m_PathID"],
                            "faceBindingGroups": len(face["bindings"])}
                objects_by_resource[name] = objects
        return objects_by_resource[name]

    for row in rows.values():
        name = row["name"]
        if match := AUDIO.fullmatch(name):
            song, singer, kind, take = match.groups()
            groups[song].append(dict(resource=name, singer=singer, kind=kind, take=take,
                                     cached=source(name) is not None))
        if match := FACE.fullmatch(name):
            character, song = match.groups()
            faces[song][character] = name
        if name.startswith("tln_live_"):
            children = [rows[key]["name"] for key in row["children"] if key in rows]
            motions = sorted(child for child in children if child.startswith(("mot_live_chr_", "mog_live_chr_")))
            sounds = [child for child in children if AUDIO.fullmatch(child)]
            if not sounds:
                continue
            native = timeline_rows.get(name, {})
            native_audio = native.get("inspection", {}).get("directors", {}).get("Audio", {})
            try:
                bindings = native_references(decode(name)) if source(name) else {}
                actors = [{**ref, "resource": motion, **lookup(motion, "ActorMotionDefine")[ref["key"]]}
                          for ref in bindings.get("Actor", []) for motion in motions
                          if ref["key"] in lookup(motion, "ActorMotionDefine")]
                for sound in sounds:
                    verified = [ref for ref in bindings.get("Audio", []) if ref["key"] in lookup(sound, "AudioClip")]
                    direct[sound].append(dict(timeline=name, actorResources=motions, stages=native.get("sourceStageHints", []),
                                              windows=native_audio.get("windows", []), bgmBindings=verified, actorBindings=actors))
            except (OSError, LookupError, TypeError, ValueError) as error:
                for sound in sounds:
                    direct[sound].append(dict(timeline=name, actorResources=motions, error=str(error)))
    for versions in groups.values():
        for row in versions:
            row["nativeTimelineDependencies"] = direct[row["resource"]]

    installed_catalog_path = args.plugins / "GakuStage.UI/native_performance_versions.json"
    catalog = read(installed_catalog_path) if installed_catalog_path.is_file() else {}
    overlays = args.output / "GakuStage.Assets"
    overlays.mkdir()
    stage_labels = {entry["id"]: entry for entry in inventory["stages"]}
    reports = {}
    for timeline, native in timeline_rows.items():
        song = timeline.removeprefix("tln_live_")
        variants = groups.get(song, [])
        if len(variants) < 2:
            continue
        full = [row for row in variants if row["kind"] == "true" and row["take"] == "001"]
        if len(full) < 2:
            continue
        for stage in native["catalogStageIds"]:
            base_path = assets / (stage + ".performance.json")
            if not base_path.is_file():
                continue
            base = read(base_path)
            if base.get("sourceTimeline", timeline) != timeline or base.get("timeline") != timeline + "-stage-performance.bundle":
                continue
            base_actor = faces[song].get("cmmn")
            children = rows[by_name[timeline]]["children"]
            source_motions = {rows[key]["name"] for key in children if key in rows}
            native_cast = base.get("actorTracks", [])
            common_cast = {name for name in source_motions
                           if name.startswith(("mot_live_chr_", "mog_live_chr_"))}
            windows = native["inspection"]["directors"].get("Audio", {}).get("windows", [])
            if not (native_cast and common_cast and all("_chr_cmmn_" in name for name in common_cast)
                    and len(windows) == 1 and (windows[0]["start"], windows[0]["clipIn"], windows[0]["timeScale"]) == (0, 0, 1)):
                continue
            single_common = base_actor in source_motions and native_cast == ["Actor_00"]
            existing = {item["id"]: item for item in catalog.get(stage, [])}
            body = dict(base)
            current_faces = list(base.get("actorFaceVariants", []))
            report = reports[stage] = {"timeline": timeline, "title": stage_labels[stage].get("musicTitle"),
                                       "facePreparation": {}, "editions": []}
            options = [{"id": "", "label": "当前舞台默认音源"}]
            shared_face = not single_common
            with tempfile.TemporaryDirectory(dir=args.output) as directory:
                scratch = Path(directory)
                if single_common and source(base_actor):
                    common = scratch / (base_actor + ".bundle")
                    raw = decode(base_actor)
                    face_data = motion(UnityPy.load(raw), base_actor).read_typetree()["faceAnimation"]
                    shared_face = bool(face_data["clip"]["m_PathID"] and face_data["bindings"])
                    if args.prepare:
                        common.write_bytes(raw)
                if args.prepare:
                    donor_paths = {}
                    available = {entry["character"] for entry in current_faces if entry["slot"] == 0}
                    for singer, resource in faces[song].items():
                        if singer != "cmmn" and singer not in available and source(resource):
                            path = scratch / (resource + ".bundle")
                            path.write_bytes(decode(resource))
                            donor_paths[singer] = path
                    if donor_paths and single_common and source(base_actor):
                        verify_stage_clock(assets / base["timeline"], "Actor_00")
                        packed = make_pack(common, overlays, rows, 0, args.cache, report["facePreparation"],
                                           donor_paths, bundle_suffix="_vocal")
                        if packed:
                            current_faces += packed
                            deps = (assets / (base["timeline"] + ".deps")).read_text("utf-8-sig").splitlines()
                            deps.append(packed[0]["bundle"] + ".bundle")
                            (overlays / (base["timeline"] + ".deps")).write_text("\n".join(dict.fromkeys(deps)) + "\n", "utf-8")
                    timeline_file = scratch / (timeline + ".bundle")
                    if source(timeline):
                        timeline_file.write_bytes(decode(timeline))
                        save(scratch / "prepared-files.json", [{"id": timeline, "path": str(timeline_file)}])
                body["actorFaceVariants"] = current_faces
                choices = {item["character"] for item in current_faces if item["slot"] == 0}
                original_resources = [row["resource"] for row in full
                                      if any(ref["timeline"] == timeline and ref.get("bgmBindings")
                                             for ref in row["nativeTimelineDependencies"])]
                default_edition = base.get("performanceVersion")
                for row in sorted(full, key=lambda row: row["singer"]):
                    singer, resource = row["singer"], row["resource"]
                    edition = "vocal-" + singer
                    status = dict(resource=resource, id=edition)
                    report["editions"].append(status)
                    face = singer if singer in choices else "none" if shared_face and singer not in faces[song] else None
                    status["face"] = face
                    variant_path = assets / (stage + "-" + edition + ".performance.json")
                    previous = read(variant_path) if variant_path.is_file() else None
                    audio = previous.get("audio", "") if previous else ""
                    try:
                        duration = base["durationSeconds"]
                        if previous and audio and playable_pcm(assets / audio, duration):
                            status["audio"] = "existing"
                        elif (original_resources == [resource] and not base.get("performanceVersion")
                              and base.get("audio") and playable_pcm(assets / base["audio"], duration)):
                            audio = base["audio"]
                            status["audio"] = "original"
                        elif not row["cached"] or not source(timeline):
                            status["audio"] = "source_not_cached"
                            continue
                        elif args.prepare and face is not None:
                            audio = timeline + "-" + edition + ".wav"
                            temp_audio = scratch / audio
                            status["nativeBgm"] = export_bgm(scratch, timeline, temp_audio, duration,
                                                             vocal={"id": resource, "data": decode(resource)})
                            if not playable_pcm(temp_audio, duration):
                                raise ValueError("Invalid decoded PCM")
                            temp_audio.replace(overlays / audio)
                            status["audio"] = "prepared"
                        else:
                            status["audio"] = "cached"
                            continue
                        if face is None:
                            status["pair"] = "character_face_unavailable"
                            if status["audio"] == "original":
                                options[0]["label"] = NAMES.get(singer, singer) + "（默认音源）"
                            if edition in existing:
                                options.append(existing[edition])
                            continue
                        status["pair"] = "authored_shared_face" if face == "none" else "character_face"
                        options.append({"id": edition, "label": NAMES.get(singer, singer) + " 演唱"})
                        face_choices = [face] + ["none"] * (len(native_cast) - 1)
                        if (edition == default_edition or
                                (not default_edition and status["audio"] == "original")):
                            body["vocalFaceChoices"] = face_choices
                            body["vocalResource"] = resource
                        if args.prepare:
                            variant = {**body, "audio": audio, "performanceVersion": edition,
                                       "vocalFaceChoices": face_choices, "vocalResource": resource}
                            save(overlays / variant_path.name, variant)
                    except (OSError, EOFError, LookupError, ValueError, RuntimeError, wave.Error) as error:
                        status["error"] = str(error)
                        if edition in existing:
                            options.append(existing[edition])
                offered = {option["id"] for option in options}
                options.extend(item for code, item in existing.items() if code not in offered)
                if args.prepare:
                    if len(options) > 1:
                        catalog[stage] = options
                    if body != base:
                        save(overlays / base_path.name, body)
            print(timeline, len(full), "vocal sources", len(options) - 1, "menu editions", flush=True)
    summary = {
        "songs": len(groups),
        "multiSourceSongs": sum(len(rows) > 1 for rows in groups.values()),
        "audioResources": sum(map(len, groups.values())),
        "cachedAudioResources": sum(row["cached"] for versions in groups.values() for row in versions),
        "resourceKinds": dict(Counter(row["kind"] for versions in groups.values() for row in versions)),
        "nativeTimelinesAudited": len(timeline_rows),
        "fullLiveStageProfiles": len(reports),
        "exportedPairs": sum(row["pair"] in {"character_face", "authored_shared_face"} and args.prepare
                             for report in reports.values() for row in report["editions"] if "pair" in row),
    }
    save(args.output / "native-audio-face-audit.json", dict(summary=summary, songs=groups, stages=reports))
    if args.prepare:
        save(args.output / "native_performance_versions.json", catalog)
    print(summary, flush=True)


if __name__ == "__main__":
    main()
