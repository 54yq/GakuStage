"""Open prepared Unity bundles or decode their exact original Octo resource."""
from functools import cache
import hashlib
from pathlib import Path
import re
import runpy
import sqlite3

from prepare_native_bundles import CATALOG, PROJECT, WORKSPACE


@cache
def decoder():
    return runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]


@cache
def catalog_entry(name, digest):
    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as database:
        return database.execute(
            "SELECT id,size FROM entries WHERE section=2 AND name=? AND md5=?",
            (name, digest),
        ).fetchone()


def bundle_input(row, game_root=None):
    if "data" in row:
        return row["data"]
    path = Path(row["path"])
    digest = row.get("octoMd5")
    if not digest and path.is_file():
        return str(path)
    name = row["id"]
    if not digest:
        match = re.fullmatch(re.escape(name) + r"-([0-9a-f]{32})\.bundle", path.name)
        if not match or path.parent.name != "decoded":
            raise FileNotFoundError(path)
        digest = match[1]
    entry = catalog_entry(name, digest)
    if not entry:
        raise FileNotFoundError(f"Original Octo resource {name} ({digest}) is absent from the catalog")
    key, size = entry
    game = Path(game_root) if game_root else WORKSPACE.parent / "Normal/gakumas"
    octo = game / "octo/v1/400"
    folder = f"A{key}".encode("ascii").hex().upper()
    candidates = (
        octo / str(key % 10) / folder / digest,
        octo / ("A" + digest),
        path if "octoMd5" in row else octo / ("A" + digest),
        PROJECT / "build/native-live-batch/cdn-cache/raw" / digest,
        PROJECT / "build/internal-library/cdn-cache/raw" / digest,
    )
    for original in dict.fromkeys(candidates):
        if original.is_file() and original.stat().st_size == size:
            raw = original.read_bytes()
            if hashlib.md5(raw).hexdigest() == digest:
                return decoder()(raw, name)
    raise FileNotFoundError(f"No verified original for {name} ({digest})")
