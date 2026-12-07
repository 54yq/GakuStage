"""Index byte-identical Octo resources for installed photography stages."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import runpy
import sqlite3

from prepare_native_bundles import CATALOG, WORKSPACE


def match_bundle(installed, cache, database, unmask, include_masked):
    if installed.suffix != ".bundle" or not installed.is_file():
        return None
    size = installed.stat().st_size
    rows = database.execute(
        "SELECT id, md5 FROM entries WHERE section=2 AND name=? AND size=? AND length(md5)=32",
        (installed.stem, size),
    )
    for key, md5 in rows:
        key = int(key)
        part = f"A{key}".encode("ascii").hex().upper()
        for candidate in (cache / str(key % 10) / part / md5, cache / ("A" + md5)):
            if not candidate.is_file() or candidate.stat().st_size != size:
                continue
            raw = candidate.read_bytes()
            masked = not raw.startswith(b"UnityFS")
            if masked and not include_masked:
                continue
            if hashlib.md5(raw).hexdigest() != md5:
                continue
            try:
                decoded = unmask(raw, installed.stem) if masked else raw
            except ValueError:
                continue
            if not decoded.startswith(b"UnityFS") or decoded != installed.read_bytes():
                continue
            return {
                "path": candidate.relative_to(cache).as_posix(),
                "bytes": size,
                "sha256": hashlib.sha256(raw).hexdigest(),
                "masked": masked,
            }
    return None


def write_index(path, names, matches):
    with path.open("w", encoding="ascii", newline="\n") as stream:
        for name in names:
            item = matches.get(name)
            if item is None:
                continue
            prefix = "masked:" if item["masked"] else ""
            stream.write(f'{name}\t{prefix}{item["path"]}\t{item["bytes"]}\t{item["sha256"]}\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("stage", help='Environment name, or "all" for every installed internal environment.')
    parser.add_argument("output", type=Path, help="Index file for one stage, or an output directory for all.")
    parser.add_argument("--include-masked", action="store_true")
    parser.add_argument("--timeline-dependencies", action="store_true",
                        help="Index dependencies only, keeping the generated timeline bundle local.")
    args = parser.parse_args()
    unmask = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    assets = args.game / "GakuLoader/plugins/GakuStage.Assets"
    cache = args.game / "octo/v1/400"
    manifests = {}
    owners = defaultdict(list)
    for manifest in sorted(assets.glob("*.bundle.deps")):
        names = manifest.read_text(encoding="utf-8-sig").splitlines()
        names = list(dict.fromkeys(name for name in names if name and Path(name).name == name))
        root = manifest.name.removesuffix(".deps")
        manifests[root] = names
        for name in names:
            owners[name].append(root)

    batch = args.stage == "all"
    if batch and args.timeline_dependencies:
        roots = [name for name in manifests if name.endswith(("-stage-timeline.bundle", "-stage-performance.bundle"))]
    elif batch:
        roots = [name for name in manifests
                 if name.startswith("env_3d_live_") and not name.endswith("-stage-timeline.bundle")]
    else:
        roots = [args.stage + ".bundle"]
    if batch:
        args.output.mkdir(parents=True, exist_ok=True)
    names_by_root = {
        root: manifests[root] if args.timeline_dependencies else [*manifests[root], root]
        for root in roots
    }
    names = sorted({name for dependencies in names_by_root.values() for name in dependencies})
    matches = {}
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as database:
        for name in names:
            result = match_bundle(assets / name, cache, database, unmask, args.include_masked)
            if result is not None:
                matches[name] = result

    if not batch and not args.timeline_dependencies and roots[0] not in matches:
        raise SystemExit(f"Stage root did not match the local cache: {roots[0]}")
    stages = []
    for root in roots:
        dependencies = manifests[root]
        available = [name for name in dependencies if name in matches]
        index_written = root in matches or bool(available)
        if index_written:
            output = args.output / (root + ".octo.tsv") if batch else args.output
            write_index(output, names_by_root[root], matches)
        stage = root.removesuffix(".bundle")
        stages.append({
            "id": stage,
            "root": root,
            "cachedRoot": root in matches,
            "indexWritten": index_written,
            "rootReferencedBy": owners[root],
            "hasPerformance": (assets / (stage + ".performance.json")).is_file(),
            "cachedDependencies": available,
            "fallbackDependencies": [name for name in dependencies if name not in matches],
        })
    if batch:
        report = {
            "stages": stages,
            "matches": matches,
            "references": {name: owners[name] for name in names},
        }
        (args.output / "audit.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        group = "timeline packages" if args.timeline_dependencies else "environments"
        print(f"{len(stages)} {group}, {sum(s['cachedRoot'] for s in stages)} roots in Octo, "
              f"{len(matches)} matched bundles out of {len(names)} unique references")
    else:
        print(f"{len(matches)} of {len(names)} bundles indexed")


if __name__ == "__main__":
    main()
