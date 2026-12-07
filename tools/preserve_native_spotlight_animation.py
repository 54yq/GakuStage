"""Keep verified timeline-owned fixture rotations in a prepared Stage bundle."""
import argparse
import json
from pathlib import Path

import UnityPy
from UnityPy.enums import ClassIDType

from native_light_sources import animation_track_writers, object_path, transform_path


def preserve_authored_spotlight_rotation(environment, paths):
    writers = animation_track_writers(environment, paths)
    resolved = {}
    for component in environment.objects:
        if component.type.name != "LookAtConstraint":
            continue
        path = object_path(component)
        if path not in paths:
            continue
        data = component.read_typetree()
        source, = data["m_Sources"]
        reference = source["sourceTransform"]
        if reference["m_FileID"] != 0 or not reference["m_PathID"]:
            raise ValueError(f"No local original LookAt source for {path}")
        target = component.assets_file.objects[reference["m_PathID"]].read()
        target_path = transform_path(target)
        if (len(target_path) != 2 or not target_path[0].startswith("VirtualActor_")
                or target_path[1] != "Head" or not target.m_Father.m_PathID
                or target.m_Father.read().m_GameObject.read().m_IsActive):
            raise ValueError(f"Stage LookAt target is not a dormant virtual head: {path}")
        owner = component.read().m_GameObject.read()
        if not any(part.component.type.name == "Light" and part.component.deref().read_typetree()["m_Type"] == 0
                   for part in owner.m_Component):
            raise ValueError(f"Not an imported spotlight: {path}")
        rotation = [row for row in writers.get(path, []) if row.get("director") == "Light"
                    and row.get("infinite") and not row.get("muted") and any(
                        kind == ClassIDType.Transform and attribute in (2, 4)
                        for kind, attribute in row["channels"])]
        if len(rotation) != 1 or path in resolved:
            raise ValueError(f"Missing or ambiguous native rotation track: {path}")
        resolved[path] = (component, data, rotation[0])
    if set(resolved) != set(paths):
        raise ValueError(f"Unresolved spotlight paths: {sorted(paths - resolved.keys())}")
    changes = []
    for path, (component, data, track) in sorted(resolved.items()):
        if not data["m_Enabled"] or not data["m_Active"]:
            raise ValueError(f"Expected an active imported constraint: {path}")
        data["m_Enabled"] = 0
        component.save_typetree(data)
        changes.append({"path": path, "constraintId": component.path_id,
                        "originalRotationTrackId": track["trackId"], "originalClipId": track["clipId"]})
    return changes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--spotlight", action="append", required=True)
    args = parser.parse_args()
    if args.bundle.resolve() == args.output.resolve() or args.output.exists():
        parser.error("Use a new output file")
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    environment = UnityPy.load(str(args.bundle))
    paths = {tuple(path.split("/")) for path in args.spotlight}
    changes = preserve_authored_spotlight_rotation(environment, paths)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    bundle, = environment.files.values()
    args.output.write_bytes(bundle.save(packer="lz4"))
    print(json.dumps(changes, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
