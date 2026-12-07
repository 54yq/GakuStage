"""Audit installed Live audio against original Octo files, without generating WAVs."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import sqlite3

from prepare_native_bundles import CATALOG, PROJECT


def recorded_defaults():
    defaults = defaultdict(set)
    for path in sorted((PROJECT / "build/native-live-batch").glob("*/batch-results.json")):
        batches = json.loads(path.read_text(encoding="utf-8-sig"))["timelines"]
        for timeline, row in batches.items():
            audio = row.get("audio")
            if row.get("stage") and isinstance(audio, dict) and audio.get("resource"):
                defaults[timeline].add(audio["resource"])
    return defaults


def local_source(cache, rows, name):
    for key, size, md5 in rows[name]:
        directory = f"A{key}".encode("ascii").hex().upper()
        for path in (cache / str(key % 10) / directory / md5, cache / ("A" + md5)):
            if not path.is_file() or path.stat().st_size != size:
                continue
            data = path.read_bytes()
            if hashlib.md5(data).hexdigest() == md5:
                return {"path": path.relative_to(cache).as_posix(),
                        "bytes": size, "sha256": hashlib.sha256(data).hexdigest()}
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    assets = args.game / "GakuLoader/plugins/GakuStage.Assets"
    cache = args.game / "octo/v1/400"
    defaults = recorded_defaults()
    defaults["tln_live_jsna-006"].add("sud_music_live_jsna-006-jsna_true-001")
    rows = defaultdict(list)
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as database:
        for key, name, size, md5 in database.execute(
                "SELECT id, name, size, md5 FROM entries WHERE section=2 AND length(md5)=32 "
                "AND (name LIKE 'tln_live_%' OR name LIKE 'sud_music_live_%')"):
            rows[name].append((int(key), size, md5))
    sources = {}
    results = []
    for file in sorted(assets.glob("*.performance.json")):
        profile = json.loads(file.read_text(encoding="utf-8-sig"))
        timeline = profile.get("timeline", "").removesuffix("-stage-performance.bundle")
        if profile.get("timeline") == "roar-stage-performance.bundle":
            timeline = "tln_live_jsna-006"
        audio = profile.get("audio", "")
        version = profile.get("performanceVersion", "")
        resource = profile.get("vocalResource")
        if not resource and len(defaults[timeline]) == 1:
            resource, = defaults[timeline]
        result = dict(profile=file.name, stage=profile.get("stage"), version=version, timeline=timeline,
                      resource=resource, duration=profile.get("durationSeconds"), wav=audio,
                      wavBytes=(assets / audio).stat().st_size if audio and (assets / audio).is_file() else 0)
        if not resource or not timeline.startswith("tln_live_"):
            result["state"] = "unresolved_source"
        else:
            for name in (timeline, resource):
                if name not in sources:
                    sources[name] = local_source(cache, rows, name)
            result["state"] = ("cache_ready_to_verify" if sources[timeline] and sources[resource]
                               else "missing_game_cache")
            result["missing"] = [name for name in (timeline, resource) if sources[name] is None]
        results.append(result)
    grouped = {}
    for version_type in ("default", "vocal"):
        selected = [row for row in results if bool(row["version"]) == (version_type == "vocal")]
        grouped[version_type] = dict(Counter(row["state"] for row in selected))
    candidate_wavs = {row["wav"]: row["wavBytes"] for row in results if row["state"] == "cache_ready_to_verify"}
    summary = {"profiles": len(results), "byVersion": grouped, "candidateWavs": len(candidate_wavs),
               "candidateWavBytes": sum(candidate_wavs.values())}
    args.report.write_text(json.dumps({"summary": summary, "profiles": results, "sources": sources},
                                      indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    main()
