"""Read-only validation for native change timelines, grouped props and overrides."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import runpy
import sys
import warnings

import UnityPy
from prepare_native_bundles import INVENTORY, WORKSPACE
from stage_resources import Library
from build_vocal_weights import local_source


def verify(game):
    sys.path.insert(0, str(WORKSPACE / "Gakumas-Resource-Downloader"))
    from catalog import decode_manifest
    source = max((game / "octo/pdb/400").glob("[0-9]*/octocacheevai"),
                 key=lambda p: int(p.parent.name))
    rows = {e["name"]: e for e in decode_manifest(source.read_bytes())["entries"] if e["section"] == 2}
    stage = game / "GakuLoader/plugins/GakuStage"
    db = Library(stage / "Assets")
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    warnings.filterwarnings("ignore", category=Warning, module="UnityPy")

    def load(name):
        row = rows[name]
        location = local_source(row["id"], row, game / "octo/v1/400", ())
        assert location, name
        raw = location[1].read_bytes()
        assert hashlib.md5(raw).hexdigest() == row["md5"], name
        return UnityPy.load(unmask(raw, name))

    count = 0
    seen = set()
    for line in (stage / "Prepare/requests.tsv").read_text().splitlines():
        key, target, original, *_ = line.split()
        if target in seen or not target.endswith("-change-stage-performance.bundle"):
            continue
        seen.add(target)
        profile = json.loads(db.unpack(key + ".performance.json"))
        scene = load(Path(original).stem)
        paths, exposed, keys = Counter(), {}, {}

        def visit(file, ref, path):
            data = file.objects[ref["m_PathID"]].read_typetree()
            path += "/" + data["m_Name"]
            paths[path] += 1
            if path.startswith("Actor/"):
                for clip in data["m_Clips"]:
                    asset = file.objects[clip["m_Asset"]["m_PathID"]].read_typetree()
                    if "exposedMotion" in asset:
                        keys[data["m_Name"], clip["m_DisplayName"]] = asset["exposedMotion"]["exposedName"]
            for child in data.get("m_Children", []):
                visit(file, child, path)

        for obj in scene.objects:
            if obj.type.name != "PlayableDirector":
                continue
            director = obj.read()
            name = director.m_GameObject.read().m_Name
            if name not in {"Actor", "Light", "Effect", "EquipmentController", "Camera"}:
                continue
            if name == "Actor":
                exposed.update((k, ptr.path_id) for k, ptr in director.m_ExposedReferences.m_References)
            asset = director.m_PlayableAsset.deref()
            for ref in asset.read_typetree()["m_Tracks"]:
                visit(asset.assets_file, ref, name)

        # All costumes in a shared timeline must select the same tracks and
        # motions, even if serialization order or the hierarchy choice differs.
        variants = {"loa_" + Path(original).stem[4:] + "_change_" + item["prefab"][-6:] + "-00"
                    for item in profile["actorProps"]}
        signatures = set()
        for name in variants:
            env = load(name)
            data, = (obj.read_typetree() for obj in env.objects if obj.type.name == "MonoBehaviour" and
                     obj.parse_monobehaviour_head().m_Script.read().m_ClassName == "CampusLiveOverrideAsset")
            active, muted = map(frozenset, (data["activeTrackNames"], data["muteTrackNames"]))
            assert not (active & muted) and all(paths[path] == 1 for path in active | muted)
            overrides = {}
            for track in data["overrideActorMotionTracks"]:
                for clip in track["clips"]:
                    label = (track["trackName"], clip["clipName"])
                    motion = clip["motionDefine"]["m_PathID"]
                    assert motion and exposed[keys[label]] == motion and label not in overrides
                    overrides[label] = motion
            signatures.add((active, muted, frozenset(overrides.items())))
        assert len(signatures) == 1
        groups = {}
        for prop in profile["actorProps"]:
            for clip in prop["clips"]:
                bundle = clip["motionBundle"]
                if bundle == clip["motionAsset"]:
                    continue
                if bundle not in groups:
                    env = load(bundle)
                    catalog, = (o for o in env.objects if o.type.name == "AssetBundle")
                    file = catalog.assets_file
                    names = Counter()
                    for _, entry in catalog.read_typetree()["m_Container"]:
                        definition = file.objects[entry["asset"]["m_PathID"]].read_typetree()
                        ref = definition.get("baseAnimation", {}).get("clip", {})
                        if ref.get("m_PathID") and not ref["m_FileID"]:
                            names[file.objects[ref["m_PathID"]].read().m_Name] += 1
                    groups[bundle] = names
                assert clip["motionAsset"] == clip["animation"] and groups[bundle][clip["animation"]] == 1
                count += 1
        print(target, len(variants), "variants,", len(active), "active,", len(muted),
              "muted,", len(overrides), "motion overrides")
    assert seen and count
    print("unique grouped prop lookups:", count)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    verify(parser.parse_args().game)
