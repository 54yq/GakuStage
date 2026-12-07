"""Identify soundtrack dependencies used only by disabled photography directors."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct

import UnityPy

from native_stage_import import track_inventory


def cab_name(path):
    return path.replace("\\", "/").rsplit("/", 1)[-1].lower()


def audit(assets, root, music, destination=None):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    timeline = assets / root
    raw = timeline.read_bytes()
    environment = UnityPy.load(raw)
    audio = [obj.read() for obj in environment.objects if obj.type.name == "PlayableDirector"
             and obj.read().m_GameObject.read().m_Name == "Audio"]
    if not audio or any(director.m_Enabled for director in audio):
        raise ValueError(f"{root} does not have an entirely disabled native Audio director")
    allowed = {(cab_name(director.m_PlayableAsset.deref().assets_file.name), clip["pathId"])
               for director in audio for track in track_inventory(director) for clip in track["clips"]}
    files = defaultdict(list)
    for obj in environment.objects:
        files[cab_name(obj.assets_file.name)].append(obj)
    blocked = {}
    modified = {}
    for name in music:
        sources = defaultdict(set)
        for obj in UnityPy.load(str(assets / name)).objects:
            if obj.type.name == "AudioClip":
                sources[cab_name(obj.assets_file.name)].add(obj.path_id)
            elif obj.type.name != "AssetBundle":
                raise ValueError(f"{name} contains non-audio asset type {obj.type.name}")
        if not sources:
            raise ValueError(f"{name} has no AudioClip")
        references = []
        for cab, objects in files.items():
            for index, external in enumerate(objects[0].assets_file.externals, 1):
                ids = sources.get(cab_name(external.path), ())
                signatures = [struct.pack(objects[0].assets_file.header.endian + "iq", index, path_id)
                              for path_id in ids]
                if not signatures:
                    continue
                for obj in objects:
                    key = (cab, obj.path_id)
                    data = obj.data if obj.data is not None else obj.get_raw_data()
                    def matches(pointer):
                        return pointer["m_FileID"] == index and pointer["m_PathID"] in ids
                    if obj.type.name == "PreloadData":
                        value = modified.get(key) or obj.read_typetree()
                        kept_assets = [ptr for ptr in value["m_Assets"] if not matches(ptr)]
                        kept_cabs = [dep for dep in value["m_Dependencies"] if cab_name(dep) not in sources]
                        if kept_assets != value["m_Assets"] or kept_cabs != value["m_Dependencies"]:
                            value["m_Assets"], value["m_Dependencies"] = kept_assets, kept_cabs
                            obj.save_typetree(value)
                            modified[key] = value
                    elif key in allowed and any(signature in data for signature in signatures):
                        value = modified.get(key) or obj.read_typetree()
                        if matches(value.get("m_Clip", {"m_FileID": 0, "m_PathID": 0})):
                            value["m_Clip"] = {"m_FileID": 0, "m_PathID": 0}
                            obj.save_typetree(value)
                            modified[key] = value
                    updated = obj.data if obj.data is not None else data
                    if any(signature in updated for signature in signatures):
                        references.append({"type": obj.type.name, "pathId": obj.path_id})
        if references:
            blocked[name] = references
    if destination is not None:
        if blocked:
            raise ValueError(f"{root} still uses soundtrack bundles: {blocked}")
        bundle, = environment.files.values()
        result = bundle.save(packer="lz4")
        reopened = UnityPy.load(result)
        expected = {(cab_name(obj.assets_file.name), obj.path_id): obj for obj in environment.objects}
        for obj in reopened.objects:
            key = (cab_name(obj.assets_file.name), obj.path_id)
            original = expected.pop(key)
            if obj.get_raw_data() != (original.data if original.data is not None else original.get_raw_data()):
                raise ValueError(f"{root} object {key} changed unexpectedly during serialization")
        if expected:
            raise ValueError(f"{root} lost serialized objects")
        destination.write_bytes(result)
    return {"sha256": hashlib.sha256(raw).hexdigest(), "modifiedObjects": len(modified),
            "unused": sorted(set(music) - blocked.keys()), "blocked": blocked}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    results = {}
    for deps in sorted(args.assets.glob("*stage-performance.bundle.deps")):
        music = [name for name in deps.read_text(encoding="utf-8-sig").splitlines()
                 if name.startswith("sud_music_live_")]
        if not music:
            continue
        root = deps.name.removesuffix(".deps")
        results[root] = audit(args.assets, root, music)
        print(root, results[root]["blocked"], flush=True)
    args.report.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
