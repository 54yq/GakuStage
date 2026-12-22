"""Prepare a configured native Live timeline as a photography-safe additive scene."""
import argparse
import hashlib
import sys
import json
import math
import warnings
import struct
import zlib
import wave
from pathlib import Path
import shutil

import UnityPy

from prepared_bundle_source import bundle_input
from cri_marker_audit import native_cuts, verify_cuts
from restore_old_stage_originals import stage_bundle_input
from UnityPy.enums import ClassIDType

from native_light_sources import animation_track_writers, head_light_offset_from_target, transform_path
from preserve_native_spotlight_animation import preserve_authored_spotlight_rotation

from native_rig_motion import model_rig_bundle_name, stage_model_rig_motion, stage_tongue_free_motion

from native_stage_import import equipment_bindings, inspect_master, read_master, scene_inventory, referenced_tracks, select_supported_branches, track_inventory

INACTIVE_ROOTS = {
    "AudioGroup", "CameraRoot", "DOFtarget", "VirtualActor_00", "VirtualActor_01", "VirtualActor_02",
    "ActorLayout", "CampusLiveAutoPhotoTimeData", "Mob",
}


def live_monitor_canvas(obj, chosen):
    """Only the canvas feeding the authored offscreen camera may render in an exam."""
    if obj.type.name != "Canvas" or "Monitor" not in chosen:
        return False
    canvas = obj.read()
    camera = canvas.m_Camera
    if not camera or camera.m_FileID or not camera.m_PathID:
        return False
    source = camera.deref()
    return bool(canvas.m_Enabled and live_monitor_camera(source, source.read(), chosen))


def live_monitor_camera(obj, component, chosen):
    """Keep only the authored offscreen camera for the native Live Monitor director."""
    if obj.type.name != "Camera" or "Monitor" not in chosen or component.m_GameObject.read().m_Name != "Monitor":
        return False
    data = obj.read_typetree()
    target = data["m_TargetTexture"]
    texture = obj.assets_file.objects[target["m_PathID"]]
    info = texture.read_typetree()
    if (target["m_FileID"] or texture.type.name != "RenderTexture" or
            (info["m_Width"], info["m_Height"], data["m_CullingMask"]["m_Bits"]) != (768, 768, 1 << 20)):
        raise ValueError("Monitor must render only to its authored texture and layer")
    if component.m_GameObject.read().m_Tag != 0:
        raise ValueError("Offscreen Monitor camera must be untagged")
    if not component.m_Enabled:
        raise ValueError("Disabled Live monitor camera")
    return True


def camera_shots(director, expected_count):
    asset = director.m_PlayableAsset.deref()
    tracks = asset.read_typetree()["m_Tracks"]
    cuts = [track for track in referenced_tracks(asset, tracks)
            if track.read().m_Script.m_PathID and track.read().m_Script.read().m_ClassName == "CinemachineTrack"
            and track.read_typetree()["m_Clips"] and not track.read_typetree().get("m_Muted", False)]
    if len(cuts) != 1:
        raise ValueError("Expected one active Cinemachine cut track")
    track = cuts[0]
    references = dict(director.m_ExposedReferences.m_References)
    animated = {pair.value.read().m_GameObject.read().m_Name for pair in director.m_SceneBindings
                if pair.key.m_PathID != track.path_id and pair.value.m_PathID}
    shots = []
    for clip in track.read_typetree()["m_Clips"]:
        shot = track.assets_file.objects[clip["m_Asset"]["m_PathID"]].read_typetree()
        camera = references[shot["VirtualCamera"]["exposedName"]]
        name = camera.read().m_GameObject.read().m_Name
        assert name in animated, name
        lens = camera.deref().read_typetree()["m_Lens"]
        assert lens["FieldOfView"] > 0 and lens["FocalLength"] > 0
        go = camera.read().m_GameObject.read()
        points = (entry.component.deref() for entry in go.m_Component if entry.component.type.name == "MonoBehaviour")
        focuses = [point.read_typetree() for point in points
                   if point.parse_monobehaviour_head().m_Script.read().m_ClassName == "VLCinemachineFocusPoint"]
        if len(focuses) > 1:
            focuses = [data for data in focuses if data["m_Enabled"] and data["target"]["m_PathID"]]
        # The per-camera components remain in the scene for native focus evaluation.
        focus_data = focuses[0] if len(focuses) == 1 else None
        shot = {"start": clip["m_Start"], "end": clip["m_Start"] + clip["m_Duration"],
                "name": name, "fov": lens["FieldOfView"], "focalLength": lens["FocalLength"]}
        if focus_data and focus_data["target"]["m_PathID"]:
            assert focus_data["target"]["m_FileID"] == 0
            target = camera.deref().assets_file.objects[focus_data["target"]["m_PathID"]].read()
            target_path = []
            while target:
                target_path.append(target.m_GameObject.read().m_Name)
                target = target.m_Father.read() if target.m_Father.m_PathID else None
            shot["focus"] = {"path": list(reversed(target_path)), "offset": focus_data["offset"]}
        shots.append(shot)
    shots.sort(key=lambda shot: shot["start"])
    if len(shots) != expected_count or any(a["start"] >= b["start"] for a, b in zip(shots, shots[1:])):
        raise ValueError("Native camera cuts have duplicate start times or an unexpected count")
    return shots, track.path_id


def streamed_keys(clip, allow_dense=False):
    data = clip["m_MuscleClip"]["m_Clip"]["data"]
    dense = data["m_DenseClip"]["m_CurveCount"]
    assert allow_dense or dense == 0
    streamed = data["m_StreamedClip"]
    channels = [[] for _ in range(streamed["curveCount"])]
    words = streamed["data"]
    unpack = lambda word: struct.unpack("<f", struct.pack("<I", word))[0]
    at = 0
    while at < len(words):
        time, count = unpack(words[at]), words[at + 1]
        at += 2
        for _ in range(count):
            index, *coefficients = words[at:at + 5]
            at += 5
            if time >= 0 and math.isfinite(time):
                coeffs = list(map(unpack, coefficients))
                assert all(map(math.isfinite, coeffs))
                channels[index].append([time, *coeffs])
    channels.extend([None] * dense)
    channels.extend([[0.0, 0.0, 0.0, 0.0, value]] for value in data["m_ConstantClip"]["data"])
    return channels


def actor_layout(assets, layout_source, actor_tracks):
    pack = next(row for row in assets if row["id"] == layout_source)
    clip, = (o.read_typetree() for o in UnityPy.load(bundle_input(pack)).objects if o.type.name == "AnimationClip")
    channels = streamed_keys(clip)
    tracks = {}
    for index, binding in enumerate(clip["m_ClipBindingConstant"]["genericBindings"]):
        if binding["typeID"] != 4 or binding["attribute"] not in (1, 3, 4):
            raise ValueError(f"Unsupported native actor layout binding: {binding}")
        curves = channels[3 * index:3 * index + 3]
        if binding["attribute"] == 3:
            if not all(curve == [[0.0, 0.0, 0.0, 0.0, 1.0]] for curve in curves):
                raise ValueError("Native actor layout includes non-identity scale")
            continue
        tracks[binding["path"], binding["attribute"]] = curves
    for export in (tracks[0, 1], tracks[0, 4]):
        assert all(all(not any(key[1:]) for key in curve) for curve in export)
    layout = []
    for slot in actor_tracks:
        path = zlib.crc32(slot.encode("ascii"))
        curves = tracks[path, 1] + tracks[path, 4]
        assert all(curve and curve[0][0] == 0 and all(a[0] < b[0] for a,b in zip(curve,curve[1:])) for curve in curves)
        layout.append(curves)
    return layout




