"""Package the repaired timelines, on-demand archive and track inspector metadata."""
from pathlib import Path
import sys
import json
import collections
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED
from stage_asset_store import blob, digest, checked

def encode(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode()


def package(store, work):
    patches = work / "patches"
    changes = {d["name"]:d for d in (json.loads(p.read_bytes()) for p in patches.glob("*.json"))}
    if not changes:
        raise ValueError("No changes")
    deliver = work / "plugins/GakuStage"
    (deliver / "Prepare").mkdir(parents=True, exist_ok=True)
    (deliver / "UI").mkdir(exist_ok=True)
    with ZipFile(store / "1.4.0-native.stagecache") as src:
        catalog = json.loads(src.read("catalog.json"))
        files = catalog["files"]
        timelines = json.loads(src.read("timelines.json"))
        updates = {}
        metadata = {}
        for key in files:
            if key.endswith(".performance.json") and "-vocal-" not in key:
                profile = json.loads(checked(key, blob(store,files[key]["sha256"]).read_bytes(),files[key]))
                metadata["GakuStage/Assets/"+profile["timeline"]] = profile["stage"]
        for name, item in changes.items():
            target = item["info"]
            timelines[name] = target["ref"]
            files[name] = {k:target[k] for k in ("sha256","bytes")}
            ui = "GakuStage/UI/" + metadata[name] + ".tracks.json"
            data = json.loads(checked(ui, blob(store,files[ui]["sha256"]).read_bytes(),files[ui]))
            ids = {"Other:"+str(t[0]) for t in item["tracks"]}
            for row in data["tracks"]:
                if row["id"] not in ids:
                    continue
                if row["state"] != "removed":
                    raise ValueError((name,row["id"]))
                row.update(installedTarget=row["target"], state="enabled", group=5, status="group", adapted=False)
                ids.remove(row["id"])
            if ids:
                raise ValueError((ui,ids))
            payload = encode(data)
            (work / "plugins" / ui).write_bytes(payload)
            files[ui] = {"bytes":len(payload),"sha256":digest(payload)}
            updates["objects/"+digest(payload)] = payload
            patch = (patches / target["ref"]["patch"]).read_bytes()
            if digest(patch) != target["ref"]["patch"]:
                raise ValueError(name)
            updates["patches/"+digest(patch)] = patch
        catalog["release"] = "1.5.0-effects"
        required = {"objects/"+v.get("recipe",v["sha256"]) for v in files.values()}
        required.update("patches/"+v["patch"] for v in timelines.values())
        dest = work / "1.5.0-effects.stagecache"
        with ZipFile(dest,"w",ZIP_DEFLATED,compresslevel=1) as out, ZipFile(deliver/"Prepare/timelines.zip","w") as split:
            out.writestr("catalog.json",encode(catalog))
            out.writestr("cache.json",src.read("cache.json"))
            out.writestr("timelines.json",encode(timelines))
            for key in sorted(required):
                if key in updates: data=updates[key]
                elif key in src.NameToInfo: data=src.read(key)
                else: continue
                if key.split("/")[1]!=digest(data):raise ValueError(key)
                if key.startswith("patches/"):
                    split.writestr(key[8:],data)
                    out.writestr(key,data,ZIP_STORED)
                else:out.writestr(key,data)
            split.writestr("targets.json",encode({Path(k).name:dict(files[k],ref=v) for k,v in timelines.items()}))
    from stage_timeline_versions import write_versions
    write_versions(deliver / "Prepare")
    with ZipFile(dest) as z:
        if z.testzip():raise ValueError("Archive verification failed")
    print(len(changes),len(timelines),dest.stat().st_size,digest(dest.read_bytes()))

if __name__=="__main__":
    package(*(Path(k) for k in sys.argv[1:]))

