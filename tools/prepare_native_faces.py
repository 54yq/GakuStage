
"""Pack selectable native facial animation over an unchanged common Live motion."""
import argparse
from copy import copy
from hashlib import md5, sha256
import json
from pathlib import Path
import re
import runpy
import zlib

import UnityPy

from audit_native_lives import local_source, rows_from_catalog
from prepare_native_bundles import INVENTORY, PROJECT
from prepare_roar_timeline import streamed_keys
from native_stage_import import referenced_tracks


def motion(env, name):
    return next(obj for obj in env.objects if obj.type.name == "MonoBehaviour"
                and obj.parse_monobehaviour_head().m_Script.read().m_ClassName == "ActorMotionDefine"
                and obj.parse_monobehaviour_head().m_Name == name)



FACE_MODEL_TYPE = "VL.FaceSystem.VLActorFaceModel"
_FACE_PROPERTIES = {
    zlib.crc32(name.encode()): name
    for index in range(512)
    for name in [f"blendShapeWeights.w{index // 16}.w{index % 16}"]
}


def normalize_face_bindings(face, clip, owner):
    """Recover stale mesh declarations only when the actual clip proves the mapping."""
    bindings = face["bindings"]
    if any(row["path"] == "Root_Face" and row["type"] == FACE_MODEL_TYPE for row in bindings):
        return face
    legacy_paths = {"Root_Face/Geo_Brow", "Root_Face/Geo_Eye", "Root_Face/Geo_Iris", "Root_Face/Geo_Mouth"}
    legacy = [row for row in bindings if row["path"] in legacy_paths
              and row["type"] == "UnityEngine.SkinnedMeshRenderer"]
    root = zlib.crc32(b"Root_Face")
    native = [row for row in clip["m_ClipBindingConstant"]["genericBindings"] if row["path"] == root]
    if not legacy or not native or len(native) != sum(len(row["properties"]) for row in legacy):
        raise ValueError("No verifiable Root_Face binding declaration")
    properties = []
    for row in native:
        ref = row["script"]
        script = owner.objects.get(ref["m_PathID"]) if not ref["m_FileID"] else None
        if (row["typeID"] != 114 or row["customType"] or row["isPPtrCurve"] or row["isIntCurve"]
                or not script or script.type.name != "MonoScript"):
            raise ValueError("Root_Face curve is not a native face-model weight")
        declaration = script.read()
        name = _FACE_PROPERTIES.get(row["attribute"])
        if f"{declaration.m_Namespace}.{declaration.m_ClassName}" != FACE_MODEL_TYPE or not name:
            raise ValueError("Unknown native Root_Face weight")
        properties.append(name)
    if len(set(properties)) != len(properties):
        raise ValueError("Duplicate native Root_Face weights")
    canonical = dict(name="Root_Face", path="Root_Face", type=FACE_MODEL_TYPE, properties=sorted(properties))
    return dict(face, bindings=[row for row in bindings if row not in legacy] + [canonical])


def face_weights(face, clip):
    group, = (binding for binding in face["bindings"] if binding["path"] == "Root_Face"
              and binding["type"] == "VL.FaceSystem.VLActorFaceModel")
    attributes = {}
    for name in group["properties"]:
        match = re.fullmatch(r"blendShapeWeights\.w(\d+)\.w(\d+)", name)
        if not match or int(match[2]) >= 16:
            raise ValueError(f"Unknown face weight property: {name}")
        attributes[zlib.crc32(name.encode())] = int(match[1]) * 16 + int(match[2])
    paths = clip["m_ClipBindingConstant"]["genericBindings"]
    values = streamed_keys(clip)
    if len(paths) != len(values):
        raise ValueError("Face clip contains non-scalar bindings")
    root = zlib.crc32(b"Root_Face")
    curves = []
    for binding, keys in zip(paths, values):
        if binding["path"] != root:
            continue
        attr = binding["attribute"]
        if attr not in attributes or binding["typeID"] != 114 or binding["customType"] or not keys:
            raise ValueError("Face clip has an unknown Root_Face binding")
        if keys[0][0] != 0 or any(a[0] >= b[0] for a, b in zip(keys, keys[1:])):
            raise ValueError("Face clip has invalid native key times")
        curves.append([attributes[attr], keys])
    if len(curves) != len(attributes) or len({index for index, _ in curves}) != len(curves):
        raise ValueError("Face clip mapping is incomplete")
    return sorted(curves)


