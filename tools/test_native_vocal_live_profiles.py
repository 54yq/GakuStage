"""Read-only audit of direct native singer sources. No clips or weights are exported."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys
import warnings

import UnityPy

from audit_native_lives import local_source
from prepare_native_bundles import INVENTORY, WORKSPACE
from prepare_native_faces import motion, normalize_face_bindings
from stage_resources import Library


def check(game, executable):
    sys.path.insert(0, str(WORKSPACE / 'Gakumas-Resource-Downloader'))
    from catalog import decode_manifest
    manifest = max((game / "octo/pdb/400").glob("[0-9]*/octocacheevai"),
                   key=lambda path: int(path.parent.name))
    index = decode_manifest(manifest.read_bytes())
    names = {row["name"]: row for row in index["entries"] if row["section"] == 2}
    assets = game / "GakuLoader/plugins/GakuStage/Assets"
    library = Library(assets)
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    ordinary, singers, cache, legacy, sources = set(), set(), {}, [], {}
    inputs = []
    for key in library.entries:
        if not key.endswith(".performance.json"):
            continue
        profile = json.loads(library.unpack(key))
        timeline = profile["timeline"]
        selected = []
        rows = []
        for row in profile.get("actorFaceVariants", []):
            rows.append({k: v for k, v in row.items() if k != "weights"})
            if row.get("authoredMotion"):
                body = row["authoredMotion"]
                name = row["asset"].removeprefix("gakustage_face_")
            else:
                # Independent expectation from the vocal resource / edition;
                # the C++ resolver derives these names from the timeline.
                match = re.fullmatch(r"sud_music_live_(.+)-[a-z]{4}_(true|normal)-001", profile["vocalResource"])
                assert match, key
                suffix = "-normal-001" if match[2] == "normal" else ""
                body = f"mot_live_chr_cmmn_{match[1]}{suffix}_00_in"
                name = f"mot_live_chr_cmmn_{match[1]}-{row['character']}{suffix}_00_in"
            assert body + ".bundle" in library.unpack(timeline + ".deps").decode().splitlines(), (timeline, body)
            ordinary.add(body)
            singers.add(name)
            if name not in selected:
                selected.append(name)
        if selected:
            assert sources.setdefault(timeline, selected) == selected
        inputs.append(json.dumps({"profile": {"timeline": timeline, "actorFaceVariants": rows}, "sources": selected}))
    assert sources
    subprocess.run([str(executable.resolve()), "--profiles"], input="\n".join(inputs) + "\n", text=True, check=True)
    for name in sorted(ordinary | singers):
        row = names[name]
        source = local_source(row["id"], row, game / "octo/v1/400", ())
        assert source, name
        raw = source[1].read_bytes()
        assert hashlib.md5(raw).hexdigest() == row["md5"], name
        env = UnityPy.load(unmask(raw, name))
        obj = motion(env, name)
        assert cache.setdefault(obj.assets_file.name, name) == name, name
        catalog, = [o.read_typetree() for o in env.objects if o.type.name == "AssetBundle"]
        assert name == catalog["m_Name"] and name in dict(catalog["m_Container"]), name
        data = obj.read_typetree()
        if name in ordinary:
            assert data["baseAnimation"]["clip"]["m_PathID"], name
        if name not in singers:
            continue
        face = data["faceAnimation"]
        assert not face["customClip"]["m_PathID"] and not face["mask"]["m_PathID"], name
        assert not face["clip"]["m_FileID"] and face["clip"]["m_PathID"], name
        clip = obj.assets_file.objects[face["clip"]["m_PathID"]].read_typetree()
        normalized = normalize_face_bindings(face, clip, obj.assets_file)
        if normalized is not face:
            legacy.append(name)
            sizes = {b["name"]: len(b["properties"]) for b in face["bindings"] if b["path"].startswith("Root_Face/")}
            assert len(face["bindings"]) == 12 and sizes == {"Geo_Brow": 20, "Geo_Eye": 19,
                                                               "Geo_Iris": 2, "Geo_Mouth": 43}, name
            root, = [b for b in normalized["bindings"] if b["path"] == "Root_Face"]
            assert set(root["properties"]) == {f"blendShapeWeights.w{i // 16}.w{i % 16}" for i in range(84)}, name
    print(json.dumps(dict(revision=index["revision"], timelines=len(sources), singers=len(singers),
                          distinctCab=len(cache), legacy=legacy), ensure_ascii=False))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("game", type=Path)
    parser.add_argument("test_exe", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    warnings.filterwarnings("ignore", message=".*fallback.*", category=UserWarning)
    check(args.game, args.test_exe)