def authored_directional_light(environment, controller_name=None):
    """Read the source controller, exact light binding and step-valued equipment cues."""
    controls = []
    director = None
    for obj in environment.objects:
        if obj.type.name == "PlayableDirector":
            candidate = obj.read()
            if candidate.m_GameObject.read().m_Name == "EquipmentController":
                director = candidate
        elif obj.type.name == "MonoBehaviour":
            header = obj.parse_monobehaviour_head()
            if not header.m_GameObject.m_PathID:
                continue
            if not header.m_Script.m_PathID:
                continue
            try:
                script = header.m_Script.read().m_ClassName
            except (KeyError, FileNotFoundError):
                continue
            if script == "LiveDirectionalLight":
                data = obj.read_typetree()
                if data["master"]:
                    target = data["_light"]
                    if target["m_FileID"] or not target["m_PathID"]:
                        raise ValueError("Directional equipment Light binding is unresolved")
                    light = obj.assets_file.objects[target["m_PathID"]].read()
                    controls.append((header.m_GameObject.read().m_Name, data["id"], light.m_GameObject.read().m_Name))
    if not director:
        raise ValueError("Native equipment director is missing")
    if not controls:
        return None
    if len(controls) > 1 and controller_name:
        matched = [control for control in controls if control[0] == controller_name]
        if matched:
            controls = matched
    if len(controls) > 1:
        matched = [control for control in controls if "directional" in control[0].lower() or "directional" in control[2].lower()]
        controls = [matched[0] if matched else controls[0]]
    _, equipment_id, light_name = controls[0]
    word, bit = divmod(equipment_id, 64)
    tracks = []
    for entry in director.m_SceneBindings:
        if not entry.key.m_PathID or not entry.value.m_PathID:
            continue
        track = entry.key.deref()
        if track.parse_monobehaviour_head().m_Script.read().m_ClassName != "LiveEquipmentDirectionalLightTrack":
            continue
        target = entry.value.deref()
        if target.parse_monobehaviour_head().m_Script.read().m_ClassName != "EquipmentValue":
            continue
        ids = target.read_typetree()["id"]
        if ids.get(f"id{word}", 0) & (1 << bit):
            tracks.append(track)
    if len(tracks) != 1:
        raise ValueError(f"Cannot resolve a unique directional track for equipment {equipment_id}")
    track = tracks[0]
    cues = []
    for clip in track.read_typetree()["m_Clips"]:
        ref = clip["m_Asset"]
        if ref["m_FileID"]:
            raise ValueError("Directional cue points outside the source timeline")
        asset = track.assets_file.objects[ref["m_PathID"]].read_typetree()
        values = asset["curves"]
        channels = [values[key] for key in ("intensity", "Pitch", "Yow")]
        if clip["m_TimeScale"] != 1 or clip["m_ClipIn"] != 0:
            raise ValueError("Directional cue requires a timeline remap")
        cue = {"start": clip["m_Start"], "end": clip["m_Start"] + clip["m_Duration"],
                     "intensity": channels[0]["constant"], "pitch": channels[1]["constant"],
                     "yaw": channels[2]["constant"]}
        if cue["intensity"] < 0 or not all(value["isValid"] and value["mode"] == 0 for value in channels):
            # Let the retained native mixer evaluate curves and signed values.
            cue["nativeOnly"] = True
        cues.append(cue)
    cues.sort(key=lambda row: row["start"])
    if not cues or any(not all(math.isfinite(value) for value in cue.values()) or
                       cue["end"] <= cue["start"] for cue in cues):
        raise ValueError("Invalid directional cue")
    return {"light": light_name, "cues": cues}

def authored_actor_light_anchors(environment):
    """Trace character-relative light cues to their original virtual actor transforms."""
    directors = [o.read() for o in environment.objects if o.type.name == "PlayableDirector"
                 and o.read().m_GameObject.read().m_Name == "Light"]
    if not directors:
        return []
    director, = directors
    references = dict(director.m_ExposedReferences.m_References)
    anchors = {}
    for binding in director.m_SceneBindings:
        if not binding.key.m_PathID or not binding.value.m_PathID:
            continue
        track = binding.key.deref()
        if track.parse_monobehaviour_head().m_Script.read().m_ClassName != "CampusLightTrack":
            continue
        target = binding.value.deref()
        if target.parse_monobehaviour_head().m_Script.read().m_ClassName != "CampusLightAnchor":
            continue
        for cue in track.read_typetree()["m_Clips"]:
            clip, = referenced_tracks(track, [cue["m_Asset"]])
            behaviour = clip.read_typetree()["behaviour"]
            if not behaviour["controlTransform"] or behaviour["useCamera"]:
                continue
            name = behaviour["_anchorReference"]["exposedName"]
            reference = references.get(name)
            if not reference or not reference.m_PathID or reference.type.name != "Transform":
                continue
            transform = reference.read()
            path = []
            while transform:
                path.append(transform.m_GameObject.read().m_Name)
                transform = transform.m_Father.read() if transform.m_Father.m_PathID else None
            path.reverse()
            if path and path[0].startswith("VirtualActor_"):
                row = {"exposedName": str(name), "virtualActorPath": path}
                if len(path) == 2 and path[1] == "Head":
                    offset = head_light_offset_from_target(reference.read())
                    if offset is not None:
                        row["headPositionOffsetY"] = offset
                anchors[str(name)] = row
    return [row for _, row in sorted(anchors.items())]


def authored_actor_light_look_at(environment):
    """Find spotlights whose native LookAt source is a virtual actor head."""
    def local_object(owner, reference):
        return owner.assets_file.objects.get(reference["m_PathID"]) if reference["m_FileID"] == 0 else None

    candidates = []
    for component in environment.objects:
        if component.type.name != "LookAtConstraint":
            continue
        owner = component.read().m_GameObject.read()
        parts = [entry.component.deref() for entry in owner.m_Component]
        if not any(part.type.name == "Light" and part.read_typetree()["m_Type"] == 0 for part in parts):
            continue
        lamp_path = transform_path(next(part.read() for part in parts if part.type.name == "Transform"))
        raw = component.read_typetree()
        if not raw["m_Enabled"] or not raw["m_Active"]:
            continue
        for index, source in enumerate(raw["m_Sources"]):
            target = local_object(component, source["sourceTransform"])
            if not target or target.type.name != "Transform":
                continue
            target_transform = target.read()
            path = transform_path(target_transform)
            if path not in (("VirtualActor_00", "Head"), ("VirtualActor_01", "Head")):
                continue
            target_owner = target_transform.m_GameObject.read()
            positions = [part.component.deref().read_typetree() for part in target_owner.m_Component
                         if part.component.type.name == "PositionConstraint"]
            if len(positions) != 1:
                continue
            position = positions[0]
            offset = position["m_TranslationOffset"]
            # The native head bind points above the actor in world Y. Other axis/weight
            # combinations require translating the original PositionConstraint semantics.
            if (not position["m_Enabled"] or not position["m_Active"] or position["m_Weight"] != 1
                    or not all(position[f"m_AffectTranslation{axis}"] for axis in "XYZ")
                    or len(position["m_Sources"]) != 1 or position["m_Sources"][0]["weight"] != 1
                    or offset["x"] != 0 or offset["z"] != 0 or not math.isfinite(offset["y"])):
                continue
            candidates.append((path, offset["y"], lamp_path, index))
    # Retarget only fixtures whose source constraints do not compete with an authored pose.
    writers = animation_track_writers(environment, {lamp for _, _, lamp, _ in candidates})
    constraint_types = {ClassIDType.LookAtConstraint, ClassIDType.AimConstraint,
                        ClassIDType.PositionConstraint, ClassIDType.RotationConstraint,
                        ClassIDType.ParentConstraint}
    groups = {}
    for path, offset, lamp, index in candidates:
        if any(row.get("unresolvedExternalClip") or any(
                kind in constraint_types or (kind == ClassIDType.Transform and attribute in (1, 2, 4))
                for kind, attribute in row["channels"]) for row in writers.get(lamp, [])):
            continue
        group = groups.setdefault(path, {"virtualActorPath": path, "verticalOffset": offset, "bindings": []})
        group["bindings"].append({"lightPath": lamp, "sourceIndex": index, "sourcePolicy": "constraintOnly"})
    for group in groups.values():
        group["bindings"].sort(key=lambda row: (row["lightPath"], row["sourceIndex"]))
    return [groups[path] for path in sorted(groups)]


