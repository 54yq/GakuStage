"""Fill an isolated cache with missing Live bundle resources from the local catalog."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path
import re
import runpy
import sqlite3

from audit_native_lives import dependency_closure, local_source
from build_native_live_batch import PREPARED
from prepare_native_bundles import CATALOG, PROJECT, WORKSPACE


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-cache", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--catalog-only", action="store_true")
    parser.add_argument("--vocal-editions", action="store_true",
                        help="Fetch native Live audio resources without fetching new timelines or scenes.")
    parser.add_argument("--face-editions", action="store_true",
                        help="Fetch character-specific face donors for the shared full-Live songs.")
    args = parser.parse_args()
    download = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))
    cache = download["DownloadCache"](args.output)
    raw = (cache.root / "raw", PROJECT / "build/internal-library/cdn-cache/raw",
           PROJECT / "build/native-live-batch/cdn-cache/raw",
           WORKSPACE / "Gakumas-Resource-Downloader/data/cache/raw")
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as db:
        db.row_factory = sqlite3.Row
        rows = {row["id"]: dict(row) for row in db.execute(
            "SELECT id,name,size,md5,object_name,dependencies FROM entries WHERE section=2")}
    for row in rows.values():
        row["children"] = json.loads(row["dependencies"] or "[]")
    catalog = json.loads((PROJECT / "data/native_live_stages.json").read_text(encoding="utf-8"))
    mapped = {stage["timelineAssetKey"] for stage in catalog["stages"]}
    roots = {key for key, row in rows.items() if row["name"].startswith("tln_live_")
             and (not args.catalog_only or row["name"] in mapped)}
    if args.vocal_editions or args.face_editions:
        keys = {key for key, row in rows.items() if
                (args.vocal_editions and row["name"].startswith("sud_music_live_")) or
                (args.face_editions and re.fullmatch(r"mot_live_chr_(?!cmmn_)[a-z0-9]+_all-\d+_00_in", row["name"]))}
    else:
        keys = roots.union(*(dependency_closure(key, rows) for key in roots))
    missing = {rows[key]["md5"]: rows[key] for key in keys
               if not local_source(key, rows[key], args.game_cache, PREPARED, raw)}
    print(f"{len(missing)} resources, {sum(row['size'] for row in missing.values())} bytes", flush=True)
    results = {}
    with ThreadPoolExecutor(max_workers=8) as executor:
        jobs = {executor.submit(cache.fetch, row): row for row in missing.values()}
        for job in as_completed(jobs):
            row = jobs[job]
            try:
                job.result()
                results[row["name"]] = "ready"
            except Exception as error:
                results[row["name"]] = f"{type(error).__name__}: {error}"
            if len(results) % 25 == 0 or len(results) == len(jobs):
                print(f"{len(results)}/{len(jobs)}, ready={list(results.values()).count('ready')}", flush=True)
    (cache.root / "download-results.json").write_text(json.dumps(results, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
