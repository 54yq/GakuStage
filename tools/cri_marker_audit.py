"""Build-only CRI checks. Read native tree references independently of the exporter."""
from collections import Counter
import math


def native_cuts(env):
    scripts = {o.read().m_ClassName for o in env.objects if o.type.name == "MonoScript"}
    if "CampusCriVideoPlayerTrack" not in scripts:
        if any(s.startswith("CampusCriVideo") and s.endswith("Marker") for s in scripts):
            raise ValueError("CRI marker without a recognized player track")
        return {}

    def refs(owner, pointers):
        for ptr in pointers:
            if ptr["m_FileID"]:
                raise ValueError(f"External CRI track reference: {ptr}")
            yield owner.assets_file.objects[ptr["m_PathID"]]

    def kind(obj):
        return obj.parse_monobehaviour_head().m_Script.read().m_ClassName

    result = {}

    def walk(parent, pointers, bindings):
        for track in refs(parent, pointers):
            tree = track.read_typetree()
            if tree.get("m_Muted"):
                continue
            walk(track, tree.get("m_Children", []), bindings)
            if kind(track) != "CampusCriVideoPlayerTrack" or not tree.get("m_Clips"):
                continue
            player = bindings[track.path_id].deref()
            movie = player.read_typetree()["movieName"]
            if movie in result:
                raise ValueError(f"Ambiguous CRI binding: {movie}")
            cuts = set()
            for marker in refs(track, tree.get("m_Markers", {}).get("m_Objects", [])):
                cls = kind(marker)
                if cls in ("CampusCriVideoSyncMarker", "CampusCriVideoResetMarker"):
                    t = marker.read_typetree()["m_Time"]
                    if not math.isfinite(t):
                        raise ValueError(f"{movie}: invalid native time {t}")
                    cuts.add(t)
                elif cls.startswith("CampusCriVideo") and cls.endswith("Marker"):
                    raise ValueError(f"{movie}: unhandled native marker {cls}")
            result[movie] = sorted(cuts)

    for obj in env.objects:
        if obj.type.name != "PlayableDirector":
            continue
        director = obj.read()
        if not director.m_PlayableAsset.m_PathID:
            continue
        bindings = {b.key.m_PathID: b.value for b in director.m_SceneBindings}
        if not any(b.value.m_PathID and b.value.type.name == "MonoBehaviour"
                   and kind(b.value.deref()) == "CampusTimelineCriVideoPlayer"
                   for b in director.m_SceneBindings):
            continue
        asset = director.m_PlayableAsset.deref()
        walk(asset, asset.read_typetree()["m_Tracks"], bindings)
    if not result:
        raise ValueError("CRI player track present but no active native binding resolved")
    return result


def verify_cuts(expected, profile, label):
    actual = {}
    for video in profile.get("nativeScreenSources", []):
        movie = video["movieName"]
        times = video.get("markers")
        if movie in actual or not isinstance(times, list) or any(
                type(t) not in (float, int) or not math.isfinite(t) for t in times):
            raise ValueError(f"{label}: duplicate video or invalid CRI markers for {movie}: {times}")
        actual[movie] = times
    errors = []
    for movie in sorted(expected.keys() | actual.keys()):
        if movie not in actual or movie not in expected:
            errors.append(f"{movie}: {'missing' if movie not in actual else 'extra'} video")
            continue
        native, built = Counter(expected[movie]), Counter(actual[movie])
        if native != built:
            errors.append(f"{movie}: missing seconds {sorted((native-built).elements())}, "
                          f"extra seconds {sorted((built-native).elements())}")
    if errors:
        raise ValueError(f"{label}: CRI sync mismatch: " + "; ".join(errors))
    return sum(map(len, expected.values()))


