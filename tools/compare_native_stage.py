"""Compare a native Live timeline and the package actually installed by Stage."""
import argparse
import hashlib
import json
from collections import Counter
from pathlib import Path

import UnityPy

from native_stage_import import inspect_master, read_master, target_name, track_inventory

RENDER_COMPONENTS = {
    "CanvasRenderTexture", "CanvasRenderTextureImage", "CampusLiveCanvasProjection",
    "CampusLiveTimelineController", "CampusLiveEnvironment", "CampusTimelineCriVideoPlayer",
    "MonitorRepeatImage", "UniversalAdditionalCameraData", "LiveDirectionalLight",
}


def identity(path):
    sha = hashlib.sha256()
    with path.open("rb") as asset:
        for chunk in iter(lambda: asset.read(1024 * 1024), b""):
            sha.update(chunk)
    return {"file": path.name, "size": path.stat().st_size, "sha256": sha.hexdigest()}


def bundle(path):
    return UnityPy.load(str(path))


def tracks(items):
    for item in items:
        yield item
        yield from tracks(item["children"])


def describe_tracks(items):
    flat = list(tracks(items))
    return {
        "tracks": len(flat),
        "clips": sum(len(row["clips"]) for row in flat),
        "boundTracks": sum(bool(row["targetPathId"]) for row in flat),
        "markers": sum(len(row["markers"]) for row in flat),
        "types": dict(Counter(row["type"] for row in flat)),
    }


def collect_directors(environment):
    return {target_name(d.m_GameObject): d for d in
            (o.read() for o in environment.objects if o.type.name == "PlayableDirector")}


def compare_directors(native, installed, aliases):
    source = inspect_master(read_master(native))
    packaged = collect_directors(installed)
    rows = []
    for name, authored in source.items():
        packaged_name = aliases.get(name, name)
        actual = packaged.get(packaged_name)
        active = track_inventory(actual) if actual and actual.m_Enabled else []
        entries = list(tracks(authored["tracks"]))
        targets = {row["pathId"]: row for row in tracks(active)}
        rows.append({
            "source": name,
            "installed": packaged_name if actual else None,
            "enabled": bool(actual and actual.m_Enabled),
            "native": describe_tracks(authored["tracks"]),
            "stage": describe_tracks(active),
            "nativeBranches": [row["name"] for row in authored["tracks"]],
            "stageBranches": [row["name"] for row in active],
            "runtimeBindingChanges": [
                {"track": row["name"], "pathId": row["pathId"], "before": row["target"],
                 "after": targets[row["pathId"]]["target"]}
                for row in entries if row["pathId"] in targets
                and row["targetPathId"] != targets[row["pathId"]]["targetPathId"]
            ],
            "removedTrackIds": sorted({row["pathId"] for row in entries} - targets.keys()),
        })
    return rows


def component_settings(environment):
    rows = []
    for obj in environment.objects:
        kind = obj.type.name
        if kind == "MonoBehaviour":
            header = obj.parse_monobehaviour_head()
            script = header.m_Script.read()
            if not header.m_GameObject.m_PathID or script.m_ClassName not in RENDER_COMPONENTS:
                continue
            kind = script.m_ClassName
        elif kind not in {"Camera", "Canvas", "RenderTexture"}:
            continue
        data = obj.read_typetree()
        value = obj.read()
        owner = target_name(getattr(value, "m_GameObject", None))
        if kind in {"Camera", "Canvas", "RenderTexture"}:
            keys = ("m_Enabled", "m_RenderMode", "m_Camera", "m_TargetTexture", "m_CullingMask",
                    "m_Depth", "m_Width", "m_Height", "m_PlaneDistance", "m_SortingOrder")
            data = {k: data[k] for k in keys if k in data}
        else:
            data = {k: v for k, v in data.items() if k not in {"m_Name", "m_Script", "m_GameObject"}}
        rows.append({"kind": kind, "owner": owner, "id": obj.path_id, "data": data})
    return rows


def renderers(environment):
    for obj in environment.objects:
        if obj.type.name not in {"MeshRenderer", "SkinnedMeshRenderer"}:
            continue
        data = obj.read()
        owner = data.m_GameObject.read()
        yield {"name": owner.m_Name, "pathId": obj.path_id, "layer": owner.m_Layer,
               "cast": data.m_CastShadows, "receive": data.m_ReceiveShadows,
               "materials": [{"file": m.m_FileID, "id": m.m_PathID} for m in data.m_Materials]}


def material_sources(model, shaders):
    shader_defs = {}
    shader_objects = {o.path_id: o for o in shaders.objects if o.type.name == "Shader"}
    mesh = list(renderers(model))
    materials = []
    for obj in model.objects:
        if obj.type.name != "Material":
            continue
        d = obj.read_typetree()
        prop = d["m_SavedProperties"]
        shader_id = d["m_Shader"]["m_PathID"]
        if shader_id not in shader_defs and shader_id in shader_objects:
            parsed = shader_objects[shader_id].read_typetree()["m_ParsedForm"]
            passes = []
            for sub in parsed["m_SubShaders"]:
                for row in sub["m_Passes"]:
                    passes.append({"name": row["m_State"]["m_Name"],
                                   "inputs": [entry[0] for entry in row.get("m_NameIndices", [])
                                              if any(p in entry[0].lower() for p in ("canvas", "actor", "emission", "shadow"))]})
            shader_defs[shader_id] = {"name": parsed["m_Name"], "passes": passes}
        materials.append({"name": d["m_Name"], "pathId": obj.path_id, "shaderId": shader_id,
                          "emission": dict(prop["m_Colors"]).get("_EmissionColor"),
                          "receiveShadows": dict(prop["m_Floats"]).get("_ReceiveShadows"),
                          "renderers": [row for row in mesh if {"file": 0, "id": obj.path_id} in row["materials"]]})
    return {"materials": materials, "shaderInputs": shader_defs}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", required=True, type=Path)
    parser.add_argument("--installed", required=True, type=Path)
    parser.add_argument("--geometry", required=True, type=Path)
    parser.add_argument("--profile", required=True, type=Path)
    parser.add_argument("--model", required=True, type=Path)
    parser.add_argument("--shaders", required=True, type=Path)
    parser.add_argument("--alias", action="append", default=[], help="Native and installed director names as A=B")
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    aliases = dict(row.split("=", 1) for row in args.alias)
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    native, installed, geom = (bundle(path) for path in (args.native, args.installed, args.geometry))
    profile = json.loads(args.profile.read_text(encoding="utf-8-sig"))
    deps = args.installed.with_name(args.installed.name + ".deps")
    data = {
        "schema": 1, "stage": profile["stage"],
        "files": {k: identity(getattr(args, k)) for k in ("native", "installed", "geometry", "profile", "model", "shaders")},
        "directors": compare_directors(native, installed, aliases),
        "nativeRenderBindings": component_settings(native),
        "stageRenderBindings": component_settings(installed),
        "nativeTimelineObjectTypes": dict(Counter(o.type.name for o in native.objects)),
        "stageTimelineObjectTypes": dict(Counter(o.type.name for o in installed.objects)),
        "environmentObjectTypes": dict(Counter(o.type.name for o in geom.objects)),
        "environmentRenderers": list(renderers(geom)),
        "modelMaterials": material_sources(bundle(args.model), bundle(args.shaders)),
        "stageProfile": profile,
        "dependencies": [identity(deps.parent / name) for name in deps.read_text(encoding="utf-8-sig").splitlines() if name],
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
