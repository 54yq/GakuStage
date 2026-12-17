"""Restore original, full-duration stage control tracks in an existing Stage delta archive."""
import json, os, struct, sys
from pathlib import Path
from zipfile import ZipFile
import UnityPy
from native_stage_import import read_master, referenced_tracks, target_name, inspect_master
from stage_cache_package import cached
from stage_timeline_versions import write_versions

def reconnect(native, stage):
    source, dest = map(read_master, (native, stage))
    a, b = [m.m_PlayableAsset.deref() for m in (source,dest)]
    original, prepared = a.read_typetree(), b.read_typetree()
    keep = {row["m_PathID"] for row in prepared["m_Tracks"]}
    extra = {"Other","Effect","Environment","Crowd","Mob","AudiencePenlight"}
    refs = dict(source.m_ExposedReferences.m_References)
    keys = dict(dest.m_ExposedReferences.m_References)
    selected = []
    found = set()
    for row in original["m_Tracks"]:
        track, = referenced_tracks(a,[row])
        name = track.read().m_Name
        if track.path_id in keep:
            selected.append(row)
            continue
        if name not in extra:
            continue
        local, = referenced_tracks(b,[row])
        if local.get_raw_data()!=track.get_raw_data():
            raise ValueError("Modified control: "+name)
        clip, = track.read_typetree()["m_Clips"]
        child, = referenced_tracks(track,[clip["m_Asset"]])
        key = child.read_typetree()["directorReference"]["exposedName"]
        ref = refs[key]
        expected = "PropPresentation" if name=="Other" else name
        obj = dest.m_GameObject.deref().assets_file.objects[ref.m_PathID].read()
        if target_name(obj.m_GameObject)!=expected or not obj.m_Enabled or key in keys:
            raise ValueError("Invalid prepared director: "+name)
        keys[key]=ref
        selected.append(row)
        found.add(name)
    if found!=extra or len(selected)!=len(keep)+len(extra):
        raise ValueError("Incomplete master controls")
    prepared["m_Tracks"]=selected
    b.save_typetree(prepared)
    dest.m_ExposedReferences.m_References=[(k,v) for k,v in source.m_ExposedReferences.m_References if k in keys]
    dest.save()
    return stage.file.save(packer="lz4")

def build(root, out, name):
    os.environ["STAGE_ZSTD"]=str(root.resolve()/"libzstd.dll")
    from stage_timeline_delta import expand, digest, transform, restore_timeline
    cache=root.parents[3]/"octo/v1/400"
    UnityPy.config.FALLBACK_UNITY_VERSION="6000.0.77f1"
    out.mkdir(parents=True,exist_ok=True)
    if out.resolve()==root.resolve(): raise ValueError("Use a staging directory")
    with ZipFile(root/"timelines.zip") as z:
        targets=json.loads(z.read("targets.json"))
        meta=targets[name]
        ref=meta["ref"]
        old=ref["patch"]
        stage=restore_timeline(name,meta,ref,cache,z.read(old))
        raw=cached(cache,ref)
        target=reconnect(UnityPy.load(raw), UnityPy.load(stage))
        header,plain=expand(target)
        patch=struct.pack(">I",len(header))+header+transform(expand(raw)[1],plain)
        ref.update(expanded=len(plain),patch=digest(patch))
        meta.update(sha256=digest(target),bytes=len(target))
        if restore_timeline(name,meta,ref,cache,patch)!=target: raise ValueError("Delta roundtrip")
        source=inspect_master(read_master(UnityPy.load(raw)),False)
        restored=inspect_master(read_master(UnityPy.load(target)),False)
        for key,item in restored.items():
            if item["windows"]!=source["Other" if key=="PropPresentation" else key]["windows"]:
                raise ValueError(key)
        print("master:",list(restored))
        if len(restored)!=9: raise ValueError("Wrong number of child directors")
        with ZipFile(out/"timelines.zip","w") as dest:
            for entry in z.namelist():
                if entry not in ("targets.json",old): dest.writestr(entry,z.read(entry))
            if any(v["ref"]["patch"]==old for v in targets.values()): dest.writestr(old,z.read(old))
            dest.writestr(ref["patch"],patch)
            dest.writestr("targets.json",json.dumps(targets,separators=(",",":")))
    write_versions(out)
    oldrows={r[0]:r for r in (l.split() for l in (root/"versions.tsv").read_text().splitlines()[1:])}
    index=out/"versions.tsv"
    rows=index.read_text().splitlines()
    for i,line in enumerate(rows[1:],1):
        key,sha,size,_=line.split()
        _,prior,_,history=oldrows[key]
        history=sorted(({prior}|set(history.split(",")))-{"-",sha})
        rows[i]="\t".join([key,sha,size,",".join(history) or "-"])
    index.write_bytes(("\n".join(rows)+"\n").encode("ascii"))

if __name__=="__main__":
    build(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3])

