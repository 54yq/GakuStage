"""Prepare local, selectable native vocal recordings against a Live's own BGM window."""
import argparse
import json
from hashlib import md5
from pathlib import Path
import re
import runpy
import tempfile
import wave

from audit_native_lives import local_source, rows_from_catalog
from native_live_audio import export_bgm
from prepare_native_bundles import WORKSPACE


NAMES = {
    "hski": "花海咲季", "ttmr": "月村手毬", "fktn": "藤田琴音", "amao": "有村麻央",
    "kcna": "仓本千奈", "kllj": "葛城莉莉娅", "ssmk": "紫云清夏", "shro": "筱泽广",
    "hume": "花海佑芽", "jsna": "十王星南", "hmsz": "秦谷美铃", "atbm": "雨夜燕", "hrnm": "姬崎莉波",
    "hkne": "冰渡香名江", "nasr": "根绪亚纱里",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--batch", required=True, type=Path)
    parser.add_argument("--cache", required=True, type=Path)
    parser.add_argument("--raw-cache", action="append", type=Path, default=[])
    parser.add_argument("--only", nargs="+", required=True)
    parser.add_argument("--catalog", required=True, type=Path)
    args = parser.parse_args()
    rows = rows_from_catalog()
    decoder = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    batch = json.loads((args.batch / "batch-results.json").read_text("utf-8"))["timelines"]
    catalog, report = {}, {}
    for live in args.only:
        stage = batch[live]["stage"]
        assets = Path(batch[live]["package"]) / "GakuStage.Assets"
        base = assets / (stage + ".performance.json")
        profile = json.loads(base.read_text("utf-8"))
        if not profile.get("actorTracks"):
            raise ValueError(f"{live} has no performance cast")
        inputs = args.batch / "inputs" / live
        pattern = re.compile(re.escape("sud_music_live_" + live.removeprefix("tln_live_")) + r"-([a-z0-9]+)_true-001$")
        report[live] = []
        with tempfile.TemporaryDirectory(dir=args.batch) as scratch:
            scratch = Path(scratch)
            versions = []
            for key, row in rows.items():
                match = pattern.fullmatch(row["name"])
                if not match:
                    continue
                character = match[1]
                edition = "vocal-" + character
                status = {"id": edition, "resource": row["name"]}
                report[live].append(status)
                source = local_source(key, row, args.cache, (), args.raw_cache)
                if not source:
                    status["status"] = "not_cached"
                    continue
                try:
                    origin, file = source
                    data = file.read_bytes()
                    if origin == "octo":
                        if md5(data).hexdigest() != row["md5"]:
                            raise ValueError("Vocal resource MD5 mismatch")
                        data = decoder(data, row["name"])
                    wav_name = live + "-" + edition + ".wav"
                    wav_path = scratch / wav_name
                    result = export_bgm(inputs, live, wav_path, profile["durationSeconds"],
                                        vocal={"id": row["name"], "data": data})
                    with wave.open(str(wav_path), "rb") as sound:
                        if (sound.getnchannels(), sound.getsampwidth()) != (2, 2):
                            raise ValueError("Stage requires stereo 16-bit PCM")
                        if not any(any(block) for block in iter(lambda: sound.readframes(4096), b"")):
                            raise ValueError("Decoded native vocal is silent")
                    wav_path.replace(assets / wav_name)
                    alternate = {**profile, "performanceVersion": edition, "audio": wav_name}
                    (assets / (stage + "-" + edition + ".performance.json")).write_text(
                        json.dumps(alternate, ensure_ascii=False), "utf-8")
                    item = {"id": edition, "label": NAMES.get(character, character) + " 演唱"}
                    versions.append((item, alternate))
                    status.update(result, status="prepared")
                except (LookupError, OSError, ValueError, wave.Error) as error:
                    status["status"] = f"{type(error).__name__}: {error}"
        if versions:
            authored_cab = batch[live].get("audio", {}).get("reason", "").split(" at ")[-1].split("/")[0]
            authored_ids = {row["id"] for row in report[live] if row.get("cab") == authored_cab}
            versions.sort(key=lambda pair: (pair[0]["id"] not in authored_ids, pair[0]["id"]))
            catalog[stage] = [item for item, _ in versions]
            base.write_text(json.dumps(versions[0][1], ensure_ascii=False), "utf-8")
        print(live, len(versions), "prepared native vocal versions", flush=True)
    args.catalog.parent.mkdir(parents=True, exist_ok=True)
    args.catalog.write_text(json.dumps(catalog, ensure_ascii=False, indent=2), "utf-8")
    (args.batch / "native-vocal-report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), "utf-8")


if __name__ == "__main__":
    main()
