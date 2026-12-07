"""Install one catalogued native scene and its dependencies into Stage's asset directory."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import re
import sqlite3
import sys
import time
import urllib.request

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", required=True)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--result", required=True, type=Path)
    parser.add_argument("--game-cache", type=Path)
    parser.add_argument("--source-cache", action="append", type=Path, default=[],
                        help="Read verified original files from these seed raw-cache directories.")
    args = parser.parse_args()
    state = {"status": "working", "done": 0, "total": 0}

    def report(**changes):
        state.update(changes)
        temp = args.result.with_suffix(".tmp")
        temp.write_text(json.dumps(state, ensure_ascii=True), encoding="utf-8")
        for attempt in range(10):
            try:
                temp.replace(args.result)
                break
            except PermissionError:
                if attempt == 9:
                    raise
                time.sleep(0.03)

    try:
        preparation = runpy.run_path(str(ROOT / "tools/prepare_native_bundles.py"))
        downloader = runpy.run_path(str(preparation["WORKSPACE"] / "Gakumas-Resource-Downloader/downloads.py"))
        cdn = None
        open_url = urllib.request.build_opener(urllib.request.ProxyHandler({})).open
        cache = args.game_cache or args.output.parents[2] / "octo/v1/400"
        with sqlite3.connect(preparation["CATALOG"].as_uri() + "?mode=ro", uri=True) as db:
            db.row_factory = sqlite3.Row
            rows = {row["id"]: dict(row) for row in db.execute(
                "SELECT id,name,size,md5,object_name,dependencies FROM entries WHERE section=2"
            )}
        root = next(i for i, row in rows.items() if row["name"] == args.stage and args.stage.startswith("env_3d_live_"))
        ordered = {}

        def visit(key):
            if key in ordered:
                return
            row = rows[key]
            for dependency in json.loads(row["dependencies"] or "[]"):
                visit(dependency)
            ordered[key] = row

        visit(root)
        args.output.mkdir(parents=True, exist_ok=True)
        report(total=len(ordered))
        indexed = []
        game_hits = raw_added = legacy = 0
        for number, (key, row) in enumerate(ordered.items(), 1):
            digest, name = row["md5"], row["name"]
            if not re.fullmatch(r"[0-9a-f]{32}", digest or "") or not re.fullmatch(r"[a-zA-Z0-9_-]+", name):
                raise ValueError("无效资源清单条目：" + name)
            file = args.output / (name + ".bundle")
            directory = f"A{key}".encode("ascii").hex().upper()
            source = None
            raw = None
            for candidate in (cache / str(key % 10) / directory / digest, cache / ("A" + digest)):
                if candidate.is_file() and candidate.stat().st_size == row["size"]:
                    data = candidate.read_bytes()
                    if hashlib.md5(data).hexdigest() == digest:
                        source, raw = candidate, data
                        break
            if source is not None:
                decoded = downloader["unmask_bundle"](raw, name)
                if not decoded.startswith(b"UnityFS"):
                    raise ValueError("游戏缓存包格式不受支持：" + name)
                if not file.is_file() or file.read_bytes() == decoded:
                    mode = "" if raw.startswith(b"UnityFS") else "masked:"
                    indexed.append(f"{file.name}\t{mode}{source.relative_to(cache).as_posix()}\t"
                                   f"{len(raw)}\t{hashlib.sha256(raw).hexdigest()}\n")
                    game_hits += 1
                else:
                    legacy += 1
            elif file.is_file():
                # Keep an existing prepared fallback, including older custom bundles.
                legacy += 1
            else:
                if cdn is None:
                    cdn = downloader["DownloadCache"](args.output / "OctoRaw")
                existed = cdn.valid(row)
                if not existed:
                    for seed in args.source_cache:
                        candidate = seed / digest
                        if candidate.is_file() and candidate.stat().st_size == row["size"]:
                            data = candidate.read_bytes()
                            if hashlib.md5(data).hexdigest() == digest:
                                target = cdn.path(row)
                                target.parent.mkdir(parents=True, exist_ok=True)
                                temp = target.with_suffix(".seed-part")
                                temp.write_bytes(data)
                                temp.replace(target)
                                break
                local, _ = cdn.fetch(row, open_url=open_url)
                raw = local.read_bytes()
                if not downloader["unmask_bundle"](raw, name).startswith(b"UnityFS"):
                    raise ValueError("原始补充包格式不受支持：" + name)
                mode = "" if raw.startswith(b"UnityFS") else "masked:"
                indexed.append(f"{file.name}\tlocal:{mode}{digest}\t{len(raw)}\t{hashlib.sha256(raw).hexdigest()}\n")
                raw_added += 0 if existed else len(raw)
            report(done=number)
        manifest = args.output / (args.stage + ".bundle.deps")
        temp = manifest.with_suffix(".tmp")
        temp.write_text("".join(row["name"] + ".bundle\n" for key, row in ordered.items() if key != root), encoding="utf-8")
        temp.replace(manifest)
        index = args.output / (args.stage + ".bundle.octo.tsv")
        temp = index.with_suffix(".tmp")
        temp.write_text("".join(indexed), encoding="ascii")
        temp.replace(index)
        report(status="ready", cached=len(indexed), gameCacheHits=game_hits, localOriginalBytesAdded=raw_added,
               materialized=0, legacyFallbacks=legacy)
        return 0
    except (OSError, ValueError, StopIteration, KeyError) as error:
        report(status="failed", message=str(error) or "舞台不在本地资源清单中")
        return 1


if __name__ == "__main__":
    sys.exit(main())
