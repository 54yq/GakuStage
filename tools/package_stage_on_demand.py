"""Assemble an offline-built, first-use Stage ZIP without generated timeline files."""
from pathlib import Path
from stage_licenses import license_files, check_licenses
import hashlib
import json
import sys
from zipfile import ZipFile, ZIP_DEFLATED
from stage_resources import Library, NAME
from stage_ui_resources import panel_files, track_copies

RUNTIME = """
AudioRecipes.json
NativeAudio.json
StageOctoObjects.tsv
Assets/env_3d_live_audition-00-00-noon-venue-effects.bundle
Assets/env_3d_live_courtyard-00-00-noon-venue-effects.bundle
Assets/gakustage_face_mot_live_chr_cmmn_all-008_00_in.bundle
Assets/gakustage_face_mot_live_chr_cmmn_all-008_00_in_vocal.bundle
Assets/gakustage_no_tongue_mot_live_chr_jsna_jsna-004_00_in.bundle
Assets/gakustage_rig_mog_live_chr_jsna_jsna-006_00_in.bundle
Assets/gakustage_rig_mog_live_chr_jsna_jsna-006_01_in.bundle
Assets/gkamsZHFontMIX.otf
Assets/mog_live_chr_cmmn_all-018-change_01_in-stage-props.bundle
Assets/sky_cloud_nature-cloud-00.bundle
Prepare/LICENSE-lz4.txt
Prepare/LICENSE-zstd.txt
Prepare/LICENSE.txt
Prepare/_ctypes.pyd
Prepare/libffi-7.dll
Prepare/libzstd.dll
Prepare/lz4/__init__.py
Prepare/lz4/_version.cp39-win_amd64.pyd
Prepare/lz4/block/__init__.py
Prepare/lz4/block/_block.cp39-win_amd64.pyd
Prepare/lz4/version.py
Prepare/python.exe
Prepare/python39._pth
Prepare/python39.dll
Prepare/python39.zip
Prepare/requests.tsv
Prepare/timelines.zip
Prepare/vcruntime140.dll
Prepare/vcruntime140_1.dll
Prepare/versions.tsv
""".split()


def package(plugins, panel, dll, output):
    source = plugins / "GakuStage"
    with ZipFile(source / "Prepare/timelines.zip") as patches:
        targets = json.loads(patches.read("targets.json"))
    library = Library(source / "Assets")
    from stage_ffmpeg import ffmpeg_files
    files = ffmpeg_files()
    from stage_audio_payload import audio_files
    files.update(audio_files())
    overrides = {}
    for rel in RUNTIME:
        path = source / rel
        if rel == "StageOctoObjects.tsv":
            files["GakuStage/" + rel] = Path(__file__).resolve().parents[1] / "data/stage_octo_objects.tsv"
            continue
        if not path.is_file() or path.is_symlink() or not path.resolve().is_relative_to(source.resolve()):
            raise ValueError(path)
        files['GakuStage/'+rel] = path
    for path in library.assets.glob('*-vocal-*.performance.json'):
        name = path.relative_to(plugins).as_posix()
        if "-vocal-" in path.name and path.name.endswith(".performance.json"):
            parent = path.with_name(path.name.split("-vocal-")[0] + ".performance.json")
            base = json.loads(library.read(parent.name))
            profile = json.loads(path.read_bytes())
            patch = {k: v for k, v in profile.items() if k not in base or base[k] != v}
            if patch.keys() <= {"audio", "vocalResource", "vocalFaceChoices", "performanceVersion"} and base | patch == profile:
                patch["stage"] = base["stage"]
                key = name.removesuffix(".performance.json") + ".vocal.json"
                overrides[key] = json.dumps(patch, ensure_ascii=False, separators=(",", ":")).encode()
                continue
        raise ValueError(f'Cannot compact profile {path}')
    # Do not re-include expanded vocal profiles alongside their patches.
    patches = {Path(key).name: data for key,data in overrides.items()}
    overrides = {"GakuStage/Assets/"+NAME: library.build(patches)}
    for script in ("stage_resources.py", "stage_prepare_worker.py", "stage_ui_resources.py",
                   "stage_cache_package.py", "stage_asset_store.py", "stage_timeline_delta.py", "stage_native_layout.py"):
        files["GakuStage/Prepare/"+script] = Path(__file__).with_name(script)
    if not list(track_copies(panel)):
        raise ValueError("Missing track data")
    files["GakuStage/UI/native_performance_versions.json"] = source/"UI/native_performance_versions.json"
    for path in panel_files(panel):
        if path.is_file():
            files["GakuStage/UI/" + path.relative_to(panel).as_posix()] = path
    files["GakuStage/Prepare/stage_legacy_cleanup.py"] = Path(__file__).with_name("stage_legacy_cleanup.py")
    files["GakuStage/Prepare/legacy-1.4.0.json"] = Path(__file__).resolve().parents[1] / "data/legacy-1.4.0.json"
    files["GakuStage.dll"] = dll
    files.update(license_files())
    versions = (source / "Prepare/versions.tsv").read_text("utf-8-sig").splitlines()
    expected = {row.split("\t")[0]: row.split("\t")[1] for row in versions if row and not row.startswith("#")}
    if not targets or expected != {key: meta["sha256"] for key, meta in targets.items()}:
        raise ValueError("Timeline targets disagree with versions.tsv")
    if "GakuStage/UI/index.html" not in files:
        raise ValueError("Missing Stage panel")
    if output.exists():
        raise FileExistsError(output)
    from tempfile import TemporaryDirectory
    with TemporaryDirectory(dir=output.parent) as temp:
        partial = Path(temp) / output.name
        write_checked_zip(partial, files, overrides)
        partial.rename(output)
    print(len(files), len(overrides), output.stat().st_size, hashlib.sha256(output.read_bytes()).hexdigest())


def write_checked_zip(partial, files, overrides):
    with ZipFile(partial, "x", ZIP_DEFLATED, compresslevel=6) as z:
        for name, data in sorted(overrides.items()):
            z.writestr(name, data)
        for name, path in sorted(files.items()):
            z.write(path, name)
    with ZipFile(partial) as z:
        check_licenses(z)
        assert len(z.namelist()) == len(files) + len(overrides)
        for name, data in overrides.items():
            if z.read(name) != data:
                raise ValueError(name)
        for name, path in files.items():
            if z.read(name) != path.read_bytes():
                raise ValueError(name)
    from cri_marker_audit import check_package
    check_package(partial)


if __name__ == "__main__":
    package(*(Path(a).resolve() for a in sys.argv[1:]))
