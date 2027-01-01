"""Run via installed Prepare/python.exe -B -X utf8 with game and scan TSV."""
import io
import json
from pathlib import Path
import re
import runpy
import subprocess
import sys
import wave

import stage_offline_audio as installed

TOOLS = Path(__file__).resolve().parent
adjusted = runpy.run_path(str(TOOLS/"normalize_native_audio.py"))["adjusted"]


def verify_index(index, report, root):
    rows = [line.split("\t") for line in report.read_text().splitlines()]
    assert len(rows) == len(index) and {r[0] for r in rows} == index.keys()
    versions = json.loads((root/"UI/native_performance_versions.json").read_bytes())
    vocals = {key+"-"+v["id"] for key, choices in versions.items()
              for v in choices if v["id"].startswith("vocal-")}
    assert vocals == {key for key in index if "-vocal-" in key}
    for key, level, gain in rows:
        recipe = index[key]
        assert adjusted(recipe, float(level)) == recipe
        assert float(gain) == recipe["gain"]
        assert ("authoredGain" in recipe) == (float(level) > -12.7)
    base = {"gain": 0.5}
    assert adjusted(base, -12.7) == adjusted(base, -24) == base
    quiet = adjusted(base, -8.2)
    assert abs(quiet["gain"] - 0.250594) < 1e-6
    assert adjusted(quiet, -8.2) == quiet and adjusted(quiet, -14) == base
    print(len(rows), "windows,", len(vocals), "alternate vocals verified")


class Output(io.BytesIO):
    def __exit__(self, *args):
        pass


def render(worker, game, key, start, end, ffmpeg):
    parts = re.split(r"-(?=vocal-|ending-)", key, maxsplit=1)
    output = Output()
    worker.__globals__["open"] = lambda path, mode: output
    try:
        worker(game, parts[0], parts[1] if len(parts) > 1 else "default",
               start, end, "memory.wav", ffmpeg)
    finally:
        del worker.__globals__["open"]
    output.seek(0)
    with wave.open(output) as wav:
        assert wav.getparams()[:4] == (2, 2, 48000, round(48000*(end-start)))
        return wav.readframes(wav.getnframes())


def test(game, report):
    root = game/"GakuLoader/plugins/GakuStage"
    ffmpeg = root/"Tools/FFmpeg/ffmpeg.exe"
    candidate = (TOOLS.parent/"data/native_audio_index.json").read_bytes()
    index = json.loads(candidate)
    verify_index(index, report, root)
    worker = runpy.run_path(str(TOOLS/"stage_offline_audio.py"))["main"]
    # Exercise real selection and cache reads with the candidate index before installation.
    original = Path.read_bytes

    class CandidatePath(type(root)):
        def read_bytes(self):
            if self == root/"NativeAudio.json":
                return candidate
            return original(self)

    worker.__globals__["Path"] = CandidatePath
    for key, recipe in index.items():
        if "authoredGain" not in recipe:
            continue
        end = recipe["start"] + recipe["duration"]
        pcm = render(worker, game, key, 0, end, ffmpeg)
        result = subprocess.run([ffmpeg, "-hide_banner", "-nostats", "-f", "s16le",
                                 "-ar", "48000", "-ac", "2", "-i", "pipe:0",
                                 "-af", "ebur128=framelog=verbose", "-f", "null", "-"],
                                input=pcm, stderr=subprocess.PIPE, check=True)
        level = float(re.findall(rb"I:\s+(-?\d+\.\d+) LUFS", result.stderr)[-1])
        print(key, level, flush=True)
        assert abs(level + 14.2) <= 0.2
        assert render(worker, game, key, 10, 12, ffmpeg) == pcm[10*192000:12*192000]
    for key in ("env_3d_live_all001-00-noon", "env_3d_live_all001-00-noon-vocal-amao",
                "env_3d_live_hmsz001-00-noon", "env_3d_live_hmsz004-00-noon"):
        assert "authoredGain" not in index[key]
        actual = render(worker, game, key, 8, 10, ffmpeg)
        assert any(actual) and actual == render(installed.main, game, key, 8, 10, ffmpeg)
    print("PASS native index, offline full and partial windows, unchanged PCM")


if __name__ == "__main__":
    test(Path(sys.argv[1]), Path(sys.argv[2]))
