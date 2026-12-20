"""Run with python tools/test_stage_licenses.py."""
import tempfile
from pathlib import Path
from zipfile import ZipFile
from stage_licenses import check_licenses, license_files, ROOT

with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
    directory = Path(tmp)
    target = directory / "test.zip"
    files = license_files()
    for mode in ("valid", "duplicate", "missing", "corrupt", "external", "legacy"):
        with ZipFile(target, "w") as archive:
            if mode == "external":
                archive.writestr("GakuStage/ExternalStage/example.bundle", b"scene")
            if mode == "legacy":
                archive.writestr("GakuStage.ExternalStage/meni-shuki-rush.bundle", b"scene")
            for name, path in files.items():
                if name.endswith("/THIRD_PARTY_NOTICES.md"):
                    if mode == "missing":
                        continue
                    if mode == "duplicate":
                        archive.write(path, name.lower())
                    if mode == "corrupt":
                        archive.writestr(name, b"wrong")
                        continue
                archive.write(path, name)
        try:
            with ZipFile(target) as archive:
                check_licenses(archive)
        except ValueError:
            if mode == "valid":
                raise
        else:
            if mode != "valid":
                raise AssertionError(mode)
    try:
        license_files(directory)
    except ValueError:
        pass
    else:
        raise AssertionError("missing source files")
    print("Verified", len(files), "notices and six negative cases")

