"""Check on-demand output against Live bindings and previous Stage objects, in isolation."""
import json, sys, tempfile, shutil, subprocess, warnings, csv
from pathlib import Path
from zipfile import ZipFile
from concurrent.futures import ProcessPoolExecutor
import UnityPy
from native_effect_tracks import effect_roots, kind
from stage_asset_store import checked, blob
from stage_cache_package import cached, paths
from rebuild_stage_effects import director, bindings, ids

warnings.simplefilter("ignore")


def check(args):
    store, game, fixture, name, target, previous = args
    runtime = fixture/"GakuLoader/plugins/GakuStage/Prepare"
    ref = target["ref"]
    source = paths(ref["key"],ref["md5"])[0]
    local = fixture/"octo/v1/400"/source
    local.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(game/"octo/v1/400"/source,local)
    subprocess.run([runtime/"python.exe","-I","-B","-X","utf8","stage_prepare_worker.py",name],
                   cwd=runtime, check=True, timeout=120)
    generated = checked(name,(runtime.parent/"Assets"/name).read_bytes(),target)
    before = UnityPy.load(checked(name,blob(store,previous["sha256"]).read_bytes(),previous))
    after = UnityPy.load(generated)
    native = UnityPy.load(cached(fixture/"octo/v1/400",ref))
    orig = director(native,"Other")
    new = director(after,"PropPresentation")
    old = director(before,"PropPresentation")
    allowed = {(v.assets_file.name,v.path_id) for v in [new.object_reader,new.m_PlayableAsset.deref()]}
    objects = {(o.assets_file.name,o.path_id):o for o in after.objects}
    assert len(objects)==len(before.objects)
    for obj in before.objects:
        key=(obj.assets_file.name,obj.path_id)
        if key not in allowed:
            assert objects[key].get_raw_data()==obj.get_raw_data(),(name,key,obj.type.name)
    roots=effect_roots(orig)
    added=roots.keys()-set(ids(old.m_PlayableAsset.deref()))
    assert set(ids(new.m_PlayableAsset.deref()))==set(ids(old.m_PlayableAsset.deref()))|added
    bound=set(bindings(new))
    assert not set(bindings(old))-bound
    exposed=dict(new.m_ExposedReferences.m_References)
    def target_of(v):
        x=v.read()
        return x.m_GameObject.read() if hasattr(x,"m_GameObject") else x
    links={q.key.path_id:q.value for q in new.m_SceneBindings}
    rows=[]
    for root in added:
        for obj in roots[root]:
            t=kind(obj)
            tr=obj.read_typetree()
            assert all(b in bound for b in bindings(orig) if b[0]==obj.path_id)
            for c in tr["m_Clips"]:
                data=obj.assets_file.objects[c["m_Asset"]["m_PathID"]].read_typetree()
                ptr=links.get(obj.path_id)
                for field in ("volume","sourceGameObject"):
                    if field in data:ptr=exposed[data[field]["exposedName"]]
                assert ptr and ptr.path_id,(name,t)
                go=target_of(ptr)
                components=[kind(x.component.deref()) for x in go.m_Component if x.component.type.name=="MonoBehaviour"]
                if t in ("ControlTrack","CampusVolumeTimelineTrack"):
                    assert "GlobalWindVolume" in components,(name,go.m_Name,components)
                rows.append([name,t,go.m_Name,round(c["m_Start"],4),round(c["m_Start"]+c["m_Duration"],4),tr["m_Muted"]])
    return rows


if __name__=="__main__":
    store,game,work=map(lambda x:Path(x).resolve(),sys.argv[1:])
    with ZipFile(store/"1.4.0-native.stagecache") as z:
        prev=json.loads(z.read("catalog.json"))["files"]
    with tempfile.TemporaryDirectory() as tmp:
        fixture=Path(tmp)
        root=fixture/"GakuLoader/plugins/GakuStage"
        shutil.copytree(game/"GakuLoader/plugins/GakuStage/Prepare",root/"Prepare")
        (root/"Assets").mkdir()
        shutil.copy2(work/"plugins/GakuStage/Prepare/timelines.zip",root/"Prepare/timelines.zip")
        with ZipFile(root/"Prepare/timelines.zip") as z:
            targets=json.loads(z.read("targets.json"))
        tasks=[(store,game,fixture,name,target,prev["GakuStage/Assets/"+name]) for name,target in targets.items()
               if target["sha256"]!=prev["GakuStage/Assets/"+name]["sha256"]]
        with ProcessPoolExecutor(max_workers=2) as pool, (work/"verified.csv").open("w",encoding="utf-8-sig",newline="") as report:
            w=csv.writer(report)
            w.writerow(["演出文件","原生轨道","绑定对象","开始秒","结束秒","原生静音"])
            for rows in pool.map(check,tasks):
                w.writerows(rows)
                report.flush()
        print("verified",len(tasks))

