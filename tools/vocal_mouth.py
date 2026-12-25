"""Offline singer-specific mouth fitting. No audio is written or downloaded."""
import io
import wave
from collections import defaultdict

import numpy as np
import UnityPy


def mouth_groups(variants):
    groups = defaultdict(list)
    for row in variants:
        # Compare evaluated poses, ignoring serialization, tangent noise and redundant keys.
        end = max(keys[-1][0] for _, keys in row["weights"])
        frames = np.arange(round(end * 30) + 1) / 30
        pose = sample(row, frames, range(41, 84))
        groups[np.rint(pose * 10).astype("<i2").tobytes()].append(row["character"])
    return list(groups.values())


def sample(row, frames, channels):
    weights = dict(row["weights"])
    values = []
    for index in channels:
        curve = np.asarray(weights[index])
        keys = curve[np.searchsorted(curve[:, 0], frames, side="right") - 1]
        t = frames - keys[:, 0]
        values.append(((keys[:, 1] * t + keys[:, 2]) * t + keys[:, 3]) * t + keys[:, 4])
    return np.stack(values, axis=1)


def spectrum(raw, duration):
    env = UnityPy.load(raw)
    clip, = [o.read() for o in env.objects if o.type.name == "AudioClip"]
    data, = clip.samples.values()
    with wave.open(io.BytesIO(data)) as f:
        if (f.getframerate(), f.getnchannels(), f.getsampwidth()) != (48000, 2, 2):
            raise ValueError("Expected 48 kHz stereo PCM")
        frames = round(duration * 30)
        if abs(f.getnframes() - duration * 48000) > 12000:
            raise ValueError("Audio and director clocks differ")
        pcm = np.frombuffer(f.readframes(f.getnframes()), "<i2")
        # 50 ms Hann windows at the native 30 Hz animation clock.
        mono = pcm[:len(pcm)//8*8].reshape(-1, 8).mean(axis=1, dtype=np.float32) / 32768
        chunks = np.lib.stride_tricks.sliding_window_view(np.pad(mono, (300, 300 + max(0, frames * 400 - len(mono)))), 600)[::400]
        return np.fft.rfft(chunks[:frames] * np.hanning(600).astype("f")).astype("complex64")


def features(read, names, duration):
    if len(names) < 5:
        raise ValueError("At least five synchronized mixes needed to isolate the backing")
    matrix = np.stack([spectrum(read(n), duration) for n in names.values()])
    # Robust common backing estimate. No mouth or lyric data crosses singers.
    shared = np.median(matrix.real, axis=0) + 1j * np.median(matrix.imag, axis=0)
    bands = np.unique(np.geomspace(6, 251, 34).round().astype(int))
    out = {}
    for singer, mix in zip(names, matrix):
        residual = np.maximum(np.abs(mix - shared) - .12 * np.abs(shared), 0)
        residual = np.minimum(residual, np.abs(mix))
        power = np.add.reduceat(residual ** 2, bands, axis=1)[:, :-1]
        level = np.sqrt(power.sum(axis=1))
        level /= max(.001, np.percentile(level, 95))
        color = np.log1p(300 * power / np.maximum(power.sum(axis=1, keepdims=True), .01))
        out[singer] = level, color
    return out

# CombinedFaceMesh b_mouth.mouth_001..204, in the game's VLActorFaceModel order.
MOUTH = range(41, 84)
SHAPES = (61, 63, 64, 65, 66, 67, 71)


def prototypes(voice, row):
    level, color = voice
    poses = sample(row, np.arange(len(level)) / 30, SHAPES)
    winners = poses.argmax(axis=1)
    labels, centers = [], []
    for col, channel in enumerate(SHAPES):
        mask = (level > .36) & (poses[:, col] >= 60) & (winners == col)
        if mask.sum() >= 15:
            labels.append(channel)
            centers.append(color[mask].mean(axis=0))
    if len(labels) < 4:
        raise ValueError("Insufficient independent mouth shapes for " + row["character"])
    centers = np.stack(centers)
    centers -= centers.mean(axis=0)
    return labels, centers / np.maximum(.01, np.linalg.norm(centers, axis=1, keepdims=True)), color.mean(axis=0)


def smooth(values):
    padded = np.pad(values, ((1, 1), (0, 0)), mode="edge")
    return (padded[:-2] + 2 * padded[1:-1] + padded[2:]) / 4


def fit(voice, model):
    level, color = voice
    labels, centers, mean = model
    scores = smooth((color - mean) @ centers.T)
    # Penalize rapid switches, without imposing a common syllable schedule.
    cost = scores[0].copy()
    back = []
    identity = np.eye(len(labels)) * 2.5
    for row in scores[1:]:
        choices = cost[:, None] + identity
        back.append(choices.argmax(axis=0))
        cost = row + choices.max(axis=0)
    sequence = [cost.argmax()]
    for choice in reversed(back):
        sequence.append(choice[sequence[-1]])
    gate = np.clip((level - .16) / .45, 0, 1)
    gate = np.maximum(gate, .65 * np.r_[gate[1:], 0])
    poses = smooth(np.eye(len(labels))[sequence[::-1]] * gate[:, None])
    out = {idx: poses[:, col] for col, idx in enumerate(labels)}
    out[42] = 1 - poses.sum(axis=1)
    return out


def keys(values):
    # Keep the edges of plateaus. Linear segments cannot overshoot a pose.
    v = np.rint(values * 100).astype(int)
    changes = np.flatnonzero(np.diff(v))
    frames = np.unique(np.r_[0, changes, changes + 1, len(v) - 1])
    result = []
    for a, b in zip(frames[:-1], frames[1:]):
        result.append([round(a.item() / 30, 7), 0, 0, round(float((v[b]-v[a])*30/(b-a)), 5), v[a].item()])
    result.append([round((len(v)-1)/30, 7), 0, 0, 0, v[-1].item()])
    return result


def fit_duplicates(variants, common, models, voices, selected):
    groups = mouth_groups(variants + [dict(character="common", weights=common)])
    shared = {s for group in groups if len(group) > 1 for s in group} - {"common"}
    shared &= selected
    for row in variants:
        singer = row["character"]
        if singer not in shared:
            continue
        fitted = fit(voices[singer], models[singer])
        for channel in row["weights"]:
            idx = channel[0]
            if idx in MOUTH:
                channel[1] = keys(fitted[idx]) if idx in fitted else [[0, 0, 0, 0, 0]]
    checked = mouth_groups(variants + [dict(character="common", weights=common)])
    if any(len(group) > 1 and selected.intersection(group) for group in checked):
        raise ValueError("Duplicate mouths after fitting")
    return sorted(shared)