def cri_video_frame_info(data, movie):
    """Read the video stream's frame timing from the CRI header table."""
    header = data[:65536]
    start = 0
    formats = ("B", "b", "H", "h", "I", "i", "Q", "q", "f", "d", "I", "II")
    while (start := header.find(b"@UTF", start)) != -1:
        base = start + 8
        start += 4
        try:
            table_size = struct.unpack_from(">I", header, base - 4)[0]
            rows, strings, _, name, columns, width, count = struct.unpack_from(">IIIIHHI", header, base)
            table_end = base + table_size
            row, text = base + rows, base + strings
            if (count != 1 or not base + 24 <= row <= row + width <= text <= table_end <= len(header)
                    or not text <= text + name < table_end):
                continue
            if header[text + name:header.index(b"\0", text + name, table_end)] != b"VIDEO_HDRINFO":
                continue
            values = {}
            position = base + 24
            for _ in range(columns):
                flag, key = struct.unpack_from(">BI", header, position)
                position += 5
                fmt = ">" + formats[flag & 15]
                storage = flag & 240
                if storage == 0x30:
                    value = struct.unpack_from(fmt, header, position)[0]
                    position += struct.calcsize(fmt)
                elif storage == 0x50:
                    value = struct.unpack_from(fmt, header, row)[0]
                    row += struct.calcsize(fmt)
                elif storage == 0x10:
                    value = 0
                else:
                    raise ValueError("unexpected CRI column storage")
                key = header[text + key:header.index(b"\0", text + key, table_end)]
                values[key] = value
            fields = {key: values[key.encode()] for key in ("framerate_n", "framerate_d", "total_frames")}
            if (all(isinstance(v, int) and v > 0 for v in fields.values())
                    and 1 <= fields["framerate_n"] / fields["framerate_d"] <= 240):
                return {"rateNumerator": fields["framerate_n"], "rateDenominator": fields["framerate_d"],
                        "frameCount": fields["total_frames"]}
        except (IndexError, KeyError, struct.error, ValueError):
            continue
    raise ValueError(f"Invalid native CRI video timing: {movie}")


def cri_tracks(inventory, director_name="Other"):
    def walk(tracks):
        for item in tracks:
            if item["muted"]:
                continue
            if item["type"] == "CampusCriVideoPlayerTrack" and item["clips"]:
                yield item
            yield from walk(item["children"])

    branches = {}
    for branch in inventory.get(director_name, {}).get("tracks", []):
        tracks = list(walk([branch]))
        if tracks:
            branches[branch["name"]] = tracks
    return branches


def cri_cut_times(markers):
    """Accept either spelling on CRI tracks. Rev103 Roar's class was already Sync."""
    cuts = set()
    for marker in markers:
        kind = marker["type"]
        if kind not in ("CampusCriVideoSyncMarker", "CampusCriVideoResetMarker"):
            if kind.startswith("CampusCriVideo") and kind.endswith("Marker"):
                warnings.warn(f"Unrecognized CRI marker type: {kind}", RuntimeWarning)
            continue
        time = marker.get("time")
        if type(time) not in (int, float) or not math.isfinite(time):
            warnings.warn(f"Invalid CRI marker time: {marker}", RuntimeWarning)
            continue
        cuts.add(time)
    return sorted(cuts)


def authored_cri_targets(env, inventory, director_name="Other"):
    branches = cri_tracks(inventory, director_name)
    if not branches:
        return [], {}
    director, = (obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                 and obj.read().m_GameObject.read().m_Name == director_name)
    bindings = {entry.key.m_PathID: entry.value for entry in director.m_SceneBindings}
    records = []
    for branch, tracks in branches.items():
        for track in tracks:
            target = bindings.get(track["pathId"])
            if not target or not target.m_PathID:
                raise ValueError(f"CRI track {track['pathId']} has no player binding")
            player = target.deref()
            player_type = player.parse_monobehaviour_head().m_Script.read().m_ClassName
            if player_type != "CampusTimelineCriVideoPlayer":
                raise ValueError(f"Unexpected CRI player type: {player_type}")
            data = player.read_typetree()
            graphic, = referenced_tracks(player, [data["target"]])
            transform = next((entry.component.deref() for entry in graphic.read().m_GameObject.read().m_Component
                              if entry.component.type.name == "RectTransform"), None)
            if not transform:
                raise ValueError(f"CRI target has no RectTransform: {data['movieName']}")
            rect = transform.read_typetree()
            canvas = None
            cursor = transform.read()
            while cursor:
                owner = cursor.m_GameObject.read()
                canvas = next((entry.component.deref() for entry in owner.m_Component
                               if entry.component.type.name == "Canvas"), None)
                if canvas:
                    break
                cursor = cursor.m_Father.read() if cursor.m_Father.m_PathID else None
            if not canvas:
                raise ValueError(f"CRI target is outside an authored canvas: {data['movieName']}")
            canvas_name = canvas.read().m_GameObject.read().m_Name
            canvas_data = canvas.read_typetree()
            if canvas_data["m_RenderMode"] != 1:
                raise ValueError(f"Unsupported authored CRI canvas mode for {data['movieName']}")
            size = [rect["m_SizeDelta"][axis] for axis in "xy"]
            records.append({"movieName": data["movieName"], "canvas": canvas_name,
                            "canvasPlaneDistance": canvas_data["m_PlaneDistance"],
                            "canvasFrame": size,
                            "graphicPath": transform_path(transform.read()),
                            "playerPath": transform_path(next(entry.component.read() for entry in
                                player.read().m_GameObject.read().m_Component
                                if entry.component.type.name in ("Transform", "RectTransform"))),
                            "branch": branch, "trackId": track["pathId"],
                            "markers": cri_cut_times(track["markers"]),
                            "clips": [{key: cue[key] for key in ("start", "duration", "clipIn", "timeScale")}
                                      for cue in track["clips"]]})
    return records, {branch: ["GroupTrack", "AnimationTrack", "ActivationTrack", "CampusCriVideoPlayerTrack"]
                     for branch in branches}


