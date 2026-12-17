"""Resolve the native Timeline BGM reference and bake its simple playback window."""
from array import array
import io
import json
import math
import sys
import wave

import UnityPy

from prepared_bundle_source import bundle_input

from native_stage_import import track_inventory


def export_bgm(inputs, live, destination, duration, vocal=None):
    files = json.loads((inputs / "prepared-files.json").read_text(encoding="utf-8"))
    return render_bgm(files, live, str(destination), duration, vocal)


def render_bgm(files, live, destination, duration, vocal=None):
    """Render into a WAV stream or a path without materializing bundle inputs."""
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    root = next(row for row in files if row["id"] == live)
    environment = UnityPy.load(bundle_input(root))
    director, = (obj.read() for obj in environment.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Audio")
    tracks = track_inventory(director)
    clips = [clip for track in tracks if track["name"] == "BGM" and not track["muted"]
             for clip in track["clips"] if clip["duration"] > 1e-300]
    if len(clips) != 1:
        raise ValueError("Only one unmuted native BGM clip can be rendered directly")
    clip = clips[0]
    additional_tracks = {track["name"]: len(track["clips"]) for track in tracks
                         if track["name"] != "BGM" and not track["muted"] and track["clips"]}
    if (clip["type"] != "AudioPlayableAsset" or clip["timeScale"] != 1
            or clip["start"] < 0 or clip["clipIn"] < 0
            or max(clip["blendIn"] or 0, clip["blendOut"] or 0) > 0
            or clip["preExtrapolation"] or clip["postExtrapolation"]):
        raise ValueError("Native BGM needs a mixing or timing adapter")
    owner = director.m_PlayableAsset.deref().assets_file
    unbound_voice = 0
    for track in tracks:
        if track["name"] != "Voice" or track["muted"]:
            continue
        for item in track["clips"]:
            if item["type"] == "AudioPlayableAsset":
                reference = owner.objects[item["pathId"]].read_typetree().get("m_Clip", {})
                unbound_voice += reference.get("m_PathID") == 0
    asset = owner.objects[clip["pathId"]].read_typetree()
    volume = asset["m_ClipProperties"]["volume"]
    if asset["m_Loop"] or not math.isfinite(volume) or not 0 <= volume <= 1:
        raise ValueError("Native BGM needs loop or gain outside the supported range")
    reference = asset["m_Clip"]
    matches = []
    if vocal:
        prefix = "sud_music_live_" + live.removeprefix("tln_live_") + "-"
        suffix = "_true-001"
        if live.startswith("tln_live_cmmn_all-") and live.endswith("-normal-001"):
            prefix = "sud_music_live_" + live[len("tln_live_cmmn_"):-len("-normal-001")] + "-"
            suffix = "_normal-001"
        if not vocal["id"].startswith(prefix) or not vocal["id"].endswith(suffix):
            raise ValueError("Vocal bundle is not a version of this native Live")
        clips = [obj for obj in UnityPy.load(vocal["data"]).objects if obj.type.name == "AudioClip"]
        if len(clips) != 1:
            raise ValueError("Native vocal bundle must contain exactly one AudioClip")
        obj, = clips
        cab = obj.assets_file.name.lower()
        reference = {"m_PathID": obj.path_id}
        matches.append((vocal["id"], obj.read()))
    elif not reference["m_PathID"]:
        raise ValueError("Native BGM is missing an AudioClip")
    elif reference["m_FileID"] == 0:
        cab = owner.name.lower()
        obj = owner.objects[reference["m_PathID"]]
        if obj.type.name == "AudioClip":
            matches.append((live, obj.read()))
    else:
        cab = owner.externals[reference["m_FileID"] - 1].path.rsplit("/", 1)[-1].lower()
        for row in files:
            if not row["id"].startswith("sud_music_live_"):
                continue
            for obj in UnityPy.load(bundle_input(row)).objects:
                if (obj.type.name == "AudioClip" and obj.path_id == reference["m_PathID"]
                        and obj.assets_file.name.lower() == cab):
                    matches.append((row["id"], obj.read()))
    if len(matches) != 1:
        raise ValueError(f"Cannot resolve unique native BGM at {cab}/{reference['m_PathID']}")
    resource_id, sound = matches[0]
    rendered = bake_window(sound, clip, destination, duration, volume)
    return {"resource": resource_id, "cab": cab, "pathId": reference["m_PathID"],
            "start": clip["start"], "clipIn": clip["clipIn"], "duration": clip["duration"],
            "renderedSeconds": rendered, "volume": volume,
            "unmixedAudioTracks": additional_tracks, "unboundVoicePlaceholders": unbound_voice}


def bake_window(sound, clip, destination, duration, volume):
    sample, = sound.samples.values()
    with wave.open(io.BytesIO(sample), "rb") as source:
        rate = source.getframerate()
        start, trim = round(rate * clip["start"]), round(rate * clip["clipIn"])
        frames = round(rate * clip["duration"])
        total = round(rate * duration)
        frames = min(frames, total - start, source.getnframes() - trim)
        if frames <= 0:
            raise ValueError("Native BGM window does not overlap the source and director")
        source.setpos(trim)
        silence = (b"\x80" if source.getsampwidth() == 1 else b"\0" * source.getsampwidth()) * source.getnchannels()
        pcm = source.readframes(frames)
        if volume != 1:
            if source.getsampwidth() != 2:
                raise ValueError("Native gain adapter requires 16-bit PCM")
            samples = array("h", pcm)
            if sys.byteorder != "little":
                samples.byteswap()
            samples = array("h", (round(sample * volume) for sample in samples))
            if sys.byteorder != "little":
                samples.byteswap()
            pcm = samples.tobytes()
        with wave.open(destination, "wb") as output:
            output.setparams(source.getparams())
            output.writeframesraw(silence * start)
            output.writeframesraw(pcm)
            output.writeframesraw(silence * (total - start - frames))
    return frames / rate
