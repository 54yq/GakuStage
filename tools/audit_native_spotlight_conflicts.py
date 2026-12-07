"""Find dormant virtual-head constraints that share an imported spotlight rotation."""
import argparse
import json
from collections import Counter
from pathlib import Path

import UnityPy
from UnityPy.enums import ClassIDType

from native_light_sources import animation_track_writers, object_path, transform_path
from preserve_native_spotlight_animation import preserve_authored_spotlight_rotation


def scene_fixtures(environment):
    constraints = []
    for component in environment.objects:
        if component.type.name not in ("LookAtConstraint", "AimConstraint"):
            continue
        owner = component.read().m_GameObject.read()
        if not any(part.component.type.name == "Light"
                   and part.component.deref().read_typetree()["m_Type"] == 0 for part in owner.m_Component):
            continue
        constraints.append((object_path(component), component))
    return constraints


def inspect(environment, source):
    constraints = scene_fixtures(environment)
    writers = animation_track_writers(environment, {path for path, _ in constraints})
    original = {tuple(row["path"]): row for row in source.get("constraints", []) if row["unityLight"]}
    result = []
    for path, component in constraints:
        data = component.read_typetree()
        targets = []
        for entry in data["m_Sources"]:
            ref = entry["sourceTransform"]
            if ref["m_FileID"] or not ref["m_PathID"]:
                continue
            transform = component.assets_file.objects[ref["m_PathID"]].read()
            parent = transform.m_Father.read() if transform.m_Father.m_PathID else None
            targets.append({"path": transform_path(transform),
                            "parentActive": bool(parent and parent.m_GameObject.read().m_IsActive),
                            "weight": entry["weight"]})
        rotations = [row for row in writers.get(path, []) if row.get("director") == "Light"
                     and row.get("infinite") and not row.get("muted") and any(
                         kind == ClassIDType.Transform and attribute in (2, 4)
                         for kind, attribute in row["channels"])]
        raw = original.get(path, {})
        source_targets = [(tuple(row["path"] or ()), row["weight"]) for row in raw.get("targets", [])]
        imported_targets = [(row["path"], row["weight"]) for row in targets]
        source_clip_ids = {entry.get("clipId") for entry in raw.get("animation", []) if entry.get("infinite")}
        has_constraint_curve = any(kind in (ClassIDType.LookAtConstraint, ClassIDType.AimConstraint)
                                   for row in writers.get(path, []) for kind, _ in row.get("channels", []))
        dormant_head = (len(data["m_Sources"]) == len(targets) == 1
                        and not targets[0]["parentActive"]
                        and len(targets[0]["path"]) == 2
                        and targets[0]["path"][0].startswith("VirtualActor_")
                        and targets[0]["path"][1] == "Head")
        if not dormant_head:
            status = "keep_original_target"
        elif not data["m_Enabled"] or not data["m_Active"]:
            status = "already_inactive"
        elif (component.type.name == raw.get("type") == "LookAtConstraint" and raw["active"] and raw["enabled"]
              and data["m_Weight"] == raw["weight"] == targets[0]["weight"] == 1
              and source_targets == imported_targets and len(rotations) == 1
              and rotations[0]["clipId"] in source_clip_ids and not has_constraint_curve):
            status = "same_dormant_target_conflict"
        else:
            status = "requires_native_comparison"
        result.append({"path": path, "id": component.path_id, "type": component.type.name,
                       "status": status, "targets": targets, "rotationTracks": rotations})
    return result


def verify_bundle_edit(before, after, changed):
    def objects(env):
        return {(obj.assets_file.name, obj.path_id): obj for obj in env.objects}

    original, updated = map(objects, (before, after))
    if original.keys() != updated.keys():
        raise ValueError("The set of serialized objects changed")
    deltas = set()
    for key, obj in original.items():
        other = updated[key]
        if obj.get_raw_data() == other.get_raw_data():
            continue
        data = obj.read_typetree()
        data["m_Enabled"] = 0
        if obj.type.name != "LookAtConstraint" or obj.path_id not in changed or other.read_typetree() != data:
            raise ValueError(f"Unexpected serialized change: {key}")
        deltas.add(obj.path_id)
    if deltas != changed:
        raise ValueError("The declared constraint edits do not match the rebuilt bundle")
    return len(original)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", required=True, type=Path)
    parser.add_argument("--source-inventory", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--fix", action="store_true")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    inventory = json.loads(args.source_inventory.read_text("utf-8"))["sources"]
    sources = {Path(row["file"]).name.rsplit("-", 1)[0]: row for row in inventory}
    source_by_stage = {}
    for file in args.assets.glob("env_3d_live_*.performance.json"):
        profile = json.loads(file.read_text("utf-8-sig"))
        stage = profile["stage"]
        if file.name != stage + ".performance.json":
            continue
        live = profile.get("sourceTimeline", "")
        if not live:
            live = profile.get("timeline", "").removesuffix("-stage-performance.bundle")
        source_by_stage[stage] = live
    bundles = sorted(path for path in args.assets.glob("*.bundle") if path.name.endswith(
        ("-stage-performance.bundle", "-stage-timeline.bundle")) or path.name in
        {stage + ".bundle" for stage in source_by_stage})
    rows = []
    for bundle in bundles:
        live = bundle.name.removesuffix("-stage-performance.bundle")
        if live == bundle.name:
            stage = bundle.name.removesuffix("-stage-timeline.bundle").removesuffix(".bundle")
            live = source_by_stage.get(stage, "")
        row = {"bundle": bundle.name, "source": live}
        rows.append(row)
        try:
            env = UnityPy.load(str(bundle))
            fixtures = inspect(env, sources.get(live, {}))
            row["spotlights"] = fixtures
            selected = {tuple(entry["path"]): entry["id"] for entry in fixtures
                        if entry["status"] == "same_dormant_target_conflict"}
            if not (args.fix and selected):
                continue
            asset_output = args.output / "GakuStage.Assets"
            asset_output.mkdir(exist_ok=True)
            output = asset_output / bundle.name
            if output.exists():
                raise ValueError(f"Refusing to replace an existing audit output: {output}")
            changes = preserve_authored_spotlight_rotation(env, set(selected))
            scene, = env.files.values()
            rebuilt = scene.save(packer="lz4")
            row["verifiedObjects"] = verify_bundle_edit(UnityPy.load(str(bundle)), UnityPy.load(rebuilt),
                                                       set(selected.values()))
            output.write_bytes(rebuilt)
            row["patched"] = changes
            print(f"{bundle.name}: verified {len(changes)} constraint edits", flush=True)
        except (OSError, ValueError, LookupError, TypeError, AssertionError) as error:
            row["error"] = f"{type(error).__name__}: {error}"
            print(f"{bundle.name}: {row['error']}", flush=True)
    summary = dict(Counter(fixture["status"] for row in rows for fixture in row.get("spotlights", [])))
    (args.output / "spotlight-audit.json").write_text(
        json.dumps({"bundleCount": len(rows), "summary": summary, "bundles": rows}, ensure_ascii=False, indent=2),
        "utf-8")
    print(f"{len(rows)} bundles: {summary}", flush=True)
    return any(row.get("error") for row in rows)


if __name__ == "__main__":
    raise SystemExit(main())