def verified_screen_sources(game, env, inventory, director_name="Other", video_cache=None):
    records, branches = authored_cri_targets(env, inventory, director_name)
    if not records:
        return [], {}
    workspace = Path(__file__).resolve().parents[4]
    sys.path.insert(0, str(workspace / "Gakumas-Resource-Downloader"))
    from catalog import decode_manifest

    manifests = list((game / "octo/pdb/400").glob("*/octocacheevai"))
    manifest = max((p for p in manifests if p.parent.name.isdecimal()), key=lambda p: int(p.parent.name))
    catalog = decode_manifest(manifest.read_bytes())
    resources = {row["name"]: row for row in catalog["entries"] if row["section"] == 4}
    for source in records:
        movie = source["movieName"]
        row = resources.get(movie)
        if not row:
            raise ValueError(f"Missing catalog entry for {movie}")
        digest, rid = row["md5"], row["id"]
        root = game / "octo/v1/400"
        folder = ("R" + str(rid)).encode("ascii").hex().upper()
        paths = (root / str(rid % 10) / folder / digest, root / ("R" + digest))
        path = next((p for p in paths if p.is_file()), None)
        native_path = path or paths[0]
        if not path and video_cache:
            path = video_cache / digest
            if path.is_file():
                source["stageMovie"] = movie
        if not path or not path.is_file() or path.stat().st_size != row["size"]:
            raise ValueError(f"Missing or corrupt native cache file: {movie}")
        data = path.read_bytes()
        if not data.startswith(b"CRID") or hashlib.md5(data).hexdigest() != digest:
            raise ValueError(f"Invalid native CRI container: {movie}")
        source.update(catalogId=rid, md5=digest, cachePath=native_path.relative_to(game).as_posix(),
                      cacheSize=row["size"], frameInfo=cri_video_frame_info(data, movie))
    if len({row["movieName"] for row in records}) != len(records):
        raise ValueError("CRI track bindings have duplicate movie sources")
    return records, branches


def prop_constant_source_weights(clip, path, source_count, prefix="constraintWeight"):
    data = clip["m_MuscleClip"]["m_Clip"]["data"]
    constant_offset = data["m_StreamedClip"]["curveCount"] + data["m_DenseClip"]["m_CurveCount"]
    constants = data["m_ConstantClip"]["data"]
    prop_path = zlib.crc32(path.encode())
    attributes = {zlib.crc32(f"{prefix}{i}.{axis}".encode()): (i, j)
                  for i in range(source_count) for j, axis in enumerate("xyz")}
    weights = [[None] * 3 for _ in range(source_count)]
    channel = 0
    for binding in clip["m_ClipBindingConstant"]["genericBindings"]:
        attribute = binding["attribute"]
        if binding["path"] == prop_path and binding["typeID"] == 114 and attribute in attributes:
            index = channel - constant_offset
            if not 0 <= index < len(constants):
                return None
            source, axis = attributes[attribute]
            weights[source][axis] = constants[index]
        channel += {1: 3, 2: 4, 3: 3, 4: 3}[attribute] if binding["typeID"] == 4 else 1
    if channel != constant_offset + len(constants) or any(
        value is None or not math.isfinite(value) for source in weights for value in source
    ):
        return None
    return weights


def prop_weight_curves(clip, path, source_count):
    curves = streamed_keys(clip, allow_dense=True)
    attributes = {}
    for index, name in enumerate([f"constraintWeight{i}" for i in range(source_count)] + ["fieldConstraintWeight0"]):
        for axis, suffix in enumerate("xyz"):
            attributes[zlib.crc32(f"{name}.{suffix}".encode())] = (index, axis)
    weights = [[None] * 3 for _ in range(source_count + 1)]
    channel = 0
    for binding in clip["m_ClipBindingConstant"]["genericBindings"]:
        attribute = binding["attribute"]
        match = attributes.get(attribute)
        if binding["typeID"] == 114 and binding["path"] == zlib.crc32(path.encode()) and match:
            i, axis = match
            weights[i][axis] = curves[channel]
        channel += {1: 3, 2: 4, 3: 3, 4: 3}[attribute] if binding["typeID"] == 4 else 1
    if channel != len(curves) or any(not keys or keys[0][0] != 0 or
            any(a[0] >= b[0] for a, b in zip(keys, keys[1:])) for vector in weights for keys in vector):
        return None
    return weights


def authored_actor_props(timeline, dependencies, inventory, actor_tracks):
    """Join the controller prop settings to the actual timeline motion references."""
    bundles = {}
    asset_keys = {}
    for row in dependencies:
        dependency = UnityPy.load(bundle_input(row))
        for obj in dependency.objects:
            if obj.type.name == "AssetBundle":
                for key, record in obj.read().m_Container:
                    asset_keys[(row["id"], record.asset.m_PathID)] = key
        for name, serialized in dependency.cabs.items():
            bundles[Path(name).name] = (row["id"], serialized)

    def resolve(owner, reference):
        if not reference["m_PathID"]:
            return None, None
        index = reference["m_FileID"]
        if index == 0:
            return None, owner.assets_file.objects[reference["m_PathID"]]
        path = owner.assets_file.externals[index - 1].path
        bundle, serialized = bundles[Path(path).name.lower()]
        return bundle, serialized.objects[reference["m_PathID"]]

    result = []
    def is_controller(obj):
        if obj.type.name != "MonoBehaviour":
            return False
        try:
            return obj.parse_monobehaviour_head().m_Script.read().m_ClassName == "CampusLiveTimelineController"
        except (ValueError, KeyError, FileNotFoundError):
            return False

    controller, = filter(is_controller, timeline.objects)
    director, = (o.read() for o in timeline.objects if o.type.name == "PlayableDirector"
                 and o.read().m_GameObject.read().m_Name == "Actor")
    actor_asset = director.m_PlayableAsset.deref()
    for actor in controller.read_typetree()["_actorPropSettings"]:
        slot = actor["index"]
        tracks = [t for t in inventory["Actor"]["tracks"] if t["name"] == actor_tracks[slot]]
        if len(tracks) != 1:
            raise ValueError(f"No unique actor track for prop slot {slot}")
        track = tracks[0]
        for setting in actor["propSettings"]:
            bundle, prefab = resolve(controller, setting["propPrefab"])
            _, field = resolve(controller, setting["fieldConstraintTarget"])
            field_path = field_target_path(field) if field else None
            rows = []
            for clip in track["clips"]:
                clip_asset = actor_asset.assets_file.objects[clip["pathId"]]
                motion_bundle, definition = resolve(clip_asset, clip["motion"])
                authored = definition.read_typetree() if definition else {}
                for constraint in authored.get("propConstraints", []):
                    animation = authored["baseAnimation"]
                    paths = [b for b in animation["bindings"] if b["name"] == constraint["prop"]]
                    if not paths and "-normal-" in motion_bundle and constraint["prop"] == "Prop_Microphone":
                        # These ending motions contain a constraint without a matching animation binding.
                        continue
                    if len(paths) != 1:
                        raise ValueError(f"No unique path for {constraint['prop']}")
                    path = paths[0]["path"]
                    branch = path.split("/")[0]
                    if not any(o.type.name == "GameObject" and o.read().m_Name == constraint["prop"]
                               for o in prefab.assets_file.objects.values()):
                        continue
                    definition_key = asset_keys[(motion_bundle, definition.path_id)]
                    animation_bundle, animation_clip = resolve(definition, animation["clip"])
                    if not animation_clip or animation_clip.type.name != "AnimationClip":
                        raise ValueError(f"No animation clip for prop {path}")
                    animation_data = animation_clip.read_typetree()
                    rows.append({**clip, "definition": authored["m_Name"],
                                 "animation": animation_clip.read().m_Name, "animationBundle": animation_bundle or motion_bundle,
                                 "motionBundle": motion_bundle, "motionAsset": definition_key,
                                 "constraint": constraint, "path": path, "branch": branch,
                                 "sourceWeights": prop_constant_source_weights(
                                     animation_data, path, len(constraint["constraintTargets"])),
                                 "fieldSourceWeights": prop_constant_source_weights(
                                     animation_data, path, 1, "fieldConstraintWeight") if field else None,
                                 "weightCurves": prop_weight_curves(
                                     animation_data, path, len(constraint["constraintTargets"])) if field else None,
                                 "bindings": [b for b in animation["bindings"]
                                              if b["path"].split("/")[0] == branch]})
            result.append({"slot": slot, "prefabBundle": bundle, "prefab": asset_keys[(bundle, prefab.path_id)],
                           "fieldTarget": setting["fieldConstraintTarget"], "fieldTargetPath": field_path, "clips": rows})
    return result


