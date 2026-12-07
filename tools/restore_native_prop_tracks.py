"""Restore audited animation and activation tracks to existing Stage scene bundles."""
import hashlib
import json
from pathlib import Path
import sys

import UnityPy

from prepared_bundle_source import bundle_input

from native_stage_import import track_inventory
from restore_endless_dance_mirror import director

BRANCHES = {
    "tln_live_all-002": {"fence"},
    "tln_live_all-011": {"Animation Track (5)", "Activation Track"},
    "tln_live_all-014": {"Activation Track"},
    "tln_live_hkne-001": {"Track Sub-Group"},
    "tln_live_unit-002": {"Activation Track", "Activation Track (1)", "Activation Track (2)"},
    "tln_live_unit-005": {"Animation Track (6)", "Animation Track (7)"},
}
KINDS = {"GroupTrack", "AnimationTrack", "ActivationTrack"}


def restore(source_path, installed, output, branches):
    source = UnityPy.load(source_path)
    stage = UnityPy.load(str(installed))
    original = director(source, "Other")
    destination = director(stage, "PropPresentation")
    source_asset = original.read().m_PlayableAsset.deref()
    stage_asset = destination.read().m_PlayableAsset.deref()
    src_tracks = source_asset.read_typetree()["m_Tracks"]
    stage_tree = stage_asset.read_typetree()
    source_by_id = source_asset.assets_file.objects
    stage_by_id = stage_asset.assets_file.objects
    original_info = track_inventory(original.read())
    selected = {row["pathId"]: row for row in original_info if row["name"] in branches}
    assert {row["name"] for row in selected.values()} == branches
    stage_graph = destination.read_typetree()
    stage_bindings = stage_graph["m_SceneBindings"]
    file_ids = {row["key"]["m_FileID"] for row in stage_bindings}
    assert len(file_ids) == 1
    track_file = next(iter(file_ids))
    original_bindings = {row["key"]["m_PathID"]: row for row in original.read_typetree()["m_SceneBindings"]}
    present = {ref["m_PathID"] for ref in stage_tree["m_Tracks"]}
    expected = []

    def collect(row):
        key = row["pathId"]
        assert row["type"] in KINDS and not row["muted"], row
        assert source_by_id[key].read_typetree() == stage_by_id[key].read_typetree(), key
        if row["target"]:
            binding = original_bindings[key]
            target = binding["value"]
            assert target["m_FileID"] == 0, row
            src = original.assets_file.objects[target["m_PathID"]]
            dst = destination.assets_file.objects[target["m_PathID"]]
            assert src.type == dst.type
            src_name = src.read().m_Name if src.type.name == "GameObject" else src.read().m_GameObject.read().m_Name
            dst_name = dst.read().m_Name if dst.type.name == "GameObject" else dst.read().m_GameObject.read().m_Name
            assert src_name == dst_name == row["target"]
            binding["key"]["m_FileID"] = track_file
            assert not any(b["key"] == binding["key"] for b in stage_bindings)
            stage_bindings.append(binding)
            expected.append((key, row["target"]))
        for child in row["children"]:
            collect(child)

    for key, row in selected.items():
        if key not in present:
            collect(row)
    if not expected:
        return []
    source_order = {ref["m_PathID"]: idx for idx, ref in enumerate(src_tracks)}
    for ref in src_tracks:
        key = ref["m_PathID"]
        if key not in selected or key in present:
            continue
        index = next((i for i, current in enumerate(stage_tree["m_Tracks"])
                      if source_order.get(current["m_PathID"], -1) > source_order[key]), len(stage_tree["m_Tracks"]))
        stage_tree["m_Tracks"].insert(index, ref)
    stage_asset.save_typetree(stage_tree)
    destination.save_typetree(stage_graph)
    bundle, = stage.files.values()
    output.write_bytes(bundle.save(packer="lz4"))
    loaded = director(UnityPy.load(str(output)), "PropPresentation").read()
    def pairs(rows):
        for row in rows:
            yield row["pathId"], row["target"]
            yield from pairs(row["children"])
    assert set(expected) <= set(pairs(track_inventory(loaded)))
    return expected


if __name__ == "__main__":
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    root, assets, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    updates, blocked = {}, {}
    for live, branches in BRANCHES.items():
        inputs = json.loads((root / live / "prepared-files.json").read_text(encoding="utf-8"))
        target = assets / (live + "-stage-performance.bundle")
        try:
            original = bundle_input(next(row for row in inputs if row["id"] == live))
            before = hashlib.sha256(target.read_bytes()).hexdigest()
            tracks = restore(original, target, output / target.name, branches)
            if tracks:
                updates[target.name] = {"source": live, "tracks": tracks, "before": before,
                                        "after": hashlib.sha256((output / target.name).read_bytes()).hexdigest()}
        except Exception as error:
            blocked[live] = f"{type(error).__name__}: {error}"
    (output / "manifest.json").write_text(json.dumps({"updates": updates, "blocked": blocked}, indent=2),
                                          encoding="utf-8")
    print(len(updates), blocked)
