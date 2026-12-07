"""Validate packaged vocal choices against installed base assets and produce a readable audition matrix."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_native_audio_face_editions import playable_pcm, read

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
parser.add_argument("plugins", type=Path)
args = parser.parse_args()
report = read(args.output / "native-audio-face-audit.json")
catalog = read(args.output / "native_performance_versions.json")
installed = args.plugins / "GakuStage.Assets"
local = args.output / "GakuStage.Assets"
published = {}
tested = Counter()
titles = {row["timelineAssetKey"].removeprefix("tln_live_"): row["musicTitle"]
          for row in read(args.plugins / "GakuStage.UI/native_live_stages.json")["stages"]
          if row.get("timelineAssetKey") and row.get("musicTitle")}


def asset(name):
    assert Path(name).name == name, name
    path = local / name
    if not path.is_file():
        path = installed / name
    assert path.is_file(), path
    return path


for stage, stage_report in report["stages"].items():
    base = read(asset(stage + ".performance.json"))
    original = read(installed / (stage + ".performance.json"))
    assert base["audio"] == original["audio"] and base["timeline"] == original["timeline"]
    entries = catalog.get(stage, [])
    ids = [row["id"] for row in entries]
    assert len(set(ids)) == len(ids)
    for delivery in stage_report["editions"]:
        if "pair" not in delivery or delivery["pair"] == "character_face_unavailable":
            continue
        edition = delivery["id"]
        assert edition in ids, (stage, edition)
        profile = read(asset(stage + "-" + edition + ".performance.json"))
        assert (profile["stage"], profile["performanceVersion"], profile["vocalResource"]) == (
            stage, edition, delivery["resource"])
        assert profile["vocalFaceChoices"][0] == delivery["face"]
        assert len(profile["vocalFaceChoices"]) == len(profile["actorTracks"])
        unaffected = set(original) - {"audio", "vocalResource", "vocalFaceChoices", "performanceVersion", "actorFaceVariants"}
        assert all(profile[field] == original[field] for field in unaffected), (stage, edition)
        assert playable_pcm(asset(profile["audio"]), profile["durationSeconds"]), profile["audio"]
        dependencies = asset(profile["timeline"] + ".deps").read_text("utf-8-sig").splitlines()
        for slot, code in enumerate(profile["vocalFaceChoices"]):
            if code == "none":
                continue
            bound, = (row for row in profile["actorFaceVariants"]
                      if row["slot"] == slot and row["character"] == code)
            assert bound["bundle"] + ".bundle" in dependencies and bound["weights"]
            asset(bound["bundle"] + ".bundle")
        published[delivery["resource"]] = (stage_report["title"], stage_report["timeline"], delivery["pair"])
        tested[delivery["pair"]] += 1

result = {"checkedChoices": sum(tested.values()), "faceKinds": dict(tested), "runtimeVerified": False}
(args.output / "offline-verification.json").write_text(json.dumps(result, indent=2), "utf-8")
with (args.output / "曲目音源与表情核查.csv").open("w", encoding="utf-8-sig", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(("曲目ID", "曲名", "音源资源", "版本", "歌手ID", "原生BGM绑定时间轴",
                     "原生表情动作（含角色位）", "Stage已生成音源选项"))
    for group, versions in sorted(report["songs"].items()):
        for row in sorted(versions, key=lambda row: row["resource"]):
            resource = row["resource"]
            title, _, kind = published.get(resource, (titles.get(group, ""), "", ""))
            verified = [ref for ref in row["nativeTimelineDependencies"] if ref.get("bgmBindings")]
            status = {"character_face": "角色专用表情", "authored_shared_face": "原生共用表情"}.get(kind)
            if not status:
                status = "待独立导入" if row["kind"] == "normal" and verified else "未发布该切换项"
            writer.writerow((group, title, resource, f'{row["kind"]}-{row["take"]}', row["singer"],
                             ", ".join(ref["timeline"] for ref in verified),
                             ", ".join(f'{ref["timeline"]}/{actor["track"]}: {actor["resource"]}'
                                       for ref in verified for actor in ref["actorBindings"] if actor["faceClipPathId"]),
                             status))
print(result)
