"""Promote installed Live audio routes only after exact PCM verification."""
import argparse
from collections import Counter
import hashlib
import io
import json
from pathlib import Path
import runpy
import sqlite3
import wave

from audit_cached_live_audio import recorded_defaults
from render_cached_live_audio import CATALOG, WORKSPACE, read_source, render_song


def pcm_signature(source):
    with wave.open(source, "rb") as stream:
        return stream.getparams(), hashlib.sha256(stream.readframes(stream.getnframes())).digest()


def verify_profile(database, profile, timeline, candidates, cache, raw_caches, unmask, fetch, wav):
    native = read_source(database, cache, timeline, unmask, raw_caches, fetch)
    expected = pcm_signature(str(wav))
    failures = {}
    for resource in candidates:
        try:
            audio = read_source(database, cache, resource, unmask, raw_caches, fetch)
            output = io.BytesIO()
            vocal = bool(profile.get("performanceVersion"))
            render_song(native, audio, profile["durationSeconds"], output, vocal)
            output.seek(0)
            if pcm_signature(output) != expected:
                raise ValueError("PCM differs from the installed WAV")
            return {"timeline": timeline, "audioResource": resource, "vocalOverride": vocal,
                    "fetchMissing": True}, failures
        except (OSError, ValueError, RuntimeError) as error:
            failures[resource] = str(error)
    return None, failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fetch-missing", action="store_true")
    parser.add_argument("--audio-config", type=Path)
    parser.add_argument("--stage")
    args = parser.parse_args()
    plugins = args.game / "GakuLoader/plugins"
    assets = plugins / "GakuStage.Assets"
    cache = args.game / "octo/v1/400"
    config_path = args.audio_config or plugins / "GakuStage.AudioCache.json"
    config = json.loads(config_path.read_text(encoding="utf-8-sig"))
    args.output.mkdir(parents=True, exist_ok=True)
    downloader = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))
    unmask = downloader["unmask_bundle"]
    raw = WORKSPACE / "Gakumas-Resource-Downloader/data/cache"
    raw_caches = [assets / "OctoRaw/raw", raw / "raw"]
    fetch = downloader["DownloadCache"](raw).fetch if args.fetch_missing else None
    defaults = recorded_defaults()
    results = []
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as database:
        for path in sorted(assets.glob("*.performance.json")):
            profile = json.loads(path.read_bytes())
            stage = profile["stage"]
            if args.stage and stage != args.stage:
                continue
            version = path.name.removesuffix(".performance.json").removeprefix(stage).removeprefix("-")
            stage_recipe = config["stages"].setdefault(stage, {})
            recipe = stage_recipe.get("versions", {}).get(version, {}) if version else stage_recipe
            wav = assets / profile["audio"]
            row = {"profile": path.name, "wav": wav.name}
            results.append(row)
            if recipe.get("audioResource"):
                recipe["fetchMissing"] = True
                row["state"] = "existing"
                continue
            stem = profile["timeline"].removesuffix("-stage-performance.bundle")
            timeline = profile.get("sourceTimeline") or ("tln_live_jsna-006" if stem == "roar" else stem)
            prefix = "sud_music_live_" + timeline.removeprefix("tln_live_") + "-"
            resource = profile.get("vocalResource")
            if version:
                candidates = [resource or prefix + version.removeprefix("vocal-") + "_true-001"]
            else:
                catalog = (name for name, in database.execute(
                    "SELECT DISTINCT name FROM entries WHERE section=2 AND name GLOB ? ORDER BY name",
                    (prefix + "*",)))
                preferred = [resource] if resource else sorted(defaults[timeline])
                candidates = list(dict.fromkeys([*preferred, *catalog]))
            row["timeline"] = timeline
            try:
                route, errors = verify_profile(database, profile, timeline, candidates, cache, raw_caches,
                                               unmask, fetch, wav)
            except (OSError, ValueError, RuntimeError) as error:
                route, errors = None, {"timelineOrWav": str(error)}
            if route:
                target = stage_recipe.setdefault("versions", {}).setdefault(version, {}) if version else stage_recipe
                target.update(route)
                row.update(state="pcm_verified", route=route)
            else:
                row.update(state="unverified", errors=errors)
            print(path.name, row["state"], flush=True)
    config["stages"] = {key: value for key, value in config["stages"].items() if value}
    for name, data in (("GakuStage.AudioCache.json", config), ("verification.json", results)):
        (args.output / name).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print(dict(Counter(row["state"] for row in results)), flush=True)


if __name__ == "__main__":
    main()
