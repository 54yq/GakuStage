"""Restore verified Octo originals omitted from historical Stage packages."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile

from prepared_bundle_source import bundle_input

INDEX = ".octo-sources.json"


def read_index(assets):
    manifest = assets / INDEX
    return json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else {}


def bundle_filename(name):
    filename = Path(name)
    if filename.name != name or filename.suffix.lower() != ".bundle":
        raise ValueError(f"Invalid Stage bundle name: {name}")
    return filename


def original_bundle(name, entry, game_root=None):
    filename = bundle_filename(name)
    data = bundle_input({"id": filename.stem, "path": entry["original"], "octoMd5": entry["octoMd5"]}, game_root)
    if len(data) != entry["bytes"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
        raise ValueError(f"Rebuilt Stage bundle differs: {name}")
    return data


def stage_bundle_input(path, game_root=None):
    if path.is_file():
        return str(path)
    entry = read_index(path.parent).get(path.name)
    if entry is None:
        raise FileNotFoundError(path)
    return original_bundle(path.name, entry, game_root)


def restore(assets, game_root):
    count = 0
    for name, entry in read_index(assets).items():
        target = assets / bundle_filename(name)
        if target.is_file():
            if hashlib.sha256(target.read_bytes()).hexdigest() != entry["sha256"]:
                raise ValueError(f"Existing Stage bundle differs: {target}")
            continue
        data = original_bundle(name, entry, game_root)
        with tempfile.NamedTemporaryFile(dir=assets, delete=False) as stream:
            stream.write(data)
            temp = Path(stream.name)
        try:
            os.rename(temp, target)
        finally:
            temp.unlink(missing_ok=True)
        count += 1
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Historical GakuStage.Assets directory")
    parser.add_argument("--game-root", type=Path, help="Game directory containing octo/v1/400")
    args = parser.parse_args()
    if not (args.assets / INDEX).is_file():
        parser.error(f"No {INDEX} in {args.assets}")
    print(f"Restored {restore(args.assets, args.game_root)} original bundles")
