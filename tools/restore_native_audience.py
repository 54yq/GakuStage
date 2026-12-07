"""Restore verified native audience directors in already prepared Stage scenes."""
import argparse
import json
from pathlib import Path

import UnityPy

from prepared_bundle_source import bundle_input

from native_stage_import import inspect_master, read_master

AUDIENCE = {"Mob", "Crowd", "AudiencePenlight"}


def directors(env):
    return {obj.read().m_GameObject.read().m_Name: obj.read()
            for obj in env.objects if obj.type.name == "PlayableDirector"}


def restore(timeline, prepared, output):
    source = UnityPy.load(timeline if isinstance(timeline, bytes) else str(timeline))
    target = UnityPy.load(str(prepared))
    original = directors(source)
    imported = directors(target)
    inventory = inspect_master(read_master(source), include_clip_details=False)
    enabled = []
    for name in sorted(AUDIENCE & inventory.keys()):
        meta = inventory[name]
        windows = meta["windows"]
        if len(windows) != 1 or any(windows[0][key] != value for key, value in
                                    {"start": 0.0, "clipIn": 0.0, "timeScale": 1.0}.items()):
            continue
        if not any(track["target"] and (track["clipTypes"] or (track["infiniteClip"] or {}).get("m_PathID"))
                   for track in meta["tracks"]):
            continue
        native = original[name]
        source_owner = native.m_GameObject.read()
        if not source_owner.m_IsActive or not native.m_Enabled:
            continue
        loaded = imported[name]
        if not loaded.m_PlayableAsset.m_PathID or (
                loaded.m_PlayableAsset.m_PathID != native.m_PlayableAsset.m_PathID):
            raise ValueError(f"{name}: packed audience track differs from the source")
        if [(entry.key.m_PathID, entry.value.m_PathID) for entry in loaded.m_SceneBindings] != [
                (entry.key.m_PathID, entry.value.m_PathID) for entry in native.m_SceneBindings]:
            raise ValueError(f"{name}: packed audience bindings differ from the source")
        loaded.m_Enabled = True
        loaded.m_InitialState = 0
        loaded.m_DirectorUpdateMode = 3
        loaded.save()
        owner = loaded.m_GameObject.read()
        owner.m_IsActive = True
        owner.save()
        enabled.append(name)
    if enabled:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_bytes(next(iter(target.files.values())).save(packer="lz4"))
        checked = directors(UnityPy.load(str(output)))
        for name in enabled:
            director = checked[name]
            assert director.m_Enabled and director.m_GameObject.read().m_IsActive
            assert director.m_InitialState == 0 and director.m_DirectorUpdateMode == 3
    return enabled


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--inputs", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    args.output.mkdir(parents=True, exist_ok=True)
    report = {}
    for profile_path in sorted(args.assets.glob("*.performance.json")):
        profile = json.loads(profile_path.read_text("utf-8-sig"))
        prepared = args.assets / profile["timeline"]
        live = profile.get("sourceTimeline") or prepared.stem.removesuffix("-stage-performance")
        live = "tln_live_jsna-006" if live == "roar" else live
        try:
            inputs = json.loads((args.inputs / live / "prepared-files.json").read_text("utf-8"))
            timeline = bundle_input(next(row for row in inputs if row["id"] == live))
            report[profile["stage"]] = {"audience": restore(timeline, prepared, args.output / prepared.name)}
        except (LookupError, OSError, StopIteration, ValueError) as error:
            report[profile["stage"]] = {"error": f"{type(error).__name__}: {error}"}
    (args.output.parent / "audience-audit.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("prepared", sum(bool(row.get("audience")) for row in report.values()), "of", len(report),
          "unresolved", sum("error" in row for row in report.values()))


if __name__ == "__main__":
    main()
