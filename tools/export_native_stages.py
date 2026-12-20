import argparse
from pathlib import Path
import json
import re
import sqlite3

CATALOG_PATH = r"g:\Game\Gakumas MMD\Gakumas-Resource-Downloader\data\catalog.sqlite3"
OUT_PATH = r"g:\Game\Gakumas MMD\历史工作归档\03_功能构建与验证\GakuStage\data\native_live_stages.json"

CHAR_MAP = {
    "hski": "花海咲季",
    "ttmr": "月村手毬",
    "fktn": "藤田琴音",
    "amao": "有村麻央",
    "kllj": "葛城莉莉娅",
    "kcna": "仓本千奈",
    "ssmk": "紫云清夏",
    "shro": "筱泽广",
    "hrnm": "姬崎莉波",
    "hume": "花海佑芽",
    "jsna": "十王星南",
    "cmis": "秦谷美铃",
    "hmsz": "秦谷美铃",
    "hkne": "冰渡香名江",
    "atbm": "雨夜燕",
    "all": "全员曲",
}

PLACE_MAP = {
    "audition": "选拔赛主舞台",
    "courtyard": "学园中庭舞台",
    "outdoorstage": "户外演出舞台",
    "hifstage": "H.I.F 主舞台",
    "hall": "初星礼堂舞台",
    "arena": "竞技场舞台",
    "gym": "体育馆舞台",
    "pool": "泳池舞台",
    "beach": "海滨舞台",
    "school": "校舍舞台",
    "unitstage": "组合演出舞台",
    "livehouse": "Live House 舞台",
    "park": "公园舞台",
}

HIF_EXAM = "env_3d_prod_hifstage-00-00-noon"
ENDING_VENUES = {"courtyard", "rooftop", "schoolgarden"}
ENDING_DANCEROOM = "env_3d_adv_danceroom-00-00-noon"

TIME_MAP = {"noon": "白天", "evening": "黄昏", "night": "夜晚"}


def identify_music(code, number, titles):
    if code == "all":
        key = f"music-all-{number}-inst"
        title = re.sub(r"\s*\[Instrumental\]$", "", titles.get(key, "")).strip()
        return (key, title) if title else ("", "")
    if code == "unit":
        candidates = [(key, title) for key, title in titles.items()
                      if key.startswith("music-unit-") and key.endswith("-" + number)]
        return candidates[0] if len(candidates) == 1 else ("", "")
    key = f"music-char-{code}-{number}"
    return (key, titles[key]) if key in titles else ("", "")


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate the native stage catalog with local song metadata.")
    parser.add_argument("--music", type=Path, default=Path(
        "G:/Game/Normal/gakumas/gakumas-local/local-files/masterTrans/Music.json"))
    args = parser.parse_args()
    titles = {row["id"]: row.get("displayTitle") or row.get("title")
              for row in json.loads(args.music.read_text(encoding="utf-8-sig"))["data"]
              if row.get("id") and (row.get("displayTitle") or row.get("title"))}
    conn = sqlite3.connect(CATALOG_PATH)
    cur = conn.cursor()
    rows = cur.execute(
        "SELECT name, size, dependencies FROM entries WHERE (name LIKE ? AND name != ?) OR name = ? ORDER BY name",
        ("env_3d_live_%", "env_3d_live_hifstage-00-00-noon", HIF_EXAM),
    ).fetchall()

    timeline_ids = {row[0] for row in cur.execute("SELECT name FROM entries WHERE name LIKE 'tln_live_%'")}
    stages = []
    for name, size, deps_raw in rows:
        deps = json.loads(deps_raw) if deps_raw else []
        body = name[len("env_3d_live_") :]
        parts = body.split("-")
        time_tag = TIME_MAP.get(parts[-1], parts[-1]) if parts else ""
        match = re.match(r"^([a-z]+)(\d{3})$", parts[0])
        music_id, title, timeline = "", "", ""
        if match:
            code, number = match.groups()
            music_id, title = identify_music(code, number, titles)
            candidate = f"tln_live_{code}-{number}"
            if candidate in timeline_ids:
                timeline = candidate
        if match and match.group(1) in CHAR_MAP:
            code, num = match.group(1), match.group(2)
            who = CHAR_MAP[code]
            category = "全员 Live 舞台" if code == "all" else "角色个人曲舞台"
            display = f"{who} #{num} 舞台（{time_tag}）"
            assoc = f"关联：{who} 曲目 {num}"
        elif match and match.group(1) == "unit":
            num = match.group(2)
            category = "组合曲舞台"
            display = f"组合曲 #{num} 舞台（{time_tag}）"
            assoc = f"关联：组合曲 {num}"
        else:
            place = PLACE_MAP.get(parts[0], parts[0])
            variant = parts[1] if len(parts) > 2 else "00"
            category = "独立舞台"
            display = f"{place} {variant}（{time_tag}）"
            assoc = f"关联：通用场景 {parts[0]}"

        if name == HIF_EXAM:
            category = "考试舞台"
            assoc = "HIF · 第一战动作轴"

        stages.append(
            {
                "id": name,
                "displayName": display,
                "category": category,
                "association": assoc,
                "timeOfDay": time_tag,
                "sizeBytes": size,
                "dependencyCount": len(deps),
                "musicId": music_id,
                "musicTitle": title,
                "timelineAssetKey": timeline,
            }
        )

    for stage in stages:
        venue = stage["id"].removeprefix("env_3d_live_").split("-", 1)[0]
        if venue in ENDING_VENUES:
            stage["category"] = "结局舞台"
    size, deps_raw = cur.execute("SELECT size, dependencies FROM entries WHERE name = ?", (ENDING_DANCEROOM,)).fetchone()
    stages.append({
        "id": ENDING_DANCEROOM, "displayName": "舞蹈训练室（白天）", "category": "结局舞台",
        "association": "摄影场景 · 待核对结局版本", "timeOfDay": "白天",
        "sizeBytes": size, "dependencyCount": len(json.loads(deps_raw or "[]")),
        "musicId": "", "musicTitle": "", "timelineAssetKey": "", "referenceOnly": True,
    })
    content = json.dumps({"count": len(stages), "stages": stages}, ensure_ascii=False, indent=2) + "\n"
    for output in (Path(OUT_PATH), Path(__file__).resolve().parents[1] / "frontend/native_live_stages.json"):
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(content, encoding="utf-8")

    by_cat = {}
    for s in stages:
        by_cat[s["category"]] = by_cat.get(s["category"], 0) + 1
    print(f"TOTAL={len(stages)} | {by_cat}")
    for s in stages[:15]:
        print(f"- {s['displayName']} | {s['id']} | {s['association']} | {s['sizeBytes']/1048576:.2f} MB | deps={s['dependencyCount']}")


if __name__ == "__main__":
    main()
