
"""Attach the native shot lens and local pose curves to the Stage profile."""
import argparse
import json
from pathlib import Path
import zlib

import UnityPy

from prepare_roar_timeline import streamed_keys


def camera_optics(timeline, shots):
    env = UnityPy.load(timeline if isinstance(timeline, bytes) else str(timeline))
    director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == "Camera")
    animations = {}
    for pair in director.m_SceneBindings:
        if not pair.key.m_PathID or not pair.value.m_PathID:
            continue
        track = pair.key.deref()
        script = track.parse_monobehaviour_head().m_Script
        if not script.m_PathID or script.read().m_ClassName != "AnimationTrack":
            continue
        name = pair.value.read().m_GameObject.read().m_Name
        animations.setdefault(name, []).append(track)
    for shot in shots:
        tracks = animations[shot["name"]]
        matching = [track for track in tracks if track.read().m_Name == shot["name"]]
        if len(matching or tracks) != 1:
            raise ValueError(f"Multiple camera pose tracks: {shot['name']}")
        track = (matching or tracks)[0]
        data = track.read_typetree()
        clips = data["m_Clips"]
        if len(clips) == 1:
            timeline_clip = clips[0]
            if abs(shot["start"] - timeline_clip["m_Start"]) > 1e-5 or timeline_clip["m_TimeScale"] <= 0:
                raise ValueError(f"Camera cut and animation timing differ: {shot['name']}")
            asset = track.assets_file.objects[timeline_clip["m_Asset"]["m_PathID"]].read_typetree()
            pointer = asset["m_Clip"]
            clip_in = timeline_clip["m_ClipIn"]
            speed = timeline_clip["m_TimeScale"]
        elif not clips and data["m_InfiniteClip"]["m_PathID"]:
            if (data["m_InfiniteClipTimeOffset"] or data["m_InfiniteClipRemoveOffset"] or
                    any(data["m_InfiniteClipOffsetPosition"].values()) or
                    any(data["m_InfiniteClipOffsetEulerAngles"].values())):
                raise ValueError(f"Unsupported infinite camera offsets: {shot['name']}")
            pointer = data["m_InfiniteClip"]
            clip_in = shot["start"]  # The infinite AnimationTrack samples global director time.
            speed = 1
        else:
            raise ValueError(f"Unsupported camera clip count: {shot['name']}")
        if pointer["m_FileID"]:
            raise ValueError(f"External camera animation is unresolved: {shot['name']}")
        clip = track.assets_file.objects[pointer["m_PathID"]].read_typetree()
        values = streamed_keys(clip, allow_dense=True)
        path = zlib.crc32(b"m_FocalLength")
        index = 0
        focal = []
        transforms = {}
        for binding in clip["m_ClipBindingConstant"]["genericBindings"]:
            attribute = binding["attribute"]
            if binding["typeID"] == 20 and binding["path"] == 0 and attribute == path:
                focal.append(values[index])
            count = {1: 3, 2: 4, 3: 3, 4: 3}.get(attribute, 1) if binding["typeID"] == 4 else 1
            if binding["typeID"] == 4 and binding["path"] == 0 and attribute in (1, 2):
                if attribute in transforms:
                    raise ValueError(f"Ambiguous camera transform: {shot['name']}")
                transforms[attribute] = values[index:index + count]
            index += count
        if len(focal) != 1 or not focal[0] or focal[0][0][0] != 0 or index != len(values):
            raise ValueError(f"Cannot sample exact output camera lens: {shot['name']}")
        pose = transforms.get(1, []) + transforms.get(2, [])
        if len(pose) != 7 or any(not keys or keys[0][0] != 0 for keys in pose):
            raise ValueError(f"Cannot sample exact authored pose: {shot['name']}")
        shot["optics"] = {
            "focal": focal[0], "clipIn": clip_in, "speed": speed,
            "localPose": pose,
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("timeline", type=Path)
    parser.add_argument("profile", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    profile = json.loads(args.profile.read_text("utf-8-sig"))
    camera_optics(args.timeline, profile["cameraShots"])
    profile["nativeFocusComposition"] = True
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(profile, ensure_ascii=False, separators=(",", ":")) + "\n", "utf-8")
    print("Verified output Camera lens tracks:", len(profile["cameraShots"]))


if __name__ == "__main__":
    main()