def verify_stage_clock(timeline, track):
    env = UnityPy.load(timeline if isinstance(timeline, bytes) else str(timeline))
    director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Actor")
    asset = director.m_PlayableAsset.deref()
    data, = (entry.read_typetree() for entry in referenced_tracks(asset, asset.read_typetree()["m_Tracks"])
             if entry.read().m_Name == track)
    clip, = data["m_Clips"]
    if (clip["m_Start"], clip["m_ClipIn"], clip["m_TimeScale"]) != (0, 0, 1):
        raise ValueError(f"{track} requires native time remapping")

def make_pack(common, output, rows, slot, cache, audit, donor_paths=None, bundle_suffix=""):
    name = common.stem
    if donor_paths is None:
        match = re.fullmatch(r"mot_live_chr_cmmn_(.+)_(\d{2})_in", name)
        if not match:
            raise ValueError(f"Expected a common motion: {name}")
        live, part = match.groups()
        compatible = re.compile(rf"mot_live_chr_([a-z]{{4}})_{re.escape(live)}_{part}_in")
    env = UnityPy.load(common.read_bytes())
    template = motion(env, name)
    source = template.read_typetree()
    serialized = template.assets_file
    clip_template = serialized.objects[source["baseAnimation"]["clip"]["m_PathID"]]
    common_duration = clip_template.read_typetree()["m_MuscleClip"]["m_StopTime"]
    catalog_obj, = (o for o in env.objects if o.type.name == "AssetBundle")
    catalog = catalog_obj.read_typetree()
    bundle, = env.files.values()
    if len(bundle.files) != 1:
        raise ValueError("Common motion must use one serialized file")

    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    variants = []
    asset_names = {}
    native_faces = {}
    bundle_name = "gakustage_face_" + name + bundle_suffix
    next_id = 1

    def clone(obj, data):
        nonlocal next_id
        while next_id in serialized.objects:
            next_id += 1
        instance = copy(obj)
        instance.path_id = next_id
        instance.save_typetree(data)
        serialized.objects[next_id] = instance
        return {"m_FileID": 0, "m_PathID": next_id}

    def local_donors():
        for character, path in sorted(donor_paths.items()):
            yield character, path.stem, UnityPy.load(path.read_bytes())

    def catalog_donors():
        for key, row in sorted(rows.items(), key=lambda item: item[1]["name"]):
            donor_name = row["name"]
            match = compatible.fullmatch(donor_name)
            if not match or match[1] == "cmmn":
                continue
            character = match[1]
            cached = local_source(key, row, cache, (), (PROJECT / "build/native-live-batch/cdn-cache/raw",))
            if not cached:
                audit[character] = "not_cached"
                continue
            raw = cached[1].read_bytes()
            if md5(raw).hexdigest() != row["md5"]:
                raise ValueError(f"Native asset hash differs: {donor_name}")
            yield character, donor_name, UnityPy.load(unmask(raw, donor_name))

    for character, donor_name, donor_env in (catalog_donors() if donor_paths is None else local_donors()):
        donor = motion(donor_env, donor_name)
        face = donor.read_typetree()["faceAnimation"]
        reference = face["clip"]
        if (not reference["m_PathID"] or reference["m_FileID"] or face["mask"]["m_PathID"]
                or face["customClip"]["m_PathID"]):
            audit[character] = "no_self_contained_face_clip"
            continue
        native_clip = donor.assets_file.objects[reference["m_PathID"]].read_typetree()
        if not face["bindings"] or native_clip["m_PPtrCurves"] or native_clip["m_Events"]:
            audit[character] = "unsupported_face_dependencies"
            continue
        paths = native_clip["m_ClipBindingConstant"]
        if paths["pptrCurveMapping"] or abs(native_clip["m_MuscleClip"]["m_StopTime"] -
                                             common_duration) > 0.1:
            audit[character] = "unsupported_face_duration_or_references"
            continue
        try:
            source_face = face
            face = normalize_face_bindings(face, native_clip, donor.assets_file)
            weights = face_weights(face, native_clip)
            recovered = face is not source_face
        except (AssertionError, ValueError) as error:
            audit[character] = f"unsupported_face_weights: {error}"
            continue
        asset_name = "gakustage_face_" + donor_name
        native_faces[asset_name] = (face, native_clip)
        face = dict(face, clip=clone(clip_template, native_clip))
        combined = dict(source, m_Name=asset_name, faceAnimation=face)
        asset = clone(template, combined)
        catalog["m_PreloadTable"].extend((face["clip"], asset))
        asset_names[asset_name] = asset
        variants.append(dict(slot=slot, character=character, authoredMotion=name, bundle=bundle_name,
                             asset=asset_name, weights=weights))
        audit[character] = {"status": "packed", "faceBindings": len(paths["genericBindings"]),
                            "recoveredDeclaration": recovered}
    if not variants:
        return []
    old_cab, = bundle.files
    bundle.files["CAB-" + sha256(bundle_name.encode()).hexdigest()[:32]] = bundle.files.pop(old_cab)
    catalog["m_Name"] = catalog["m_AssetBundleName"] = bundle_name
    catalog["m_Container"] = [(name, {"preloadIndex": 0, "preloadSize": len(catalog["m_PreloadTable"]), "asset": asset})
                              for name, asset in sorted(asset_names.items())]
    catalog_obj.save_typetree(catalog)
    output.mkdir(parents=True, exist_ok=True)
    path = output / (bundle_name + ".bundle")
    path.write_bytes(bundle.save(packer="lz4"))
    check = UnityPy.load(str(path))
    for row in variants:
        obj = motion(check, row["asset"])
        rebuilt = obj.read_typetree()
        face, clip = native_faces[row["asset"]]
        assert all(rebuilt[key] == value for key, value in source.items() if key not in {"m_Name", "faceAnimation"})
        assert all(rebuilt["faceAnimation"][key] == value for key, value in face.items() if key != "clip")
        copied = obj.assets_file.objects[rebuilt["faceAnimation"]["clip"]["m_PathID"]].read_typetree()
        assert copied == clip
    return variants


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--common", type=Path, required=True)
    parser.add_argument("--profile", type=Path, required=True)
    parser.add_argument("--deps", type=Path, required=True)
    parser.add_argument("--timeline", type=Path, required=True)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--slot", type=int, choices=(0, 1, 2), default=0)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    profile = json.loads(args.profile.read_text("utf-8-sig"))
    if len(profile["actorTracks"]) <= args.slot:
        raise ValueError("The stage does not contain the requested actor slot")
    verify_stage_clock(args.timeline, profile["actorTracks"][args.slot])
    audit = {}
    variants = make_pack(args.common, args.output, rows_from_catalog(), args.slot, args.cache, audit)
    if not variants:
        raise ValueError(f"No compatible cached face clips: {audit}")
    profile["actorFaceVariants"] = [row for row in profile.get("actorFaceVariants", []) if row["slot"] != args.slot] + variants
    profile["actorMotionVariants"] = [row for row in profile.get("actorMotionVariants", [])
                                      if row["slot"] != args.slot or row["authoredMotion"] != args.common.stem]
    deps = args.deps.read_text("utf-8-sig").splitlines() + [variants[0]["bundle"] + ".bundle"]
    (args.output / args.profile.name).write_text(json.dumps(profile, indent=2, ensure_ascii=False) + "\n", "utf-8")
    (args.output / args.deps.name).write_text("\n".join(dict.fromkeys(deps)) + "\n", "utf-8")
    (args.output.parent / (args.profile.stem + ".face-audit.json")).write_text(json.dumps(audit, indent=2), "utf-8")
    print(audit)


if __name__ == "__main__":
    main()

