"""Pinned Gyan Windows static distribution. Set GAKUSTAGE_FFMPEG_ROOT to the extracted full_build folder."""
import hashlib
import os
from pathlib import Path

CHECKSUMS = {
    "ffmpeg.exe": "4121B3BB9323BA39FF9D8E421B0AF35F9DAE78014A6E4FB724731444230C02A1",
    "LICENSE": "8CEB4B9EE5ADEDDE47B31E975C1D90C73AD27B6B165A1DCD80C7C545EB65B903",
    "README.txt": "853747B0059FA13E6FCA3FBCE132D60B542D0A38002E84C425820455FB59D745",
}


def ffmpeg_files():
    cache = Path(__file__).resolve().parents[1] / "build/dependencies/ffmpeg-5.1.2"
    root = Path(os.environ.get("GAKUSTAGE_FFMPEG_ROOT", cache))
    files = {}
    for name, expected in CHECKSUMS.items():
        path = root / name
        if name == "ffmpeg.exe" and not path.exists():
            path = root / "bin" / name
        if not path.is_file():
            raise FileNotFoundError(f"Missing {path}. Set GAKUSTAGE_FFMPEG_ROOT to ffmpeg-5.1.2-full_build")
        digest = hashlib.sha256()
        with path.open("rb") as handle:
            for block in iter(lambda: handle.read(1048576), b""):
                digest.update(block)
        if digest.hexdigest().upper() != expected:
            raise ValueError(f"Unexpected FFmpeg distribution file: {path}")
        files["GakuStage/Tools/FFmpeg/" + name] = path
    return files
