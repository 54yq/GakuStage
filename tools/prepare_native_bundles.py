"""Prepare streamed Live scenes and their dependencies from the local Octo cache."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import sqlite3
import sys


PROJECT = Path(__file__).resolve().parents[1]
WORKSPACE = PROJECT.parents[2]
CATALOG = WORKSPACE / "Gakumas-Resource-Downloader/data/catalog.sqlite3"
INVENTORY = WORKSPACE / "GakuActors/docs/research/native-motion-and-live/inventory.py"


def prepare(stage, cache, output, entries, unmask):
    by_name = {entry[1]: entry[0] for entry in entries.values()}
    root = by_name[stage]
    ordered = {}

    def visit(entry_id):
        if entry_id in ordered:
            return
        _, name, digest, dependencies = entries[entry_id]
        for dependency in dependencies:
            visit(dependency)
        folder = f"A{entry_id}".encode("ascii").hex().upper()
        path = cache / str(entry_id % 10) / folder / digest
        if not path.is_file():
            path = cache / ("A" + digest)
        if not path.is_file():
            raise FileNotFoundError(f"{stage}: missing cached dependency {name}")
        ordered[entry_id] = (name, digest, path)

    visit(root)
    for name, digest, path in ordered.values():
        raw = path.read_bytes()
        if hashlib.md5(raw).hexdigest() != digest:
            raise ValueError(f"Cache hash mismatch: {name}")
        data = unmask(raw, name)
        output.mkdir(parents=True, exist_ok=True)
        (output / (name + ".bundle")).write_bytes(data)
    names = [name + ".bundle" for entry_id, (name, _, _) in ordered.items() if entry_id != root]
    (output / (stage + ".bundle.deps")).write_text("\n".join(names) + "\n", encoding="utf-8")
    print(f"{stage}: staged scene and {len(names)} dependencies")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", required=True, type=Path, help="Path to octo/v1/400")
    parser.add_argument("--output", type=Path, default=PROJECT / "build/GakuStage.Assets")
    parser.add_argument("stages", nargs="+")
    args = parser.parse_args()
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as db:
        entries = {
            entry_id: (entry_id, name, digest, json.loads(deps or "[]"))
            for entry_id, name, digest, deps in db.execute(
                "SELECT id, name, md5, dependencies FROM entries WHERE section=2"
            )
        }
    success = True
    for stage in args.stages:
        try:
            prepare(stage, args.cache, args.output, entries, unmask)
        except (KeyError, OSError, ValueError) as exc:
            print(exc, file=sys.stderr)
            success = False
    return 0 if success else 1


if __name__ == "__main__":
    raise SystemExit(main())
