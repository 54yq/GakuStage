"""Build local Stage singer weights from verified, single-slot Octo motion variants."""
import argparse
import hashlib
import json
import re
import runpy
import sys
from pathlib import Path

import UnityPy
from vocal_mouth import features, fit_duplicates, mouth_groups, prototypes

from audit_native_lives import local_source
from prepare_native_bundles import INVENTORY, WORKSPACE
from prepare_native_faces import face_weights, motion, normalize_face_bindings, verify_stage_clock
from stage_resources import Library, NAME


class Archive(Library):
    def keys(self):
        return sorted(self.entries)

    def read(self, key):
        return self.unpack(key)


def encode(value):
    return json.dumps(value, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()


def weights(data, name, duration):
    env = UnityPy.load(data)
    actor = motion(env, name)
    face = actor.read_typetree()["faceAnimation"]
    ref = face["clip"]
    if ref["m_FileID"] or face["mask"]["m_PathID"] or face["customClip"]["m_PathID"]:
        raise ValueError(name)
    clip = actor.assets_file.objects[ref["m_PathID"]].read_typetree()
    if (abs(clip["m_MuscleClip"]["m_StopTime"] - duration) > .1 or clip["m_Events"]
            or clip["m_PPtrCurves"] or clip["m_ClipBindingConstant"]["pptrCurveMapping"]):
        raise ValueError(name)
    curves = face_weights(normalize_face_bindings(face, clip, actor.assets_file), clip)
    if not 0 < len(curves) <= 256 or any(len(keys) > 10000 for _, keys in curves):
        raise ValueError(name)
    return curves


def build(game, song, output, reference=None, edition=None, singers=None):
    sys.path.insert(0, str(WORKSPACE / "Gakumas-Resource-Downloader"))
    from catalog import decode_manifest
    manifest = max((game / "octo/pdb/400").glob("[0-9]*/octocacheevai"),
                   key=lambda p: int(p.parent.name))
    catalog = decode_manifest(manifest.read_bytes())
    rows = {x["name"]: x for x in catalog["entries"] if x["section"] == 2}
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    source = Archive(game / "GakuLoader/plugins/GakuStage/Assets")
    evidence = {}

    def read(name):
        row = rows[name]
        found = local_source(row["id"], row, game / "octo/v1/400", ())
        if not found:
            raise FileNotFoundError(name)
        raw = found[1].read_bytes()
        if hashlib.md5(raw).hexdigest() != row["md5"]:
            raise ValueError(name)
        evidence[name] = row["md5"]
        return unmask(raw, name)

    groups = {}
    pattern = re.compile(r"sud_music_live_" + re.escape(song) + r"-([a-z]{4})_(true|normal)-001")
    for key in source.entries:
        if not key.endswith((".performance.json", ".vocal.json")):
            continue
        profile = json.loads(source.unpack(key))
        match = pattern.fullmatch(profile.get("vocalResource", ""))
        if match and (not edition or match[2] == edition):
            groups.setdefault(match[2], []).append((key, profile, match[1]))

    if not groups:
        raise ValueError("No matching vocal profiles")
    output.mkdir(parents=True, exist_ok=True)
    overrides = {}
    fitted = {}
    models = {}
    audio_index = json.loads((source.assets.parent / "NativeAudio.json").read_bytes())

    def listen(names, duration):
        mapping = {v["resource"]: v for v in audio_index.values() if "resource" in v}
        for name in names.values():
            item = mapping[name]
            if abs(item["start"] - item["clipIn"]) > 1e-5:
                raise ValueError("Unsupported vocal offset: " + name)
        return features(read, names, duration)

    for kind, profiles in groups.items():
        suffix = "" if kind == "true" else "-normal-001"
        timeline = "tln_live_" + ("" if kind == "true" else "cmmn_") + song + suffix
        common = "mot_live_chr_cmmn_" + song + suffix + "_00_in"
        bases = [p for k, p, _ in profiles if k.endswith(".performance.json")]
        duration = bases[0]["durationSeconds"]
        if rows[common]["id"] not in rows[timeline]["dependencies"]:
            raise ValueError(common)
        verify_stage_clock(read(timeline), "Actor_00")
        original = weights(read(common), common, duration)
        channels = [idx for idx, _ in original]
        variants = []
        for singer in sorted({s for _, _, s in profiles}):
            name = f"mot_live_chr_cmmn_{song}-{singer}{suffix}_00_in"
            curves = weights(read(name), name, duration)
            if [idx for idx, _ in curves] != channels:
                raise ValueError(name)
            variants.append(dict(slot=0, character=singer, weights=curves))
        before = list(variants)
        collisions = mouth_groups(variants + [dict(character="common", weights=original)])
        roster_ids = {v["character"] for v in variants}
        selected = set(singers or roster_ids)
        if not selected <= roster_ids:
            raise ValueError("No source track for " + str(selected - roster_ids))
        if any(len(group) > 1 and selected.intersection(group) for group in collisions):
            if not reference:
                raise ValueError(f"Shared mouth curves {collisions}. Supply an independent --reference stage.")
            if not models:
                ref = json.loads(source.unpack(reference + ".performance.json"))
                roster = ref["actorFaceVariants"]
                if (ref["stage"] == bases[0]["stage"] or ref["actorTracks"] != ["Actor_00"]
                        or any(len(g) > 1 for g in mouth_groups(roster))):
                    raise ValueError("Reference must have separate single-slot singer curves")
                names = {r["character"]: audio_index.get(reference + "-vocal-" + r["character"], audio_index[reference])["resource"]
                         for r in roster}
                if any(not name.endswith("-" + who + "_true-001") for who, name in names.items()):
                    raise ValueError("Singer does not match reference audio")
                recordings = listen(names, ref["durationSeconds"])
                models = {r["character"]: prototypes(recordings[r["character"]], r) for r in roster}
            names = {s: p["vocalResource"] for _, p, s in profiles}
            variants = json.loads(encode(variants))
            fitted[kind] = fit_duplicates(variants, original, models, listen(names, duration), selected)
            print("Audio-fitted only:", fitted[kind], flush=True)
        for key, profile, singer in profiles:
            if (source.assets / key).exists() or profile["stage"] != bases[0]["stage"]:
                raise ValueError(key)
            if key.endswith(".performance.json"):
                if (profile["actorTracks"] != ["Actor_00"] or profile["durationSeconds"] != duration
                        or profile["timeline"] != timeline + "-stage-performance.bundle"
                        or profile.get("actorFaceVariants") not in (None, [], before, variants)):
                    raise ValueError(key)
                profile["actorFaceVariants"] = variants
            profile["vocalFaceChoices"] = [singer]
            overrides[key] = encode(profile)
        print(kind, len(profiles), len(variants), len(channels), duration, flush=True)

    # Leave loose development overrides outside the archive.
    with (output / NAME).open("xb") as dest:
        dest.write(source.build(overrides))
    check = Library(output)
    check.dll = source.zstd()
    if check.entries.keys() != source.entries.keys():
        raise ValueError("Unexpected Stage library inventory")
    for key in source.entries:
        if check.unpack(key) != (overrides[key] if key in overrides else source.unpack(key)):
            raise ValueError(key)
    (output / "audit.json").write_bytes(encode(dict(revision=catalog["revision"], sources=evidence,
                                                    profiles=sorted(overrides), fitted=fitted, reference=reference)))
    print("Verified", len(check.entries), "entries,", len(overrides), "updated")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("song")
    parser.add_argument("output", type=Path)
    parser.add_argument("--reference", help="Installed stage ID with unique, authored singer tracks")
    parser.add_argument("--edition", choices=("true", "normal"))
    parser.add_argument("--singer", action="append", help="Restrict duplicate fitting to the named singer(s)")
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    build(args.game, args.song, args.output, args.reference, args.edition, args.singer)
