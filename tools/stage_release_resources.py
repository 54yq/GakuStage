"""Check the final archive against reviewed Live inputs, independent of the base ZIP."""
import hashlib
import json
from pathlib import Path
import sys
from zipfile import ZipFile

from stage_ui_resources import track_entries


APPROVED = Path(__file__).resolve().parents[1] / "data/release_resources.json"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def group(entries):
    return sha(json.dumps(entries, sort_keys=True, separators=(",", ":")).encode())


def fingerprints(library, tracks, covers, versions):
    # Hash decoded track members so a gzip implementation change is harmless.
    return {"library": sha(library),
            "liveTracks": group({key: digest for key, _, digest in track_entries(tracks)}),
            "versions": group(json.loads(versions)),
            "covers": group(covers)}


def reference(library, ui):
    with (ui / "tracks.bin").open("rb") as tracks:
        covers = json.loads((ui / "native_live_stages.json").read_bytes())["coverSources"]
        return fingerprints(library.read_bytes(), tracks, covers,
                            (ui / "native_performance_versions.json").read_bytes())


def check_resources(package, approval=APPROVED):
    expected = json.loads(approval.read_bytes())
    with ZipFile(package) as archive:
        names = archive.namelist()
        if len(set(n.casefold() for n in names)) != len(names):
            raise ValueError("Duplicate Stage package entries")
        if any(n.replace(chr(92), "/").casefold().startswith(("gakustage/ui/covers/","gakustage.ui/covers/")) for n in names):
            raise ValueError("Stage cover cache must not be packaged")
        catalog = json.loads(archive.read("GakuStage/UI/native_live_stages.json"))
        covers = catalog.get("coverSources")
        if not covers:
            raise ValueError("Missing Octo cover mappings")
        with archive.open("GakuStage/UI/tracks.bin") as tracks:
            actual = fingerprints(archive.read("GakuStage/Assets/StageResources.gsr"), tracks, covers,
                                  archive.read("GakuStage/UI/native_performance_versions.json"))
        if actual != expected:
            changed = [key for key in actual if actual[key] != expected.get(key)]
            raise ValueError("Review Stage release resources: " + ", ".join(changed))
        songs = {row["id"] for row in catalog["stages"] if row.get("timelineAssetKey")}
        with archive.open("GakuStage/UI/tracks.bin") as tracks:
            indexed = set(json.loads(tracks.read(16384))["entries"])
        if songs != indexed:
            raise ValueError("Live track catalog mismatch: " + ", ".join(sorted(songs ^ indexed)))
        print(f"Verified Live library, {len(songs)} track catalogs and {len(covers)} Octo cover mappings")


if __name__ == "__main__":
    if len(sys.argv) == 3:
        # Emit for manual review. Never approve a package by inspecting itself.
        print(json.dumps(reference(Path(sys.argv[1]), Path(sys.argv[2])), indent=2))
    elif len(sys.argv) == 2:
        check_resources(Path(sys.argv[1]))
    else:
        sys.exit("usage: stage_release_resources.py release.zip | StageResources.gsr UI")
