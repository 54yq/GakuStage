import argparse
from functools import lru_cache
import json
from pathlib import Path
import runpy
import sqlite3
import subprocess
import tempfile

import UnityPy
from native_stage_import import track_inventory
from prepare_native_bundles import CATALOG, WORKSPACE
from render_cached_live_audio import read_source


def main():
    parser = argparse.ArgumentParser(description="Build the native audio index from verified Live recipes.")
    parser.add_argument("recipes", type=Path)
    parser.add_argument("profiles", type=Path)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    recipes = json.loads(args.recipes.read_text(encoding="utf-8-sig"))
    recipes = recipes.get("stages", recipes)
    downloader = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))
    cache = args.game / "octo/v1/400"
    raw = (args.game / "GakuLoader/plugins/GakuStage.Assets/OctoRaw/raw",
           WORKSPACE / "Gakumas-Resource-Downloader/data/cache/raw")
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    index = {}
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as db:
        @lru_cache(maxsize=None)
        def window(name):
            row = read_source(db, cache, name, downloader["unmask_bundle"], raw)
            env = UnityPy.load(row["data"])
            director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                         and obj.read().m_GameObject.read().m_Name == "Audio")
            track, = (t for t in track_inventory(director) if t["name"] == "BGM" and not t["muted"])
            # Unity can serialize a zero-length placeholder as Double.Epsilon.
            clip, = (c for c in track["clips"] if c["duration"] not in (0, 5e-324))
            if (clip["type"] != "AudioPlayableAsset" or clip["timeScale"] != 1
                    or clip["start"] < 0 or clip["clipIn"] < 0
                    or max(clip["blendIn"] or 0, clip["blendOut"] or 0) > 0
                    or clip["preExtrapolation"] or clip["postExtrapolation"]):
                raise ValueError("unsupported BGM timing")
            owner = director.m_PlayableAsset.deref().assets_file
            asset = owner.objects[clip["pathId"]].read_typetree()
            gain = asset["m_ClipProperties"]["volume"]
            if asset["m_Loop"] or not 0 <= gain <= 1:
                raise ValueError("unsupported BGM gain")
            return {k: clip[k] for k in ("start", "clipIn", "duration")} | {"gain": gain}

        @lru_cache(maxsize=None)
        def candidates(resource):
            rows = db.execute("SELECT id,size,md5,object_name FROM entries WHERE section=2 AND name=? "
                              "AND length(md5)=32 ORDER BY id DESC", (resource,))
            return [{"path": f"{key % 10}/{f'A{key}'.encode().hex().upper()}/{md5}", "size": size, "object": obj}
                    for key, size, md5, obj in rows]

        for file in sorted(args.profiles.glob("*.performance.json")):
            profile = json.loads(file.read_bytes())
            stage = profile["stage"]
            version = profile.get("performanceVersion", "")
            if not profile.get("audio"):
                continue
            recipe = recipes.get(stage, {})
            if version:
                recipe = recipe.get("versions", {}).get(version, {})
            try:
                resource = recipe["audioResource"]
                locations = candidates(resource)
                if not locations:
                    raise ValueError("resource absent from catalog")
                timing = window(recipe["timeline"])
                index[file.name.removesuffix(".performance.json")] = timing | {
                    "resource": resource, "locations": locations}
            except (OSError, KeyError, ValueError, RuntimeError) as error:
                print(f"{file.name}: {error}")
    # Use the same decoder and FFmpeg as Stage. Never publish a partial scan.
    prepare = args.game / "GakuLoader/plugins/GakuStage/Prepare"
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        candidate = Path(tmp) / "NativeAudio.json"
        candidate.write_bytes((json.dumps(index, separators=(",", ":")) + "\n").encode())
        subprocess.run([prepare/"python.exe", "-B", "-X", "utf8",
                        Path(__file__).with_name("normalize_native_audio.py"),
                        args.game, "--index", candidate, "--apply"], check=True)
        candidate.replace(args.output)
    print(f"Indexed {len(index)} audio profiles")


if __name__ == "__main__":
    main()