def field_target_path(obj):
    target = obj.read()
    if obj.type.name == "GameObject":
        transform, = (entry.component for entry in target.m_Component if entry.component.type.name == "Transform")
        target = transform.read()
    elif obj.type.name != "Transform":
        raise ValueError(f"Unexpected field target type {obj.type.name}")
    path = []
    while target:
        path.append(target.m_GameObject.read().m_Name)
        target = target.m_Father.read() if target.m_Father.m_PathID else None
    return list(reversed(path))


def actor_sweat_keys(obj, clip, bindings):
    """Read the bound scalar without applying the neighboring actor channels."""
    # For scalar MonoBehaviour bindings, binding order is channel order.
    if not bindings or any(binding["typeID"] != 114 or binding["isPPtrCurve"]
                           for binding in bindings):
        return None
    sweat_attribute = zlib.crc32(b"_sweatWeight")
    indices = []
    for index, binding in enumerate(bindings):
        script = binding["script"]
        if (binding["path"], binding["attribute"], script["m_FileID"]) != (0, sweat_attribute, 0):
            continue
        if obj.assets_file.objects[script["m_PathID"]].read().m_ClassName == "CampusVirtualActorController":
            indices.append(index)
    if len(indices) != 1:
        return None
    channels = streamed_keys(clip, allow_dense=True)
    if len(channels) != len(bindings):
        return None
    keys = channels[indices[0]]
    if not keys or not all(a[0] < b[0] for a, b in zip(keys, keys[1:])):
        raise ValueError("Unexpected virtual actor sweat key times")
    if keys[0][0] > 0:
        # Unity holds the first value before the first authored key.
        keys.insert(0, [0.0, 0.0, 0.0, 0.0, keys[0][4]])
    return keys


def authored_actor_sweat(timeline, mixed, inventory):
    """Read the sweat channels authored on the original virtual actors."""
    source = inventory[mixed["source"]]
    branch = next((track for track in source["tracks"] if track["name"] == "Actor"), None)
    if not branch:
        return None
    director, = (o.read() for o in timeline.objects if o.type.name == "PlayableDirector"
                 and o.read().m_GameObject.read().m_Name == mixed["source"])
    owner = director.m_PlayableAsset.deref().assets_file
    matches = []
    slots = {f"VirtualActor_{slot:02}": slot for slot in range(3)}
    for track in branch["children"]:
        ref = track["infiniteClip"]
        slot = slots.get(track["target"])
        if not ref or not ref["m_PathID"] or ref["m_FileID"] or slot is None or track["muted"]:
            continue
        obj = owner.objects[ref["m_PathID"]]
        clip = obj.read_typetree()
        bindings = clip["m_ClipBindingConstant"]["genericBindings"]
        keys = actor_sweat_keys(obj, clip, bindings)
        if keys is None:
            continue
        matches.append({"slot": slot, "track": track["name"], "source": clip["m_Name"],
                        "pathId": obj.path_id, "property": "_sweatWeight", "keys": keys})
    if len({match["slot"] for match in matches}) != len(matches):
        raise ValueError("Multiple sweat tracks target the same virtual actor")
    return sorted(matches, key=lambda match: match["slot"])


def authored_subtitles(environment, directors):
    """Extract subtitle cue times through the original director and clip window."""
    if "Subtitle" not in directors:
        return []
    director, = (o.read() for o in environment.objects if o.type.name == "PlayableDirector"
                 and o.read().m_GameObject.read().m_Name == "Subtitle")
    owner = director.m_PlayableAsset.deref().assets_file
    result = []
    for track in directors["Subtitle"]["tracks"]:
        for clip in track["clips"]:
            asset = owner.objects[clip["pathId"]]
            ref = asset.read_typetree()["behaviour"]["subtitle"]
            if ref["m_FileID"]:
                raise ValueError("Subtitle cue data must resolve to a prepared dependency")
            data = asset.assets_file.objects[ref["m_PathID"]].read_typetree()
            speed = clip["timeScale"]
            if speed <= 0:
                raise ValueError("Invalid subtitle clip time scale")
            for row in data["subtitles"]:
                start = max(clip["start"], clip["start"] + (row["from"] - clip["clipIn"]) / speed)
                end = min(clip["start"] + clip["duration"],
                          clip["start"] + (row["to"] - clip["clipIn"]) / speed)
                text = row["text"].strip()
                if text and start < end:
                    result.append({"start": start, "end": end, "text": text})
    return sorted(result, key=lambda cue: cue["start"])


def titan_child_names(environment):
    players = []
    for obj in environment.objects:
        if obj.type.name != "MonoBehaviour":
            continue
        try:
            script = obj.parse_monobehaviour_head().m_Script.read()
        except (KeyError, ValueError, FileNotFoundError):
            continue
        if (script.m_Namespace, script.m_ClassName) != ("Titan", "TitanPlayer"):
            continue
        ref = obj.read_typetree()["_director"]
        if not ref["m_PathID"] or ref["m_FileID"]:
            raise ValueError("Unresolved Titan child director")
        players.append(obj.assets_file.objects[ref["m_PathID"]].read().m_GameObject.read().m_Name)
    return sorted(set(players))


def all_director_tracks(environment):
    return {obj.read().m_GameObject.read().m_Name: (bool(obj.read().m_Enabled), track_inventory(obj.read()))
            for obj in environment.objects if obj.type.name == "PlayableDirector" and obj.read().m_PlayableAsset.m_PathID}


