"""Regression: a valid old ZIP may still have stale Live resources."""
import gzip
import json
from pathlib import Path
import tempfile
from zipfile import ZipFile

from stage_release_resources import check_resources, reference, sha


def catalog(songs):
    entries = {}
    data = bytearray()
    for key in songs:
        raw = json.dumps(dict(version=1, stage=key, tracks=[])).encode()
        frame = gzip.compress(raw)
        entries[key] = (16384 + len(data), len(frame), sha(raw))
        data.extend(frame)
    return json.dumps(dict(version=1, entries=entries)).encode().ljust(16384) + data


def main():
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        (root / "covers").mkdir()
        songs = ["env_3d_live_example", "env_3d_live_extra"]
        library = root / "StageResources.gsr"
        library.write_bytes(b"reviewed")
        (root / "covers/live.webp").write_bytes(b"updated")
        (root / "tracks.bin").write_bytes(catalog(songs))
        versions = json.dumps({songs[0]: [{"id": "singer"}]})
        (root / "native_performance_versions.json").write_text(versions)
        approval = root / "resource.json"
        sources = {"example_live":"img_general_live_music-char-example-001_true-end"}
        (root / "native_live_stages.json").write_text(json.dumps(dict(coverSources=sources)))
        approval.write_text(json.dumps(reference(library, root)))
        stages = [dict(id=s, timelineAssetKey="timeline") for s in songs]
        files = {"Assets/StageResources.gsr": library.read_bytes(),
                 "UI/native_live_stages.json": json.dumps(dict(stages=stages,coverSources=sources)),
                 "UI/native_performance_versions.json": versions,
                 "UI/tracks.bin": catalog(songs)}
        package = root / "package.zip"

        def verify(content):
            with ZipFile(package, "w") as z:
                for key, value in content.items():
                    z.writestr("GakuStage/" + key, value)
            check_resources(package, approval)

        verify(files)
        for key, old in (("Assets/StageResources.gsr", b"previous"),
                         ("UI/covers/live.webp", b"old"),
                         ("UI/native_performance_versions.json", "{}"),
                         ("UI/tracks.bin", catalog(songs[:-1])),
                         ("UI/native_live_stages.json", json.dumps(dict(stages=stages,coverSources={"old":"stale"}))),
                         ("UI/native_live_stages.json", json.dumps(dict(stages=stages[:-1],coverSources=sources)))):
            try:
                verify({**files, key: old})
            except ValueError:
                continue
            raise AssertionError(key)
        print("PASS old library, stale cover, missing singers, omitted track and changed catalog rejected")


if __name__ == "__main__":
    main()
