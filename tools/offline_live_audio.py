"""Bake the selected native BGM window for an offline Stage recording."""
import io
import json
import runpy
import hashlib
import UnityPy
import sys
import wave
from pathlib import Path

from prepare_native_bundles import WORKSPACE
from native_live_audio import bake_window


def main():
    game, stage, version, start, end, output = sys.argv[1:]
    game = Path(game)
    index = game / "GakuLoader/plugins/GakuStage/NativeAudio.json"
    recipe = json.loads(index.read_text(encoding="utf-8-sig"))[stage + ("-" + version if version != "default" else "")]
    start, end = float(start), float(end)
    if not 0 <= start < end <= 600:
        raise ValueError("Invalid offline window")
    unmask = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    cache = game / "octo/v1/400"
    resource = recipe["resource"]
    for entry in recipe["locations"]:
        relative = Path(entry["path"])
        if relative.is_absolute() or ".." in relative.parts:
            raise ValueError("Invalid cache path")
        for path in [cache / relative, cache / ("A"+relative.name),
                     index.parent / "Assets/OctoRaw/raw" / relative.name,
                     WORKSPACE / "Gakumas-Resource-Downloader/data/cache/raw" / relative.name]:
            if not path.is_file() or path.stat().st_size != entry["size"]:
                continue
            raw = path.read_bytes()
            if hashlib.md5(raw).hexdigest() == relative.name.lower():
                break
        else:
            continue
        break
    else:
        raise FileNotFoundError(resource)
    bundle = UnityPy.load(unmask(raw, resource))
    sound, = [obj.read() for obj in bundle.objects if obj.type.name == "AudioClip"]
    data = io.BytesIO()
    bake_window(sound, recipe, data, max(end, recipe["duration"] + recipe["start"]), recipe["gain"])
    data.seek(0)
    with wave.open(data) as src:
        rate = src.getframerate()
        src.setpos(round(rate * start))
        samples = src.readframes(round(rate * (end - start)))
        if len(samples) != round(rate * (end - start)) * src.getnchannels() * src.getsampwidth():
            raise ValueError("Truncated audio")
        with open(output, "xb") as stream, wave.open(stream, "wb") as dst:
            dst.setparams(src.getparams())
            dst.writeframes(samples)


if __name__ == "__main__":
    main()
