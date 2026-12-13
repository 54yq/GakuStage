"""Compare retained Stage objects with their original Live by serialized file and path ID."""
from pathlib import Path
import sys, json, warnings, gc
from zipfile import ZipFile
from stage_cache_package import cached
from stage_asset_store import blob, checked
import UnityPy
warnings.simplefilter("ignore")
UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"

def inspect(raw, prepared):
    original = UnityPy.load(raw)
    stage = UnityPy.load(prepared)
    def index(e):
        return {(o.assets_file.name, o.path_id): o for o in e.objects}
    targets = index(stage)
    report = {"disabled": [], "images": [], "branches": [], "missing": {}, "unknown": []}
    def script(o):
        try:
            return o.parse_monobehaviour_head().m_Script.read().m_ClassName
        except Exception:
            return "unknown"
    def label(o):
        obj = o.read()
        return obj.m_Name if o.type.name == "GameObject" else obj.m_GameObject.read().m_Name
    for key, o in index(original).items():
        kind = o.type.name
        if key not in targets:
            report["missing"][kind] = report["missing"].get(kind, 0)+1
            continue
        dest = targets[key]
        changed = o.get_raw_data() != dest.get_raw_data()
        if kind == "MonoBehaviour" and o.serialized_type.node and any(
                n.m_Name == "targetCamera" for n in o.serialized_type.node.m_Children) and script(o)=="Monitor3DImage":
            im=o.read_typetree()
            source=o.assets_file.objects.get(im["targetCamera"]["m_PathID"])
            actor=o.assets_file.objects.get(im["virtualActorController"]["m_PathID"])
            pipeline=[]
            if source:
                for child in source.read().m_GameObject.read().m_Component[0].component.read().m_Children:
                    for c in child.read().m_GameObject.read().m_Component:
                        if c.component.type.name=="MonoBehaviour":
                            v=c.component.deref()
                            pipeline.append([script(v),v.read_typetree()["m_Enabled"],targets[(key[0],v.path_id)].read_typetree()["m_Enabled"]])
            report.setdefault("sources",[]).append([label(o),source.path_id if source else None,
                label(source) if source else None,label(actor) if actor else None,pipeline,
                o.read_typetree()["m_Enabled"],dest.read_typetree()["m_Enabled"]])
        if kind == "PlayableDirector" and label(o) == "Monitor":
            for pair in o.read().m_SceneBindings:
                if not pair.value.path_id or pair.value.type.name != "GameObject": continue
                go = pair.value.read()
                for c in go.m_Component:
                    image = c.component.deref()
                    if image.type.name != "MonoBehaviour" or script(image) != "Monitor3DImage": continue
                    d = image.read_typetree()
                    source = image.assets_file.objects.get(d["targetCamera"]["m_PathID"])
                    actor = image.assets_file.objects.get(d["virtualActorController"]["m_PathID"])
                    clips = pair.key.deref().read_typetree().get("m_Clips", [])
                    report["images"].append([go.m_Name, label(source) if source else None, label(actor) if actor else None,
                        [[round(v["m_Start"],4), round(v["m_Start"]+v["m_Duration"],4)] for v in clips]])
        if not changed: continue
        if kind not in {"LookAtConstraint","GameObject","MonoBehaviour","Camera","AudioListener","AudioSource","Canvas","PlayableDirector"}:
            report["unknown"].append(kind)
            continue
        try:
            a,b = o.read_typetree(),dest.read_typetree()
            component = script(o) if kind == "MonoBehaviour" else kind
            if a.get("m_Enabled", a.get("m_IsActive")) and not b.get("m_Enabled",b.get("m_IsActive")):
                report["disabled"].append([component,label(o)])
            if kind == "PlayableDirector":
                da,db = o.read(),dest.read()
                if len(da.m_ExposedReferences.m_References)!=len(db.m_ExposedReferences.m_References):
                    report["branches"].append([label(o),len(da.m_ExposedReferences.m_References),len(db.m_ExposedReferences.m_References)])
            if kind=="MonoBehaviour" and "m_Tracks" in a and a["m_Tracks"]!=b["m_Tracks"]:
                remain={v["m_PathID"] for v in b["m_Tracks"]}
                for ref in a["m_Tracks"]:
                    if ref["m_PathID"] not in remain:
                        obj=o.assets_file.objects[ref["m_PathID"]]
                        report["branches"].append([script(obj),obj.parse_monobehaviour_head().m_Name])
                        if script(obj) != "CampusDirectorControlTrack":
                            def visit(track):
                                data=track.read_typetree()
                                report.setdefault("removed",[]).append([script(track),data["m_Name"],data["m_Muted"],
                                    [[round(c["m_Start"],3),round(c["m_Duration"],3)] for c in data["m_Clips"]]])
                                for child in data["m_Children"]:
                                    visit(track.assets_file.objects[child["m_PathID"]])
                            visit(obj)
        except Exception as e:
            report["unknown"].append(str(e)[:100])
    return report

if __name__ == "__main__":
    store,cache,output = map(Path,sys.argv[1:])
    with ZipFile(store/"1.4.0-native.stagecache") as z:
        files=json.loads(z.read("catalog.json"))["files"]
        refs=json.loads(z.read("timelines.json"))
    with output.open("w",encoding="utf-8") as stream:
        for name,ref in refs.items():
            meta=files[name]
            data=checked(name,blob(store,meta["sha256"]).read_bytes(),meta)
            r=inspect(cached(cache,ref),data)
            print(json.dumps(dict(name=Path(name).name,**r),ensure_ascii=False),file=stream,flush=True)
            gc.collect()

