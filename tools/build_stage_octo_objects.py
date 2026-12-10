import argparse
import re
import sqlite3
from pathlib import Path
from zipfile import ZipFile


def main():
    parser = argparse.ArgumentParser(description="Index CDN objects referenced by stage Octo sidecars.")
    parser.add_argument("catalog", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("assets", type=Path, nargs="+")
    args = parser.parse_args()
    required = set()
    def add_sidecar(contents):
        for line in contents.splitlines():
            name, relative, size, _ = line.split()
            if not relative.startswith("local:"):
                required.add((name.removesuffix(".bundle"), relative.rsplit("/", 1)[-1].lower(), int(size)))

    for root in args.assets:
        if root.is_file():
            with ZipFile(root) as archive:
                for name in archive.namelist():
                    if name.endswith(".bundle.octo.tsv"):
                        add_sidecar(archive.read(name).decode("utf-8-sig"))
        else:
            for sidecar in root.rglob("*.bundle.octo.tsv"):
                add_sidecar(sidecar.read_text(encoding="utf-8-sig"))
    if not required:
        raise SystemExit("No game cache entries in the supplied sidecars")
    objects = {}
    with sqlite3.connect(args.catalog.resolve().as_uri() + "?mode=ro", uri=True) as database:
        for name, digest, size in sorted(required):
            rows = database.execute(
                "SELECT DISTINCT object_name FROM entries WHERE section=2 AND name=? AND md5=? AND size=?",
                (name, digest, size),
            )
            for (object_name,) in rows:
                if not object_name or not re.fullmatch(r"[A-Za-z0-9_-]+", object_name):
                    continue
                previous = objects.setdefault(digest, object_name)
                if previous != object_name:
                    # Both keys refer to the same bytes. Choose one deterministically.
                    objects[digest] = min(previous, object_name)
    missing = {digest for _, digest, _ in required} - objects.keys()
    if missing:
        raise SystemExit(f"No CDN object for {len(missing)} hashes: {', '.join(sorted(missing))}")
    args.output.write_text("".join(f"{digest}\t{obj}\n" for digest, obj in sorted(objects.items())),
                           encoding="ascii", newline="\n")
    print(f"Indexed {len(objects)} CDN objects")


if __name__ == "__main__":
    main()