def track_controls(source, packaged, profile, equipment):
    """Compare source tracks with the emitted graph and the actual control entry points."""
    groups = {"Light": 0, "EquipmentController": 1, "Effect": 2, "Environment": 3,
              "Gobo": 4, "Other": 5, "Monitor": 6, "Titan": 7}
    routing = {"Actor": "actor", "Camera": "camera", "Audio": "audio", "Subtitle": "subtitles"}
    aliases = {"Other": "PropPresentation"}
    equipment = {item["trackPathId"]: item for item in equipment}
    sweat = profile.get("actorSweat") or []
    if isinstance(sweat, dict):
        sweat = [sweat]
    sweat_tracks = {(item["pathId"], f'VirtualActor_{item["slot"]:02}'): item for item in sweat}
    result = []

    def flatten(tracks, parents=()):
        for track in tracks:
            path = (*parents, track["name"])
            yield path, track
            yield from flatten(track["children"], path)

    for director, (_, tracks) in source.items():
        name = aliases.get(director, director)
        enabled, packaged_tracks = packaged.get(name, (False, []))
        actual = {r["pathId"]: r for _, r in flatten(packaged_tracks)}
        for path, track in flatten(tracks):
            root = path[0]
            found = actual.get(track["pathId"])
            state = "enabled" if enabled and found is not None else "disabled" if found is not None else "removed"
            group = groups.get(director, 7 if director.startswith("ttn_live") else None)
            control = routing.get(director)
            infinite = (track.get("infiniteClip") or {}).get("m_PathID") or 0
            is_node = bool(track["children"]) or track["type"] == "GroupTrack"
            active_content = bool(track["clips"] or infinite)
            keys = []
            curve = None
            if director == "MasterTimeline":
                group = groups.get(root)
                control = routing.get(root)
                if root == "BPM" or root == "BPM Marker":
                    group = None
                    control = None
            elif director == "Audio" and root != "BGM":
                control = None
            elif director == "Other" and root == "Actor":
                group = None
                if curve := sweat_tracks.get((infinite, track["target"])):
                    control = "sweat"
                    keys = [[key[0], key[4]] for key in curve["keys"]]
            if root == "Markers" or track["type"] == "MarkerTrack":
                group = control = None
            source_only = not active_content and not keys and not track["markers"] and not is_node
            if source_only:
                control = group = None
            adapted = bool(control and state != "enabled" and active_content)
            routed = bool(director == "MasterTimeline" and group is not None and state == "removed")
            status = ("direct" if control else "group" if group is not None else
                      "empty" if source_only else "readonly" if state != "removed" or is_node else "unavailable")
            if director == "MasterTimeline" and root == "Mob":
                status = "empty"
            if state == "removed" and status == "group" and not routed:
                status = "unavailable"
                group = None
            devices = equipment.get(track["pathId"]) if director == "EquipmentController" else None
            result.append({
                "id": f"{director}:{track['pathId']}", "path": [director, *path],
                "type": track["type"], "target": track["target"],
                "installedTarget": found["target"] if found is not None else None,
                "state": state, "control": control, "group": group, "status": status,
                "adapted": adapted or routed,
                "markers": [m["time"] for m in track["markers"] if m["time"] is not None],
                "infiniteClip": str(infinite) if infinite else None,
                "keys": keys, **({"sweatCurve": curve["keys"]} if curve else {}),
                "devices": [d["owner"] for d in devices["devices"]] if devices else [],
                "clips": [[c["start"], c["start"] + c["duration"], c["type"]] for c in track["clips"]],
            })
    if len({row["id"] for row in result}) != len(result):
        raise ValueError("Duplicate Track PathID within a Director")
    return {"version": 1, "stage": profile["stage"], "tracks": result}


