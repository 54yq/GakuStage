"""Restore and audit ActorMotionDefine effects in installed native face packs."""

import argparse
from copy import deepcopy
from functools import cache
from hashlib import md5, sha256
import json
from pathlib import Path
import runpy

import UnityPy

from audit_native_lives import local_source, rows_from_catalog
from prepare_native_bundles import INVENTORY, PROJECT
from prepare_native_faces import motion


def cab(path):
    return path.replace("\\", "/").rsplit("/", 1)[-1].lower()


def catalog_entry(catalog_data, path_id):
    entry, = (value for _, value in catalog_data["m_Container"]
              if value["asset"] == {"m_FileID": 0, "m_PathID": path_id})
    return entry


def preloaded(catalog_data, entry):
    start = entry["preloadIndex"]
    return catalog_data["m_PreloadTable"][start:start + entry["preloadSize"]]


def effect_package_ready(owner, catalog_data, entry, effects):
    return all(effect["effect"] in preloaded(catalog_data, entry)
               and (not effect["effect"]["m_FileID"] or
                    cab(owner.externals[effect["effect"]["m_FileID"] - 1].path)
                    in catalog_data["m_Dependencies"])
               for effect in effects)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", required=True, type=Path)
    parser.add_argument("--cache", required=True, type=Path)
    parser.add_argument("--raw-cache", action="append", default=[], type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--restore", help="Native motion to restore. Omit for an audit only.")
    parser.add_argument("--restore-all", action="store_true", help="Restore every mismatched variant.")
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = rows_from_catalog()
    names = {row["name"]: key for key, row in rows.items()}
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    profiles = {}
    raw_caches = (*args.raw_cache, PROJECT / "build/native-live-batch/cdn-cache/raw",
                  PROJECT / "build/internal-library/cdn-cache/raw",
                  PROJECT.parents[2] / "Gakumas-Resource-Downloader/data/cache/raw")
    vocal_profiles = 0
    for path in sorted(args.assets.glob("*.performance.json")):
        profile = json.loads(path.read_text("utf-8-sig"))
        timeline = profile.get("timeline")
        vocal_profiles += "-vocal-" in path.name
        for row in profile.get("actorFaceVariants", []):
            profiles.setdefault(row["bundle"], {}).setdefault(row["asset"], set()).add(timeline)

    @cache
    def read_native(key):
        row = rows[key]
        located = local_source(key, row, args.cache, (), raw_caches)
        if not located:
            raise FileNotFoundError(row["name"])
        raw = located[1].read_bytes()
        if md5(raw).hexdigest() != row["md5"]:
            raise ValueError(f"Octo MD5 mismatch: {row['name']}")
        return raw

    @cache
    def load_native(key):
        data = unmask(read_native(key), rows[key]["name"])
        env = UnityPy.load(data)
        bundle, = env.files.values()
        files = {cab(name): file for name, file in bundle.files.items() if hasattr(file, "objects")}
        return data, env, files

    def effect_target(key, owner, effect):
        ref = effect["effect"]
        file_id, path_id = ref["m_FileID"], ref["m_PathID"]
        if file_id == 0:
            return key, cab(owner.name), path_id
        target_cab = cab(owner.externals[file_id - 1].path)
        target_key, = (child for child in rows[key]["children"] if target_cab in load_native(child)[2])
        return target_key, target_cab, path_id

    def closure(key, result):
        if key in result:
            return
        for child in rows[key]["children"]:
            closure(child, result)
        result[key] = load_native(key)

    args.output.mkdir(parents=True, exist_ok=True)
    report = []
    baselines = {}
    manifests = {}
    restored = False
    for bundle_name, variants in sorted(profiles.items()):
        selected = [asset for asset in variants if asset == "gakustage_face_" + args.restore] if args.restore else variants
        if not selected:
            continue
        bundle_path = args.assets / (bundle_name + ".bundle")
        original_bundle = bundle_path.read_bytes()
        env = UnityPy.load(original_bundle)
        catalog, = (item for item in env.objects if item.type.name == "AssetBundle")
        catalog_data = catalog.read_typetree()
        modified = {}
        for asset in sorted(selected):
            native_name = asset.removeprefix("gakustage_face_")
            obj = motion(env, asset)
            packed = obj.read_typetree()
            container = catalog_entry(catalog_data, obj.path_id)
            entry = {"asset": asset, "bundle": bundle_name, "timelines": sorted(t for t in variants[asset] if t),
                     "packedEffects": len(packed["effects"])}
            report.append(entry)
            try:
                key = names[native_name]
                entry["catalogDependencies"] = [rows[child]["name"] for child in rows[key]["children"]]
                native = motion(load_native(key)[1], native_name)
            except (KeyError, FileNotFoundError) as error:
                entry.update(status="source_unavailable", detail=str(error))
                if args.restore or args.restore_all:
                    raise
                continue
            native_data = native.read_typetree()
            effects = native_data["effects"]
            entry["nativeEffects"] = len(effects)
            entry["effects"] = []
            for effect in effects:
                ref = effect["effect"]
                file_id = ref["m_FileID"]
                entry["effects"].append({
                    "external": native.assets_file.externals[file_id - 1].path if file_id else None,
                    "pathID": ref["m_PathID"], "start": effect["startTime"], "duration": effect["duration"],
                })
            def signature(owner, items):
                return [(cab(owner.externals[e["effect"]["m_FileID"] - 1].path)
                         if e["effect"]["m_FileID"] else cab(owner.name),
                         e["effect"]["m_PathID"], e["startTime"], e["duration"]) for e in items]

            expected = signature(native.assets_file, effects)
            entry["effectsPreloaded"] = effect_package_ready(obj.assets_file, catalog_data, container, packed["effects"])
            entry["status"] = ("match" if expected == signature(obj.assets_file, packed["effects"])
                               and native_data["isLoopMotionEffect"] == packed["isLoopMotionEffect"]
                               and entry["effectsPreloaded"] else "different")
            if not args.restore and (not args.restore_all or entry["status"] == "match"):
                continue
            if not entry["timelines"]:
                raise ValueError(f"No timeline for {asset}")
            dependencies = {}
            restored_effects = []
            for original in effects:
                effect = deepcopy(original)
                ref = effect["effect"]
                if not ref["m_FileID"]:
                    raise ValueError(f"{asset}: local effect requires object graph copying")
                target_key, target_cab, path_id = effect_target(key, native.assets_file, effect)
                closure(target_key, dependencies)
                target = dependencies[target_key][2][target_cab].objects[path_id]
                external = native.assets_file.externals[ref["m_FileID"] - 1]
                external_names = [cab(item.path) for item in obj.assets_file.externals]
                if target_cab not in external_names:
                    obj.assets_file.externals.append(deepcopy(external))
                    external_names.append(target_cab)
                ref["m_FileID"] = external_names.index(target_cab) + 1
                restored_effects.append(effect)
                entry["effects"][len(restored_effects) - 1]["bundle"] = rows[target_key]["name"]
                entry["effects"][len(restored_effects) - 1]["type"] = target.type.name

            refs = [effect["effect"] for effect in restored_effects]
            obsolete = [item["effect"] for item in packed["effects"] if item["effect"] not in refs]
            packed.update(effects=restored_effects, isLoopMotionEffect=native_data["isLoopMotionEffect"])
            obj.save_typetree(packed)
            preload = [ref for ref in preloaded(catalog_data, container) if ref not in obsolete]
            preload.extend(ref for ref in refs if ref not in preload)
            container.update(preloadIndex=len(catalog_data["m_PreloadTable"]), preloadSize=len(preload))
            catalog_data["m_PreloadTable"].extend(preload)
            catalog_deps = [name for name in catalog_data["m_Dependencies"]
                            if name != "shader" and not name.startswith("mef_")]
            catalog_deps.extend(cab(external.path) for external in obj.assets_file.externals)
            catalog_data["m_Dependencies"] = list(dict.fromkeys(catalog_deps))
            modified[asset] = (packed, expected)
            filenames = []
            for dependency, (data, _, _) in dependencies.items():
                filename = rows[dependency]["name"] + ".bundle"
                filenames.append(filename)
                existing = args.assets / filename
                if existing.is_file():
                    if existing.read_bytes() not in (data, read_native(dependency)):
                        raise ValueError(f"Existing dependency differs: {filename}")
                else:
                    baselines[filename] = None
                    (args.output / filename).write_bytes(data)
            for timeline in entry["timelines"]:
                manifest = args.assets / (timeline + ".deps")
                if manifest not in manifests:
                    original = manifest.read_bytes()
                    baselines[manifest.name] = sha256(original).hexdigest()
                    manifests[manifest] = original.decode("utf-8-sig").splitlines()
                lines = manifests[manifest]
                for filename in filenames:
                    index = lines.index(bundle_path.name)
                    if filename in lines[:index]:
                        continue
                    if filename in lines:
                        lines.remove(filename)
                    lines.insert(index, filename)
            entry.update(status="restored", dependencies=filenames,
                         activeAt59_22279=sum(e["startTime"] <= 59.22279 < e["startTime"] + e["duration"]
                                              for e in restored_effects))
            restored = True
        if modified:
            catalog.save_typetree(catalog_data)
            baselines[bundle_path.name] = sha256(original_bundle).hexdigest()
            out = args.output / bundle_path.name
            bundle, = env.files.values()
            out.write_bytes(bundle.save(packer="lz4"))
            reloaded = UnityPy.load(str(out))
            rebuilt_catalog, = (item.read_typetree() for item in reloaded.objects if item.type.name == "AssetBundle")
            for asset, (packed, expected) in modified.items():
                rebuilt = motion(reloaded, asset)
                assert rebuilt.read_typetree() == packed
                assert signature(rebuilt.assets_file, packed["effects"]) == expected
                assert effect_package_ready(rebuilt.assets_file, rebuilt_catalog,
                                            catalog_entry(rebuilt_catalog, rebuilt.path_id), packed["effects"])
    for manifest, lines in manifests.items():
        payload = ("\n".join(lines) + "\n").encode()
        if baselines[manifest.name] == sha256(payload).hexdigest():
            del baselines[manifest.name]
        else:
            (args.output / manifest.name).write_bytes(payload)
    if args.restore and not restored:
        raise ValueError(f"No face variant found for {args.restore}")
    (args.output / "effect-audit.json").write_text(json.dumps(
        {"vocalProfiles": vocal_profiles, "variants": report, "baselineSHA256": baselines},
        indent=2, ensure_ascii=False) + "\n", "utf-8")


if __name__ == "__main__":
    main()
