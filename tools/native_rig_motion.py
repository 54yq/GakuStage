"""Build alternate ActorMotionDefines that leave model-specific secondary bones to the target rig."""
from copy import copy
from hashlib import sha256
from pathlib import Path
import re
import zlib

import UnityPy

VARIANT_PREFIX = "gakustage_model_rig_"
GARMENT_BONE = re.compile(r"jacket|coat|skirt|sleeve|frill|furisode|poncho|cloth|cape", re.I)


def model_rig_bundle_name(source_name):
    return "gakustage_rig_" + source_name


def is_secondary_binding(binding):
    path = binding["path"]
    # The native rig uses _I, _E and _O transforms as inputs and driver
    # references. Only remove animation writes to explicitly simulated bones.
    if binding["type"] != "UnityEngine.Transform" or not path.rsplit("/", 1)[-1].endswith("_S"):
        return False
    return "/Head_Hair/" in path or (
        path.startswith("Root_Body/Reference/") and GARMENT_BONE.search(binding["name"]) is not None
    )


def path_hash(path):
    return zlib.crc32(path.encode("utf-8"))


def stage_model_rig_motion(source, output):
    return stage_filtered_motion(source, output, "model_rig", is_secondary_binding)


def stage_tongue_free_motion(source, output):
    def is_tongue_binding(binding):
        return (binding["type"] == "UnityEngine.Transform"
                and "/Head_Face/Tongue1" in binding["path"]
                and binding["name"] in {"Tongue1", "Tongue2", "Tongue3", "Tongue4"})

    return stage_filtered_motion(source, output, "no_tongue", is_tongue_binding)


def stage_filtered_motion(source, output, variant_kind, remove_binding):
    env = UnityPy.load(str(source))
    bundle = next(iter(env.files.values()))
    catalog_obj, = [o for o in env.objects if o.type.name == "AssetBundle"]
    catalog = catalog_obj.read_typetree()
    serialized = catalog_obj.assets_file
    if len(bundle.files) != 1 or serialized.externals or catalog["m_Dependencies"]:
        raise ValueError(f"Expected one self-contained motion archive in {source}")
    original_cab = next(iter(bundle.files))
    asset_prefix = VARIANT_PREFIX if variant_kind == "model_rig" else "gakustage_no_tongue_"
    cab_namespace = "GakuStage model rig v1:" if variant_kind == "model_rig" else "GakuStage no tongue v1:"
    digest = sha256((cab_namespace + original_cab).encode()).hexdigest()[:32]
    bundle.files["CAB-" + digest] = bundle.files.pop(original_cab)
    catalog["m_Name"] = catalog["m_AssetBundleName"] = (
        model_rig_bundle_name(catalog["m_Name"]) if variant_kind == "model_rig"
        else asset_prefix + catalog["m_Name"])
    catalog["m_Container"].clear()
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

    variants = set()
    for obj in list(serialized.objects.values()):
        if obj.type.name != "MonoBehaviour":
            continue
        if obj.parse_monobehaviour_head().m_Script.read().m_ClassName != "ActorMotionDefine":
            continue
        definition = obj.read_typetree()
        base = definition["baseAnimation"]
        filtered = [b for b in base["bindings"] if not remove_binding(b)]
        removed = {b["path"] for b in base["bindings"] if remove_binding(b)}
        if variant_kind == "no_tongue" and not removed:
            continue
        variant = asset_prefix + definition["m_Name"].lower()
        if variant in variants or base["clip"]["m_FileID"] or base["customClip"]["m_PathID"]:
            raise ValueError(f"Unsupported model-rig motion {variant}")
        variants.add(variant)
        original_clip = serialized.objects[base["clip"]["m_PathID"]]
        clip = original_clip.read_typetree()
        if any(clip[key] for key in ("m_FloatCurves", "m_PositionCurves", "m_RotationCurves", "m_ScaleCurves",
                                     "m_EulerCurves", "m_CompressedRotationCurves", "m_PPtrCurves")):
            raise ValueError(f"Unexpected uncompiled curves in {variant}")
        bindings = clip["m_ClipBindingConstant"]["genericBindings"]
        source_hashes = {binding["path"] for binding in bindings}
        redirected = {path_hash(path): path_hash("__GakuStageUnboundSecondaryBones__/" + path) for path in removed}
        if (len(redirected) != len(removed) or not redirected.keys() <= source_hashes or
                len(set(redirected.values())) != len(removed) or set(redirected.values()) & source_hashes):
            raise ValueError(f"Unexpected secondary bone binding layout in {variant}")
        for binding in bindings:
            binding["path"] = redirected.get(binding["path"], binding["path"])
        # Keep the native serialized channel order so compressed curves and humanoid tracks decode unchanged.
        clip["m_Name"] = variant
        base["clip"] = clone(original_clip, clip)
        base["bindings"] = filtered
        definition["m_Name"] = variant
        reference = clone(obj, definition)
        preload = catalog["m_PreloadTable"]
        catalog["m_Container"].append((variant, {
            "preloadIndex": 0, "preloadSize": 0, "asset": reference,
        }))
        preload.extend((base["clip"], reference))
    if not variants:
        raise ValueError(f"No native actor definitions in {source}")
    catalog["m_Container"].sort(key=lambda entry: entry[0])
    for _, entry in catalog["m_Container"]:
        entry["preloadSize"] = len(catalog["m_PreloadTable"])
    catalog_obj.save_typetree(catalog)
    Path(output).write_bytes(bundle.save(packer="lz4"))
    return len(variants)
