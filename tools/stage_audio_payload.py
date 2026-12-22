"""Shared native BGM payload for both Stage distributions."""
import hashlib
from pathlib import Path


def is_legacy_exam_track(name):
    leaf = str(name).replace(chr(92), '/').rsplit('/', 1)[-1].casefold()
    return leaf.startswith('sud_bgm_produce_') and leaf.endswith(('.wav', '.loop'))


def check_exam_payload(names):
    for name in names:
        if is_legacy_exam_track(name):
            raise ValueError("Unexpected decoded exam soundtrack: " + str(name))


def audio_files():
    tools = Path(__file__).resolve().parent
    folder = tools.parent / "data/audio-decoder"
    files = {"GakuStage/Prepare/stage_offline_audio.py": tools / "stage_offline_audio.py"}
    for name, digest in (
        ("9650d164.bin", "e29696dc86b52d72b5611c41a93605302dd96b1e8781ac48ab180fff4cc093fd"),
        ("vgmstream-COPYING.txt", "fcc26d35c4c4365e31f21734f846e4ee362ff0b57ba696085605a7b4768d8763"),
    ):
        path = folder / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError("Unexpected Vorbis setup or notice: " + name)
        files["GakuStage/Tools/AudioDecoder/" + name] = path
    return files
