import argparse
from pathlib import Path
from stage_audio_payload import check_exam_payload, is_legacy_exam_track
from stage_licenses import license_files, check_licenses
from zipfile import ZIP_DEFLATED, ZipFile


def main():
    parser = argparse.ArgumentParser(description="Build an updated minimal zip from the previous release and current binaries.")
    parser.add_argument("--exam", type=Path, help="Verified prepare_exam_stages output root")
    parser.add_argument("previous", type=Path)
    parser.add_argument("dll", type=Path)
    parser.add_argument("ui", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--asset", action="append", type=Path, default=[],
                        help="Include a file in GakuStage/Assets, replacing any old copy.")
    parser.add_argument("--prepare", type=Path, help="Updated timeline archive and matching indexes")
    parser.add_argument("--corrections", type=Path, help="Directory produced by build_corrections.py")
    args = parser.parse_args()
    replacements = {f"GakuStage/Assets/{path.name}": path for path in args.asset}
    check_exam_payload(replacements)
    if any(path.suffix.lower() == ".bundle" for path in args.asset):
        parser.error("Use --corrections instead of distributing raw bundles")
    if len(replacements) != len(args.asset):
        parser.error("asset filenames must be unique")
    if args.prepare:
        for name in ("timelines.zip", "versions.tsv", "requests.tsv"):
            replacements["GakuStage/Prepare/" + name] = args.prepare/name
    if args.corrections:
        for name in ("corrections.zip", "corrections.tsv"):
            replacements["GakuStage/Prepare/" + name] = args.corrections / name
    replacements.update(license_files())
    index = Path(__file__).resolve().parents[1] / "data/native_audio_index.json"
    from stage_ffmpeg import ffmpeg_files
    replacements.update(ffmpeg_files())
    from stage_audio_payload import audio_files
    replacements.update(audio_files())
    from stage_ui_resources import panel_files
    locations = {"GakuStage.Assets/": "GakuStage/Assets/",
                 "GakuStage.ExternalStage/": "GakuStage/ExternalStage/",
                 "GakuStage.UI/": "GakuStage/UI/"}
    from tempfile import TemporaryDirectory
    with TemporaryDirectory(dir=args.output.parent) as temp:
        if args.exam:
            from stage_exam_package import merge_exam
            index = merge_exam(args.previous, args.exam, Path(temp), index, replacements)
        partial = Path(temp) / args.output.name
        assemble(args, replacements, index, panel_files, locations, partial)
        from stage_release_resources import check_resources
        check_resources(partial)
        from cri_marker_audit import check_package
        check_package(partial)
        partial.replace(args.output)


def assemble(args, replacements, index, panel_files, locations, partial):
    # Updated exam selectors and reconstruction must ship with their worker.
    replacements = dict(replacements)
    for script in ("stage_corrections.py", "stage_ui_resources.py", "stage_update.py", "stage_timeline_delta.py"):
        replacements["GakuStage/Prepare/" + script] = Path(__file__).with_name(script)
    with ZipFile(args.previous) as previous, ZipFile(partial, "w", ZIP_DEFLATED, compresslevel=4) as out:
        for name in previous.namelist():
            target = name if name.startswith("GakuStage/") else next(
                (new + name.removeprefix(old) for old, new in locations.items() if name.startswith(old)), "")
            if (not target or target == "GakuStage/安装实例.md" or is_legacy_exam_track(target) or target.lower().endswith(".bundle") or target.casefold().startswith("gakustage/licenses/") or target in replacements or target.startswith("GakuStage/Tools/FFmpeg/")
                    or target in {"GakuStage.dll", "GakuStage/NativeAudio.json", "GakuStage/StageOctoObjects.tsv"}
                    or "/Generated/" in target
                    or target.casefold().startswith("gakustage/externalstage/")
                    or (target.endswith(".tracks.json") and (args.ui/"tracks.bin").exists())
                    or target.casefold().startswith(("gakustage/ui/assets/", "gakustage/ui/covers/"))):
                continue
            if target.startswith("GakuStage/UI/") and (args.ui / target.removeprefix("GakuStage/UI/")).is_file():
                continue
            out.writestr(target, previous.read(name))
        guide = Path(__file__).resolve().parents[1] / "docs/安装实例.md"
        version = (args.ui / "version.txt").read_text(encoding="utf-8").strip()
        guide_text = guide.read_text(encoding="utf-8").replace(
            "../README.md", f"https://github.com/54yq/GakuStage/blob/v{version}/README.md")
        out.writestr("GakuStage/安装实例.md", guide_text.encode("utf-8"))
        out.write(args.dll, "GakuStage.dll")
        out.write(index, "GakuStage/NativeAudio.json")
        out.write(index.with_name("stage_octo_objects.tsv"), "GakuStage/StageOctoObjects.tsv")
        for target, path in replacements.items():
            out.write(path, target)
        for path in sorted(panel_files(args.ui)):
            if path.is_file():
                out.write(path, "GakuStage/UI/" + path.relative_to(args.ui).as_posix())
    with ZipFile(partial) as out:
        check_exam_payload(out.namelist())
        check_licenses(out)
        if bad := out.testzip():
            raise ValueError(f"Archive integrity check failed: {bad}")


if __name__ == "__main__":
    main()
