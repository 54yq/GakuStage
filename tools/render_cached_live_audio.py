"""Render a native Live audio window from verified Octo files to a WAV byte stream."""
import argparse
import hashlib
import io
from pathlib import Path
import runpy
import sqlite3
import sys

from native_live_audio import render_bgm
from prepare_native_bundles import CATALOG, WORKSPACE


def read_source(database, cache, name, unmask, raw_caches=(), download=None):
    entries = list(database.execute(
        "SELECT id, size, md5, object_name FROM entries WHERE section=2 AND name=? AND length(md5)=32 ORDER BY id DESC",
        (name,),
    ))
    for key, size, md5, _ in entries:
        key = int(key)
        directory = f"A{key}".encode("ascii").hex().upper()
        paths = (cache / str(key % 10) / directory / md5, cache / ("A" + md5),
                 *(folder / md5 for folder in raw_caches))
        for path in paths:
            if not path.is_file() or path.stat().st_size != size:
                continue
            raw = path.read_bytes()
            if hashlib.md5(raw).hexdigest() == md5:
                return {"id": name, "data": unmask(raw, name)}
    if download is not None and entries:
        _, size, md5, object_name = entries[0]
        path, _ = download({"name": name, "size": size, "md5": md5, "object_name": object_name})
        raw = path.read_bytes()
        if len(raw) == size and hashlib.md5(raw).hexdigest() == md5:
            return {"id": name, "data": unmask(raw, name)}
    raise FileNotFoundError(f"No verified Octo cache file for {name}")


def render_song(timeline, audio, duration, output, vocal_override):
    report = render_bgm([timeline, audio], timeline["id"], output, duration,
                        vocal=audio if vocal_override else None)
    extra = report["unmixedAudioTracks"]
    # Crown's fireworks are driven by the stage. These two Audio assets have no clip.
    crown_placeholders = (timeline["id"] == "tln_live_all-004" and extra == {"Voice": 2}
                          and report["unboundVoicePlaceholders"] == 2)
    if extra and not crown_placeholders:
        raise ValueError(f"The native audio requires additional track mixing: {extra}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--catalog", type=Path, default=CATALOG)
    parser.add_argument("--timeline", required=True)
    parser.add_argument("--audio-resource", required=True)
    parser.add_argument("--duration", type=float, required=True)
    parser.add_argument("--vocal-override", action="store_true")
    parser.add_argument("--raw-cache", type=Path, action="append", default=[])
    parser.add_argument("--local-only", action="store_true")
    parser.add_argument("--fetch-missing", action="store_true")
    args = parser.parse_args()
    if not args.timeline.startswith("tln_live_") or not args.audio_resource.startswith("sud_music_live_"):
        parser.error("Expected native Live timeline and audio resource names")
    if not 0 < args.duration <= 3600:
        parser.error("Duration must be between 0 and 3600 seconds")

    downloader = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))
    unmask = downloader["unmask_bundle"]
    cache_path = args.cache.resolve()
    raw_caches = list(args.raw_cache)
    fetch = None
    if cache_path.parts[-3:] == ("octo", "v1", "400"):
        raw_root = cache_path.parents[2] / "GakuLoader/plugins/GakuStage.Assets/OctoRaw"
        raw_caches.insert(0, raw_root / "raw")
        if (args.fetch_missing or args.timeline == "tln_live_all-004") and not args.local_only and not args.raw_cache:
            fetch = downloader["DownloadCache"](raw_root).fetch
    with sqlite3.connect(args.catalog.resolve().as_uri() + "?mode=ro", uri=True) as database:
        timeline = read_source(database, cache_path, args.timeline, unmask, raw_caches, fetch)
        audio = read_source(database, cache_path, args.audio_resource, unmask, raw_caches, fetch)
    output = io.BytesIO()
    render_song(timeline, audio, args.duration, output, args.vocal_override)
    sys.stdout.buffer.write(output.getbuffer())


if __name__ == "__main__":
    main()
