"""Run with the unpacked GakuStage/Prepare/python.exe -B in a fixture game root.

Use a copy of the game's normal octo/v1/400 cache. No development modules.
Set TEMP/TMP to a writable test directory. --all also checks every cached ending.
"""
from pathlib import Path
import json
import os
import sys
import tempfile
import wave

import stage_offline_audio as audio


def verify(game, key, start, end, output):
    stage, sep, singer = key.partition("-vocal-")
    version = "vocal-" + singer if sep else "default"
    if "-ending-" in key:
        stage, ending = key.split("-ending-", 1)
        version = "ending-" + ending
    ffmpeg = game / "GakuLoader/plugins/GakuStage/Tools/FFmpeg/ffmpeg.exe"
    audio.main(game, stage, version, start, end, output, ffmpeg)
    with wave.open(str(output)) as f:
        assert (f.getnframes(), f.getframerate(), f.getnchannels(), f.getsampwidth()) == (
            round(48000*(end-start)), 48000, 2, 2)
        return f.readframes(f.getnframes())


def run():
    game = Path.cwd()
    root = game / "GakuLoader/plugins/GakuStage"
    assert Path(sys.executable).resolve().parent == (root / "Prepare").resolve()
    assert not (game / "GakuLoader/Configs/gakustage/OfflineAudio.json").exists()
    assert all("site-packages" not in path for path in sys.path)
    index = json.loads((root / "NativeAudio.json").read_bytes())
    with tempfile.TemporaryDirectory(dir=os.environ["TEMP"]) as tmp:
        tmp = Path(tmp)
        first = verify(game, "env_3d_live_all001-00-noon", 10, 12, tmp/"default.wav")
        vocal = verify(game, "env_3d_live_all001-00-noon-vocal-amao", 10, 12, tmp/"vocal.wav")
        assert any(first) and any(vocal) and first != vocal
        intro = verify(game, "env_3d_live_ttmr001-00-noon", 1, 4, tmp/"intro.wav")
        assert not any(intro[:57600*4]) and any(intro[57600*4:])
        full = verify(game, "env_3d_live_hmsz006-00-noon", 0, 144, tmp/"full.wav")
        assert any(full) and not any(full[143*192000+96000:])
        for broken in (b"bad", b"FSB5"+bytes(100)):
            try:
                audio.parse_bank(broken)
            except ValueError:
                continue
            raise AssertionError("invalid FSB accepted")
        try:
            audio.read_cache(game, root, {"locations":[{"path":"0/0123/"+"0"*32, "size":512}]})
        except FileNotFoundError:
            pass
        else:
            raise AssertionError("missing cache accepted")
        if "--all" in sys.argv:
            for key, recipe in index.items():
                end = max(2, recipe["start"]+recipe["duration"])
                dest = tmp / "tail.wav"
                verify(game, key, end-2, end, dest)
                dest.unlink()
            print(len(index), "audio windows OK")
    print("PASS portable audio, default, vocal, leading/trailing silence, invalid inputs")


if __name__ == "__main__":
    run()
