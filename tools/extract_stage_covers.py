"""Extract in-game music jackets and Live preview covers for GakuStage cards."""
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import re
from pathlib import Path
import runpy
import sqlite3
from PIL import Image
import UnityPy
UnityPy.config.FALLBACK_UNITY_VERSION = "2022.3.21f1"

PROJECT = Path(__file__).resolve().parent.parent
WORKSPACE = PROJECT.parent.parent.parent
CATALOG = WORKSPACE / "Gakumas-Resource-Downloader/data/catalog.sqlite3"
STAGES_JSON = PROJECT / "frontend/native_live_stages.json"
OUT_DIR = PROJECT / "frontend/covers"
CACHE_DIR = PROJECT / "build/cover-cache"


def find_assets(db):
    rows = {
        r["name"]: dict(r)
        for r in db.execute(
            "SELECT id,name,size,md5,object_name,section FROM entries "
            "WHERE name LIKE 'img_general_music_jacket_%' OR name LIKE 'img_general_live_music-%'"
        )
    }
    return rows


def match_stage_covers(stage, rows):
    mid = stage.get("musicId") or ""
    if not mid:
        return None, None
    short = mid.replace("music-", "")
    short_no_inst = short.replace("-inst", "")

    jacket = None
    for cand in (
        f"img_general_music_jacket_{short}",
        f"img_general_music_jacket_{short}.png",
        f"img_general_music_jacket_{short_no_inst}",
        f"img_general_music_jacket_{short_no_inst}.png",
    ):
        if cand in rows:
            jacket = rows[cand]
            break
    if not jacket and short_no_inst.startswith("all-"):
        num = short_no_inst.split("-")[-1]
        for name, row in rows.items():
            if name.startswith("img_general_music_jacket_all-") and (
                name.endswith(f"-{num}") or name.endswith(f"-{num}.png")
            ):
                jacket = row
                break

    live = None
    unit = re.fullmatch(r"tln_live_unit-(\d+)", stage.get("timelineAssetKey", ""))
    if unit:
        number = unit[1]
        if jacket is None:
            matches = sorted(name for name in rows if re.fullmatch(
                rf"img_general_music_jacket_unit-[a-z0-9]+-{number}", name
            ))
            if len(matches) == 1:
                jacket = rows[matches[0]]
        previews = sorted(name for name in rows if re.fullmatch(
            rf"img_general_live_music-unit-[a-z0-9]+-{number}_true-end", name
        ))
        if previews:
            live = rows[previews[0]]
    elif short_no_inst.startswith("all-"):
        num = short_no_inst.split("-")[-1]
        for name, row in rows.items():
            if name.startswith("img_general_live_music-all-") and (
                f"-{num}_" in name or name.endswith(f"-{num}")
            ):
                if "true-end" in name or live is None:
                    live = row
                    if "hski" in name and "true-end" in name:
                        break
    else:
        for name, row in rows.items():
            if name.startswith("img_general_live_music-") and short_no_inst in name:
                if "true-end" in name or live is None:
                    live = row
                    if "true-end" in name:
                        break
    return jacket, live


def extract_webp(raw_path: Path, dest: Path):
    try:
        with Image.open(raw_path) as img:
            img = img.convert("RGB")
            dest.parent.mkdir(parents=True, exist_ok=True)
            img.save(dest, "WEBP", quality=88, method=4)
            return True
    except Exception:
        pass
    env = UnityPy.load(str(raw_path))
    for obj in env.objects:
        if obj.type.name in ("Texture2D", "Sprite"):
            data = obj.read()
            img = data.image
            if img is not None:
                img = img.convert("RGB")
                dest.parent.mkdir(parents=True, exist_ok=True)
                img.save(dest, "WEBP", quality=88, method=4)
                return True
    return False


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    download = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))
    cache = download["DownloadCache"](CACHE_DIR)

    with sqlite3.connect(CATALOG.as_uri() + "?mode=ro", uri=True) as db:
        db.row_factory = sqlite3.Row
        rows = find_assets(db)

    stages = json.loads(STAGES_JSON.read_text(encoding="utf-8"))["stages"]
    tasks = []
    for s in stages:
        jacket, live = match_stage_covers(s, rows)
        if jacket:
            tasks.append((jacket, OUT_DIR / f"{s['id']}_jacket.webp"))
        if live:
            tasks.append((live, OUT_DIR / f"{s['id']}_live.webp"))
        for cover in s.get("coverOptions", ()):
            character = cover["id"]
            if character:
                number = s["timelineAssetKey"].rsplit("-", 1)[-1]
                row = rows[f"img_general_live_music-unit-{character}-{number}_true-end"]
                tasks.append((row, OUT_DIR / f"{s['id']}_{character}_live.webp"))
        # Per-character covers for all-member songs (for vocal switching)
        mid = (s.get("musicId") or "").replace("music-", "").replace("-inst", "")
        if mid.startswith("all-"):
            num = mid.split("-")[-1]
            char_jackets = {}
            char_lives = {}
            for name, row in rows.items():
                m_j = re.fullmatch(rf"img_general_music_jacket_all-([a-z0-9]+)-{re.escape(num)}(?:\.png)?", name)
                if m_j:
                    char_jackets[m_j.group(1)] = row
                m_l = re.match(rf"img_general_live_music-all-([a-z0-9]+)-{re.escape(num)}(?:_|$)", name)
                if m_l:
                    ch = m_l.group(1)
                    if "true-end" in name or ch not in char_lives:
                        char_lives[ch] = row
            for ch, row in char_jackets.items():
                tasks.append((row, OUT_DIR / f"{s['id']}_{ch}_jacket.webp"))
            for ch, row in char_lives.items():
                tasks.append((row, OUT_DIR / f"{s['id']}_{ch}_live.webp"))

    print(f"Matched {len(tasks)} full-resolution cover images to extract...", flush=True)
    ok = 0
    failed = 0

    def worker(item):
        row, dest = item
        cache.fetch(row)
        decoded_path = cache.decode(row)
        return extract_webp(decoded_path, dest)

    with ThreadPoolExecutor(max_workers=8) as ex:
        futs = [ex.submit(worker, t) for t in tasks]
        for f in as_completed(futs):
            try:
                if f.result():
                    ok += 1
                else:
                    failed += 1
            except Exception as e:
                if failed < 3:
                    print(f"ERR [{type(e).__name__}]: {e}", flush=True)
                failed += 1
            if (ok + failed) % 20 == 0 or (ok + failed) == len(tasks):
                print(f"Progress: {ok + failed}/{len(tasks)} (ok={ok}, failed={failed})", flush=True)

    print(f"Done: ok={ok}, failed={failed}, output={OUT_DIR}", flush=True)


if __name__ == "__main__":
    main()
