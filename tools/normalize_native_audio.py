"""Measure Stage's authored BGM windows with the installed Prepare runtime.

Run with GakuStage/Prepare/python.exe -B -X utf8 and the game directory.
The optional --apply writes the shared playback/export index after a full scan.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess
import zlib

TARGET = -14.2
TOLERANCE = 1.5


def adjusted(recipe, lufs):
    original = recipe.get("authoredGain", recipe["gain"])
    result = dict(recipe)
    result.pop("authoredGain", None)
    result["gain"] = original
    if lufs > TARGET + TOLERANCE:
        result["authoredGain"] = original
        result["gain"] = round(original * 10 ** ((TARGET - lufs) / 20), 8)
    return result


def measure(game, root, setup, recipe):
    import stage_offline_audio as audio
    bank, samples = audio.parse_bank(audio.read_cache(game, root, recipe))
    start = round(audio.HZ * recipe["clipIn"])
    end = min(samples, start + round(audio.HZ * recipe["duration"]))
    gain = recipe.get("authoredGain", recipe["gain"])
    if not 0 <= start < end or not 0 <= gain <= 1:
        raise ValueError("invalid authored audio window")
    filters = (f"atrim=start_sample={start}:end_sample={end},asetpts=N/SR/TB,"
               f"volume={gain},ebur128=framelog=verbose")
    process = subprocess.run(
        [root/"Tools/FFmpeg/ffmpeg.exe", "-nostdin", "-hide_banner", "-nostats",
         "-xerror", "-f", "ogg", "-i", "pipe:0", "-af", filters, "-f", "null", "-"],
        input=b"".join(audio.ogg(bank, samples, setup)), stderr=subprocess.PIPE,
        check=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
    readings = re.findall(rb"\bI:\s+(-?\d+\.\d+) LUFS", process.stderr)
    if not readings:
        raise ValueError("missing integrated loudness")
    return float(readings[-1])


def main():
    import stage_offline_audio as audio
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--index", type=Path, default=Path(__file__).resolve().parents[1]/"data/native_audio_index.json")
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    root = args.game / "GakuLoader/plugins/GakuStage"
    setup = (root/"Tools/AudioDecoder/9650d164.bin").read_bytes()
    if zlib.crc32(setup) != audio.BOOK:
        raise ValueError("invalid Vorbis setup")
    raw = args.index.read_bytes()
    index = json.loads(raw)

    def scan(key):
        try:
            return measure(args.game, root, setup, index[key])
        except Exception as exc:
            raise RuntimeError(f"cannot measure {key}: {exc}") from exc

    with ThreadPoolExecutor(max_workers=4) as pool:
        for key, level in zip(index, pool.map(scan, index)):
            index[key] = adjusted(index[key], level)
            print(key, level, index[key]["gain"], sep="\t", flush=True)
    if args.apply:
        if args.index.read_bytes() != raw:
            raise RuntimeError("index changed during scan")
        tmp = args.index.with_suffix(".loudness.tmp")
        with tmp.open("xb") as output:
            output.write((json.dumps(index, separators=(",", ":")) + "\n").encode())
        tmp.replace(args.index)


if __name__ == "__main__":
    main()