def prepare(audit, output, performance=False, environment=None, audio_source=None, game_cache=None, profile_path=None, video_cache=None):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    assets = json.loads((audit / "prepared-files.json").read_text(encoding="utf-8"))
    default_profile = Path(__file__).resolve().parents[1] / "data/native-stage-profiles/jsna006.json"
    spec = json.loads((profile_path or default_profile).read_text(encoding="utf-8"))
    prefix = spec.get("outputPrefix", "roar" if spec["sourceTimeline"] == "tln_live_jsna-006" else spec["sourceTimeline"])
    if not prefix or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789-_" for c in prefix):
        raise ValueError(f"Invalid performance bundle prefix: {prefix!r}")
    timeline = next(row for row in assets if row["id"] == spec["sourceTimeline"])
    mixed = spec["mixedDirector"]
    unavailable = {}

    def optional_adapter(name, callback, default):
        try:
            return callback()
        except (AssertionError, LookupError, OSError, ValueError) as error:
            if not spec.get("allowPartialAdapters"):
                raise
            unavailable[name] = f"{type(error).__name__}: {error}"
            return default

    env = UnityPy.load(bundle_input(timeline, game_cache))
    original_cuts = native_cuts(env) if performance else {}
    master = read_master(env)
    inventory = inspect_master(master, include_clip_details=performance)
    master_tracks = track_inventory(master, include_clip_details=performance)
    source_track_graph = all_director_tracks(env) if performance else {}
    subtitles = authored_subtitles(env, inventory) if performance else []
    titan_children = titan_child_names(env) if performance and "Titan" in inventory else []
    export_titan = bool(titan_children)
    source_scene = scene_inventory(env)
    actor_props = authored_actor_props(env, (row for row in assets if row is not timeline),
                                       inventory, spec["actorTracks"]) if performance else []
    actor_sweat = optional_adapter("actorSweat", lambda: authored_actor_sweat(env, mixed, inventory), []) if performance else []
    directional = optional_adapter(
        "directionalLight", lambda: authored_directional_light(env, spec.get("directionalController")), None
    ) if performance else None
    if directional and spec.get("directionalRotationOnly"):
        directional["rotationOnly"] = True
    actor_lights = optional_adapter(
        "actorLightAnchors", lambda: authored_actor_light_anchors(env), []
    ) if performance else []
    actor_light_look_at = optional_adapter(
        "actorLightLookAt", lambda: authored_actor_light_look_at(env), []
    ) if performance else []
    screen_sources, video_branches = optional_adapter(
        "nativeScreenSources", lambda: verified_screen_sources(game_cache, env, inventory, mixed["source"], video_cache), ([], {})
    ) if performance and game_cache else ([], {})
    canvases = {row["canvas"] for row in screen_sources}
    background_canvas = next(iter(canvases)) if len(canvases) == 1 else ""
    if screen_sources and not background_canvas:
        unavailable["backgroundCanvas"] = "CRI players use multiple native canvases"
        screen_sources, video_branches = [], {}
    if performance:
        verify_cuts(original_cuts, {"nativeScreenSources": screen_sources}, timeline["id"])
    background_frame = {row["movieName"]: row["canvasFrame"] for row in screen_sources}
    mixed_branches = {**mixed["branches"], **video_branches}
    if audio_source:
        if not performance:
            raise ValueError("Audio can only be packaged with a performance profile")
        with wave.open(str(audio_source), "rb") as wav:
            audio_duration = wav.getnframes() / wav.getframerate()
        native_duration = inventory["Audio"]["windows"][0]["duration"]
        if abs(native_duration - audio_duration) > 0.25:
            raise ValueError(f"Audio runs for {audio_duration:.3f}s; expected {native_duration:.3f}s")
    chosen = {name for name, row in inventory.items() if row["adapter"] == "stage"}
    if performance:
        chosen |= {name for name in ("Actor", "Camera") if name in inventory}
    if performance and "Monitor" in inventory:
        chosen.add("Monitor")
    def uses_stage_clock(row):
        windows = row["windows"]
        return len(windows) == 1 and all(windows[0][key] == value for key, value in
                                         {"start": 0, "clipIn": 0, "timeScale": 1}.items())

    audience = set()
    if performance:
        for name in ("Mob", "Crowd", "AudiencePenlight"):
            row = inventory.get(name)
            if row and uses_stage_clock(row) and any(
                    track["target"] and (track["clips"] or (track["infiniteClip"] or {}).get("m_PathID"))
                    for track in row["tracks"]):
                audience.add(name)
    chosen.update(audience)
    lighting_master = {
        "BPM": ["CampusBpmTimelineTrack"],
        "BPM Marker": ["CampusBpmMarkerTrack"],
        "Light": ["CampusDirectorControlTrack"],
        "EquipmentController": ["CampusDirectorControlTrack"],
        "Gobo": ["CampusDirectorControlTrack"],
        **({mixed["source"]: ["CampusDirectorControlTrack"]} if screen_sources else {}),
    } if performance else {}
    if performance:
        source_master_names = {track["name"] for track in master_tracks}
        missing = sorted(set(lighting_master) - source_master_names)
        if missing and spec.get("allowPartialAdapters") and not screen_sources:
            unavailable["nativeLightingMaster"] = "Missing authored master tracks: " + ", ".join(missing)
            lighting_master = {}
    if lighting_master:
        chosen.add("MasterTimeline")
    if export_titan:
        chosen.add("Titan")
    evaluated = (chosen - {"MasterTimeline"}) | ({mixed["source"]} if performance else set())
    chosen.update(titan_children)
    for name in evaluated:
        if not uses_stage_clock(inventory[name]):
            raise ValueError(f"{name}: parent timeline window needs a time-remapping adapter")
    bound = set()
    props = []
    shots = []
    scene_duration = inventory["Audio"]["windows"][0]["duration"] if performance else 0
    camera_cut_track = None
    if performance and "Camera" in chosen:
        original_camera = next(obj.read() for obj in env.objects if obj.type.name == "PlayableDirector"
                               and obj.read().m_GameObject.read().m_Name == "Camera")
        def read_camera():
            native_shots, track_id = camera_shots(original_camera, spec["expectedCameraShots"])
            if abs(native_shots[-1]["end"] - inventory["Camera"]["windows"][0]["duration"]) > 0.001:
                unavailable["cameraTail"] = "The camera cut track does not span its native director window"
            return native_shots, track_id
        shots, camera_cut_track = optional_adapter("camera", read_camera, ([], None))
        if not shots:
            chosen.remove("Camera")
    monitor_cameras = 0
    background_canvases = 0
    for obj in env.objects:
        kind = obj.type.name
        if kind == "PlayableDirector":
            director = obj.read()
            go = director.m_GameObject.read()
            name = go.m_Name
            if name == "MasterTimeline" and lighting_master:
                select_supported_branches(director, lighting_master)
                allowed_directors = set(lighting_master) - {"BPM", "BPM Marker"}
                if mixed["source"] in allowed_directors:
                    allowed_directors.add(mixed["output"])
                director.m_ExposedReferences.m_References = [
                    (name, value) for name, value in director.m_ExposedReferences.m_References
                    if value.m_PathID and value.type.name == "PlayableDirector" and
                    value.read().m_GameObject.read().m_Name in allowed_directors
                ]
            if name == mixed["source"] and performance and name in inventory:
                from native_effect_tracks import effect_roots, restore_wind_links
                effects = effect_roots(director)
                restore_wind_links(director, effects)
                props = select_supported_branches(director, mixed_branches, effects)
                if props:
                    name = go.m_Name = mixed["output"]
                    go.save()
                    chosen.add(name)
            if name in chosen:
                bound.add(name)
                director.m_DirectorUpdateMode = 3
                if name == "Camera" and performance:
                    cut_track = camera_cut_track
                    # Sample the animation tracks without feeding a Cinemachine brain.
                    brain_binding, = (pair for pair in director.m_SceneBindings if pair.key.m_PathID == cut_track)
                    brain_binding.value.m_PathID = 0
            else:
                director.m_Enabled = 0
            director.m_InitialState = 0
            director.save()
        elif kind in {"Camera", "AudioSource", "AudioListener"}:
            component = obj.read()
            if live_monitor_camera(obj, component, chosen):
                monitor_cameras += 1
                continue
            component.m_Enabled = 0
            component.save()
        elif kind == "Canvas" and (screen_sources or export_titan):
            canvas = obj.read()
            name = canvas.m_GameObject.read().m_Name
            if name == "Overlay" and export_titan:
                canvas.m_Enabled = 0
                canvas.save()
            if name == background_canvas and screen_sources:
                canvas.m_Enabled = 0
                canvas.save()
                background_canvases += 1
        elif kind == "MonoBehaviour" and performance:
            component = obj.parse_monobehaviour_head()
            if component.m_GameObject.m_PathID and component.m_Script.m_PathID:
                try:
                    script = component.m_Script.read()
                except (KeyError, FileNotFoundError):
                    continue
                background_projection = (screen_sources and script.m_ClassName == "CampusLiveCanvasProjection" and
                                         component.m_GameObject.read().m_Name == background_canvas)
                if script.m_ClassName.startswith("Cinemachine") or script.m_ClassName == "VLCinemachineFocusPoint" or background_projection:
                    data = obj.read_typetree()
                    data["m_Enabled"] = 0
                    obj.save_typetree(data)
        elif kind == "Transform":
            transform = obj.read()
            if not transform.m_Father.m_PathID:
                game_object = transform.m_GameObject.read()
                if game_object.m_Name in (INACTIVE_ROOTS - {"CameraRoot"} - audience if performance else INACTIVE_ROOTS):
                    game_object.m_IsActive = False
                    game_object.save()
    if "Monitor" in chosen and monitor_cameras != 1:
        raise ValueError("Expected one offscreen monitor")
    if screen_sources and background_canvases != 1:
        raise ValueError("Expected one background canvas for CRI playback")
    if bound != chosen:
        raise ValueError(f"unexpected Live director set: {sorted(bound)}")
    output.mkdir(parents=True, exist_ok=True)
    bundle = next(iter(env.files.values()))
    scene = output / (f"{prefix}-stage-performance.bundle" if performance else f"{prefix}-stage-timeline.bundle")
    scene.write_bytes(bundle.save(packer="lz4"))
    collection = UnityPy.load(str(scene))
    spotlight_rotation_ownership = []
    if performance and spec.get("timelineOwnsSpotlightRotation"):
        # Reload the serialized scene so linked components see the committed hierarchy state.
        spotlight_rotation_ownership = preserve_authored_spotlight_rotation(
            collection, {tuple(path) for path in spec["timelineOwnsSpotlightRotation"]})
        patched, = collection.files.values()
        scene.write_bytes(patched.save(packer="lz4"))
        collection = UnityPy.load(str(scene))
    active = set()
    for obj in collection.objects:
        if obj.type.name == "PlayableDirector":
            d = obj.read()
            assert d.m_InitialState == 0
            if d.m_Enabled:
                assert d.m_DirectorUpdateMode == 3
                active.add(d.m_GameObject.read().m_Name)
        elif obj.type.name in {"Camera", "AudioSource", "AudioListener"}:
            component = obj.read()
            assert bool(component.m_Enabled) == (obj.type.name == "Camera" and "Monitor" in chosen and
                                                 component.m_GameObject.read().m_Name == "Monitor")
    assert active == chosen
    if lighting_master:
        packaged_master = read_master(collection)
        actual_targets = set(lighting_master) - {"BPM", "BPM Marker"}
        if mixed["source"] in actual_targets:
            actual_targets.remove(mixed["source"])
            actual_targets.add(mixed["output"])
        assert set(inspect_master(packaged_master)) == actual_targets
        bpm_names = {"BPM", "BPM Marker"}
        assert [t for t in track_inventory(packaged_master) if t["name"] in bpm_names] == [
            t for t in master_tracks if t["name"] in bpm_names]
    if props:
        prop_director, = (o.read() for o in collection.objects if o.type.name == "PlayableDirector"
                          and o.read().m_GameObject.read().m_Name == mixed["output"])
        assert [row["name"] for row in track_inventory(prop_director)] == props
    packaged_scene = scene_inventory(collection)
    assert source_scene["rendererShadowModes"] == packaged_scene["rendererShadowModes"]
    for name in ("Light", "VL.Rendering.VLActorShadow", "VL.Rendering.VLDOF", "VL.VLCinemachineFocusPoint"):
        before = {c["pathId"]: c["settings"] for c in source_scene["components"] if c["type"] == name}
        after = {c["pathId"]: c["settings"] for c in packaged_scene["components"] if c["type"] == name}
        assert before == after, name
    report = list(inventory.values())
    for row in report:
        name = row["name"]
        row["export"] = "included" if name in chosen else "pending"
        if name == mixed["source"] and props:
            row["export"] = "partial"
            row["includedBranches"] = props
            row["pendingBranches"] = [track["name"] for track in row["tracks"] if track["name"] not in props]
            if actor_sweat:
                row["adaptedBindings"] = actor_sweat
        elif name == "Audio" and performance:
            row["export"] = "external" if audio_source else "requires_external_audio"
        elif name == "Subtitle" and subtitles:
            row["export"] = "stage_subtitle_renderer"
        elif name == "Mob" and all(not track["clips"] and not track["children"] for track in row["tracks"]):
            row["export"] = "markers_only"
    audit_report = {
        "schemaVersion": 1, "source": timeline["id"], "masterTracks": master_tracks, "directors": report,
        "scene": source_scene,
        "equipmentBindings": equipment_bindings(inventory, source_scene),
        "build": {"activeDirectors": sorted(active), "objectTypes": packaged_scene["objectTypes"]},
        "dependencies": [row["id"] for row in assets if row is not timeline],
        "readyForVisualParity": False,
        "unavailableAdapters": unavailable,
        "screenSources": screen_sources,
        "nativeLightingMasterTracks": list(lighting_master),
        "timelineOwnedSpotlightRotation": spotlight_rotation_ownership,
        "titanChildDirectors": titan_children,
        "subtitleCueCount": len(subtitles),
        "backgroundFrame": background_frame,
        "directionalLight": directional,
        "actorLightAnchors": actor_lights,
        "actorLightLookAt": actor_light_look_at,
        "actorProps": actor_props,
        "actorSweat": actor_sweat,
        "renderChecks": {
            "shadow": "source lights, renderer flags and actor-shadow profiles retained; photography shadow pass and ground result unverified",
            "depthOfField": "source focus targets and depth-of-field profiles retained; photography focal-plane adapter needs visual comparison",
            "backdrop": "authored ScreenSpaceCamera canvas, CanvasScaler and plane-distance track retained; camera binding and compositing need game verification",
        },
    }
    if environment:
        if environment.stem != spec["stage"]:
            raise ValueError(f"Unexpected environment scene {environment.name}")
        audit_report["environmentScene"] = scene_inventory(UnityPy.load(stage_bundle_input(environment, game_cache)))
    (output.parent / "native-import-report.json").write_text(
        json.dumps(audit_report, separators=(",", ":")), encoding="utf-8")
    if audio_source:
        shutil.copy2(audio_source, output / spec["audio"])
    for source in screen_sources:
        if "stageMovie" in source:
            shutil.copy2(video_cache / source["md5"], output / source["stageMovie"])
    if performance:
        native_end = scene_duration
        profile = {
            "version": 1, "stage": spec["stage"], "timeline": scene.name,
            "audio": spec["audio"], "durationSeconds": native_end, "actorTracks": spec["actorTracks"], "cameraShots": shots,
            "actorProps": [{**row, "clips": [{key: value for key, value in clip.items()
                                              if key in ("start", "duration", "clipIn", "timeScale", "animation",
                                                         "motionAsset", "motionBundle", "constraint", "path", "branch",
                                                         "sourceWeights", "fieldSourceWeights", "weightCurves") and value is not None}
                                             for clip in row["clips"]]} for row in actor_props],
            "actorSweat": actor_sweat,
            "actorRigMotionBundles": [model_rig_bundle_name(name) for name in spec["actorRigMotionBundles"]],
            "actorLayout": actor_layout(assets, spec["layoutSource"], spec["actorTracks"]) if spec["layoutSource"] else [],
            "blackSceneSky": spec.get("blackSceneSky", False),
            "cameraRenderShadows": spec["cameraRenderShadows"],
            "nativeScreenSources": screen_sources,
            "actorLightAnchors": actor_lights,
            "actorLightLookAt": actor_light_look_at,
            "managedBackgroundClock": bool(screen_sources),
            "backgroundCanvas": background_canvas,
            "backgroundFrame": background_frame,
            "offscreenMonitor": "Monitor" in chosen,
            "nativeLightingMaster": bool(lighting_master),
            "nativeOverlayCanvas": "Overlay" if export_titan else "",
            "subtitleCues": subtitles,
            "focusVolumeLayer": 12,
            "nativeVolumeFog": any(source_scene["objectTypes"].get("VL.Rendering." + kind, 0)
                                   for kind in ("DepthFog", "SphereFog")),
            "directionalLight": directional,
        }
        tongue_overrides = spec.get("actorTongueOverrides", [])
        if tongue_overrides:
            profile["actorMotionVariants"] = [
                {
                    "slot": row["slot"],
                    "originalCharacter": row["character"],
                    "authoredMotion": row["motion"],
                    "bundle": "gakustage_no_tongue_" + row["motion"],
                    "asset": "gakustage_no_tongue_" + row["motion"],
                }
                for row in tongue_overrides
            ]
        from live_warmup import bake as bake_warmup
        bake_warmup(profile, scene)
        payload = json.dumps(profile, separators=(",", ":"))
        count = verify_cuts(original_cuts, json.loads(payload), timeline["id"])
        print(f"Verified native CRI: {timeline['id']} videos={len(original_cuts)} markers={count}")
        (output / (profile["stage"] + ".performance.json")).write_text(payload, encoding="utf-8")
        catalog = track_controls(source_track_graph, all_director_tracks(collection), profile,
                                 audit_report["equipmentBindings"])
        (output.parent / (profile["stage"] + ".tracks.json")).write_text(
            json.dumps(catalog, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")

    dependencies = [row for row in assets if row is not timeline]
    dependency_names = [row["id"] for row in dependencies]
    for row in dependencies:
        source = bundle_input(row, game_cache)
        destination = output / (row["id"] + ".bundle")
        if isinstance(source, bytes):
            destination.write_bytes(source)
        else:
            shutil.copy2(source, destination)
        if performance and row["id"] in spec["actorRigMotionBundles"]:
            name = model_rig_bundle_name(row["id"])
            stage_model_rig_motion(destination, output / (name + ".bundle"))
            dependency_names.append(name)
    if performance:
        for motion in sorted({row["motion"] for row in spec.get("actorTongueOverrides", [])}):
            source = output / (motion + ".bundle")
            name = "gakustage_no_tongue_" + motion
            stage_tongue_free_motion(source, output / (name + ".bundle"))
            dependency_names.append(name)
    (output / (scene.name + ".deps")).write_text("".join(name + ".bundle\n" for name in dependency_names), encoding="utf-8")
    print(f"Prepared {spec['sourceTimeline']}:", ", ".join(sorted(active)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audit", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--performance", action="store_true")
    parser.add_argument("--profile", type=Path, help="Explicit Native Stage profile for this Live")
    parser.add_argument("--environment", type=Path)
    parser.add_argument("--audio-source", type=Path)
    parser.add_argument("--game-cache", type=Path, help="Existing game root used to verify native CRI footage")
    parser.add_argument("--video-cache", type=Path, help="Isolated cache of original CRI resources by MD5")
    args = parser.parse_args()
    prepare(args.audit, args.output, args.performance, args.environment, args.audio_source,
            args.game_cache, args.profile, args.video_cache)