def audit_profiles(profiles, requests, game, corrected=None):
    """Use the exact Octo entries pinned by the package. Ending variants have no requests."""
    import hashlib
    import re
    import sys
    from pathlib import Path
    import UnityPy
    from prepared_bundle_source import WORKSPACE, decoder

    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    import os
    # Build-time read-only snapshot for rotated Octo entries. Always enforce
    # the package's original SHA-256 and size, including on the fallback path.
    snapshot = os.environ.get("GAKUSTAGE_AUDIT_OCTO_SNAPSHOT")
    pinned = {}
    for line in requests.splitlines():
        if not line.strip():
            continue
        _, target, source, relative, size, sha, *_ = line.split("\t")
        row = (source, relative, int(size), sha)
        if pinned.setdefault(target, row) != row:
            raise ValueError(f"Conflicting native inputs for {target}")
    catalog = None
    checked = {}
    total = videos = markers = 0
    for label, profile in profiles:
        target = profile["timeline"]
        if target not in checked:
            if corrected and target in corrected:
                checked[target] = native_cuts(UnityPy.load(corrected[target]))
            elif target in pinned:
                source, relative, size, sha = pinned[target]
                name = Path(source).stem
                if not re.fullmatch(r"[0-9]+/[0-9a-fA-F]+/[0-9a-f]{32}", relative):
                    raise ValueError(f"Invalid native path for {target}")
                path = game / "octo/v1/400" / relative
                if snapshot and not path.is_file():
                    path = Path(snapshot) / relative
                raw = path.read_bytes()
                if len(raw) != size or hashlib.sha256(raw).hexdigest() != sha:
                    raise ValueError(f"Native source mismatch: {path}")
            elif target.endswith("-stage-performance.bundle"):
                if catalog is None:
                    sys.path.insert(0, str(WORKSPACE / "Gakumas-Resource-Downloader"))
                    from catalog import decode_manifest
                    paths = (game / "octo/pdb/400").glob("*/octocacheevai")
                    latest = max((p for p in paths if p.parent.name.isdecimal()), key=lambda p: int(p.parent.name))
                    catalog = {r["name"]: r for r in decode_manifest(latest.read_bytes())["entries"]
                               if r["section"] == 2}
                name = target.removesuffix("-stage-performance.bundle")
                entry = catalog[name]
                rid = entry["id"]
                path = game / "octo/v1/400" / str(rid % 10) / f"A{rid}".encode().hex().upper() / entry["md5"]
                raw = path.read_bytes()
                if hashlib.md5(raw).hexdigest() != entry["md5"]:
                    raise ValueError(f"Native source mismatch: {path}")
            elif target.endswith("-venue-effects.bundle"):
                checked[target] = {}
            else:
                raise ValueError(f"{label}: no native source for {target}")
            if target not in checked:
                checked[target] = native_cuts(UnityPy.load(decoder()(raw, name)))
        expected = checked[target]
        markers += verify_cuts(expected, profile, label)
        videos += len(expected)
        total += 1
    missing = pinned.keys() - checked.keys()
    if missing:
        raise ValueError(f"Missing performance profiles for native timelines: {sorted(missing)}")
    if not total:
        raise ValueError("No performance profiles available for CRI audit")
    print(f"Verified native CRI: profiles={total} videos={videos} markers={markers}")
    return total, videos, markers


def verify_exam_binding(label, profile, selectors):
    """The request selects the performance. Several requests can share a Unity scene."""
    from exam_profiles import LOCATIONS, request_key
    key = label.removesuffix(".performance.json")
    if key not in LOCATIONS or LOCATIONS[key] != profile["stage"]:
        raise ValueError(f"{label}: unknown exam entry or mismatched scene")
    selector = request_key(key) + ".bundle"
    target = profile["timeline"]
    if target not in selectors.get(selector, ()):
        raise ValueError(f"{label}: no scene binding for {target} under {selector}")


def audit_archive(archive, game=None):
    """Check the assembled ZIP including loose overrides, before publishing it."""
    import json
    from tempfile import TemporaryDirectory
    from pathlib import Path
    from stage_resources import Library, NAME
    from prepared_bundle_source import PROJECT, WORKSPACE
    game = game or WORKSPACE.parent / "Normal/gakumas"
    prefix = "GakuStage/Assets/"
    with TemporaryDirectory(dir=PROJECT / "build") as temp:
        root = Path(temp)
        names = archive.namelist()
        if prefix + NAME in names:
            (root / NAME).write_bytes(archive.read(prefix + NAME))
        library = Library(root)
        installed = Library(game / "GakuLoader/plugins/GakuStage/Assets")
        library.dll = installed.zstd()
        if prefix + NAME in names:
            from stage_dependency_index import verify_package
            verify_package(archive, library)
        loose = {n[len(prefix):]: n for n in names
                 if n.startswith(prefix) and n.endswith(".performance.json")}
        def profiles():
            for key in sorted(set(library.keys()) | loose.keys()):
                if key.endswith(".performance.json"):
                    data = archive.read(loose[key]) if key in loose else library.read(key)
                    yield key, json.loads(data)
        corrected = {}
        if "GakuStage/Prepare/corrections.zip" in names:
            import io
            from zipfile import ZipFile
            from stage_corrections import restore
            from stage_dependency_index import verify_corrections
            objects = dict(line.split() for line in archive.read("GakuStage/StageOctoObjects.tsv").decode().splitlines())
            selectors = verify_corrections(archive, objects)
            with ZipFile(io.BytesIO(archive.read("GakuStage/Prepare/corrections.zip"))) as patches:
                records = json.loads(patches.read("targets.json"))
                for label, profile in profiles():
                    target = profile["timeline"]
                    # Legacy Live profiles can also have actor durations but use
                    # a pinned native timeline instead of the correction archive.
                    if target not in records or not profile.get("hifActorDuration"):
                        continue
                    verify_exam_binding(label, profile, selectors)
                    if target not in corrected:
                        corrected[target] = restore(target, records[target], patches, game/"octo/v1/400")
        return audit_profiles(profiles(), archive.read("GakuStage/Prepare/requests.tsv").decode("utf-8-sig"), game, corrected)


def check_package(path):
    """ZIP builders may use a Python installation without UnityPy."""
    import subprocess
    from prepared_bundle_source import WORKSPACE
    interpreter = WORKSPACE / "Gakumas-Resource-Downloader/.venv/Scripts/python.exe"
    subprocess.run([str(interpreter), "-B", __file__, str(path)], check=True)


if __name__ == "__main__":
    import sys
    from zipfile import ZipFile
    with ZipFile(sys.argv[1]) as archive:
        audit_archive(archive)
