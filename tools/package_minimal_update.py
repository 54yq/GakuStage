import argparse
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


def main():
    parser = argparse.ArgumentParser(description="Build an updated minimal zip from the previous release and current binaries.")
    parser.add_argument("previous", type=Path)
    parser.add_argument("dll", type=Path)
    parser.add_argument("ui", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    index = Path(__file__).resolve().parents[1] / "data/native_audio_index.json"
    locations = {"GakuStage.Assets/": "GakuStage/Assets/",
                 "GakuStage.ExternalStage/": "GakuStage/ExternalStage/",
                 "GakuStage.UI/": "GakuStage/UI/"}
    with ZipFile(args.previous) as previous, ZipFile(args.output, "w", ZIP_DEFLATED, compresslevel=4) as out:
        for name in previous.namelist():
            if name in {"GakuStage.dll", "GakuStage.NativeAudio.json", "GakuStage.AudioCache.example.json"} or name.startswith("GakuStage.UI/assets/"):
                continue
            if name.startswith("GakuStage.UI/") and (args.ui / name.removeprefix("GakuStage.UI/")).is_file():
                continue
            for old, new in locations.items():
                if name.startswith(old):
                    out.writestr(new + name.removeprefix(old), previous.read(name))
                    break
        out.write(args.dll, "GakuStage.dll")
        out.write(index, "GakuStage/NativeAudio.json")
        for path in sorted(args.ui.rglob("*")):
            if path.is_file():
                out.write(path, "GakuStage/UI/" + path.relative_to(args.ui).as_posix())
    with ZipFile(args.output) as out:
        if bad := out.testzip():
            raise ValueError(f"Archive integrity check failed: {bad}")


if __name__ == "__main__":
    main()
