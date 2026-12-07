"""Inventory the local Live catalog and inspect cached timelines without staging game files."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import runpy
import sqlite3

from native_stage_import import inspect_master, read_master
from prepare_native_bundles import CATALOG, PROJECT, WORKSPACE
from restore_old_stage_originals import read_index


def rows_from_catalog():
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as database:
        return {
            key: {"name": name, "size": size, "md5": digest, "children": json.loads(children or "[]")}
            for key, name, size, digest, children in database.execute(
                "SELECT id,name,size,md5,dependencies FROM entries WHERE section=2"
            )
        }


def dependency_closure(root, rows):
    dependencies = set()
    pending = list(rows[root]["children"])
    while pending:
        key = pending.pop()
        if key in dependencies:
            continue
        if key not in rows:
            raise KeyError(f"Dependency {key} is absent from section 2")
        dependencies.add(key)
        pending.extend(rows[key]["children"])
    dependencies.discard(root)
    return dependencies


def local_source(key, row, cache, prepared, raw_caches=()):
    filename = row["name"] + ".bundle"
    for directory in prepared:
        path = directory / filename
        if path.is_file():
            return ("prepared", path)
    digest = row["md5"]
    if not digest:
        return None
    directory = f"A{key}".encode("ascii").hex().upper()
    paths = [cache / str(key % 10) / directory / digest, cache / ("A" + digest)]
    paths.extend(folder / digest for folder in raw_caches)
    for path in paths:
        if path.is_file() and path.stat().st_size == row["size"]:
            return ("octo", path)
    for directory in prepared:
        archived = read_index(directory).get(filename)
        if archived and archived["octoMd5"] == digest:
            path = Path(archived["original"])
            if path.is_file() and path.stat().st_size == row["size"]:
                return ("octo", path)
    return None


def inspect_timeline(row, source, unmask):
    import UnityPy

    origin, path = source
    if origin == "octo":
        raw = path.read_bytes()
        if hashlib.md5(raw).hexdigest() != row["md5"]:
            raise ValueError("Octo MD5 did not match the current catalog")
        environment = UnityPy.load(unmask(raw, row["name"]))
    else:
        environment = UnityPy.load(str(path))
    master = read_master(environment)
    directors = inspect_master(master, include_clip_details=False)
    windows = [
        {"director": name, **window}
        for name, entry in directors.items()
        for window in entry["windows"]
        if len(entry["windows"]) != 1 or window["start"] != 0
        or window["clipIn"] != 0 or window["timeScale"] != 1
    ]

    def summarize(track):
        return {
            **{key: track[key] for key in ("name", "pathId", "type", "clipTypes", "target",
                                          "targetType", "bindingComponent", "muted")},
            "clipCount": sum(track["clipTypes"].values()),
            "markerCount": len(track["markers"]),
            "children": [summarize(child) for child in track["children"]],
        }

    for entry in directors.values():
        entry["tracks"] = [summarize(track) for track in entry["tracks"]]
    return {"directors": directors, "remappedWindows": windows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--raw-cache", action="append", type=Path, default=[])
    args = parser.parse_args()
    import UnityPy
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"

    rows = rows_from_catalog()
    index = {row["name"]: key for key, row in rows.items()}
    stages = json.loads((PROJECT / "data/native_live_stages.json").read_text(encoding="utf-8"))["stages"]
    prepared = (
        PROJECT / "build/jsna006-timeline-audit/prepared",
        PROJECT / "build/internal-library/GakuStage.Assets",
    )
    # Reuse the same local bundle decoder. No fetch is performed by the audit.
    unmask = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    by_timeline = {}
    for stage in stages:
        if stage["timelineAssetKey"]:
            by_timeline.setdefault(stage["timelineAssetKey"], []).append(stage["id"])

    available = {key: local_source(key, row, args.cache, prepared, args.raw_cache) for key, row in rows.items()
                 if row["name"].startswith("tln_live_")}
    timelines = []
    for key in sorted(available, key=lambda value: rows[value]["name"]):
        row = rows[key]
        name = row["name"]
        entry = {"id": name, "catalogStageIds": by_timeline.get(name, []), "status": "timeline_missing"}
        try:
            dependencies = dependency_closure(key, rows)
            names = sorted(rows[dep]["name"] for dep in dependencies)
            entry["sourceStageHints"] = sorted(
                stage["id"] for stage in stages
                if stage["id"] in names or "crw_layout_" + stage["id"] in names
            )
            entry["missingDependencies"] = [
                rows[dep]["name"] for dep in sorted(dependencies)
                if not local_source(dep, rows[dep], args.cache, prepared, args.raw_cache)
            ]
            if available[key]:
                entry["source"] = str(available[key][1])
                entry["inspection"] = inspect_timeline(row, available[key], unmask)
                entry["status"] = "timeline_audited"
        except Exception as error:
            # A malformed or unsupported archive must be reported without dropping the other Lives.
            entry["status"] = "timeline_unresolved"
            entry["error"] = f"{type(error).__name__}: {error}"
        timelines.append(entry)

    archived_environments = read_index(prepared[1])
    report = {
        "summary": {"stageCatalog": len(stages),
                    "preparedEnvironments": sum(
                        ((prepared[1] / (stage["id"] + ".bundle")).is_file()
                         or stage["id"] + ".bundle" in archived_environments) for stage in stages),
                    "catalogTimelineAssociations": len(by_timeline), "catalogTimelines": len(timelines),
                    "timelineStatus": dict(Counter(entry["status"] for entry in timelines))},
        "stages": [{**stage, "inResourceCatalog": stage["id"] in index} for stage in stages],
        "timelines": timelines,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps(report["summary"], ensure_ascii=True))


if __name__ == "__main__":
    main()
