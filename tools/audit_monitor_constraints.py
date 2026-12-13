"""Audit each shipped direct and indirect monitor binding against its Octo original."""
import sys,json,gc,warnings
from pathlib import Path
from zipfile import ZipFile
import UnityPy
from stage_cache_package import cached
from stage_timeline_delta import restore_timeline
warnings.simplefilter("ignore")
UnityPy.config.FALLBACK_UNITY_VERSION="6000.0.77f1"

def cameras(data):
    e=UnityPy.load(data)
    found=[]
    for o in e.objects:
        if o.type.name!="MonoBehaviour" or not o.serialized_type.node or not any(
                n.m_Name=="targetCamera" for n in o.serialized_type.node.m_Children):
            continue
        if o.parse_monobehaviour_head().m_Script.read().m_ClassName!="Monitor3DImage":
            continue
        objects=o.assets_file.objects
        row=o.read_typetree()
        def link(k):return objects.get(k["m_PathID"])
        source=link(row["targetCamera"])
        actor=link(row["virtualActorController"])
        go=source.read().m_GameObject.read()
        c=source.read_typetree()
        info=dict(screen=o.read().m_GameObject.read().m_Name,id=source.path_id,
                  camera=go.m_Name,enabled=c["m_Enabled"],focal=c["m_Lens"]["FocalLength"],
                  direct=actor.read().m_GameObject.read().m_Name if actor else None,
                  path=[],constraints=[],targets={})
        def path(t):
            chain=[]
            while t:
                g=t.m_GameObject.read()
                chain.append([g.m_Name,g.m_IsActive])
                t=t.m_Father.read() if t.m_Father.m_PathID else None
            return list(reversed(chain))
        for k in ["m_Follow","m_LookAt"]:
            ref=link(c[k])
            if ref:info["targets"][k]=path(ref.read())
        t=go.m_Component[0].component.read()
        info["path"]=path(t)
        while t:
            for component in t.m_GameObject.read().m_Component:
                child=component.component.deref()
                if child.type.name.endswith("Constraint"):
                    d=child.read_typetree()
                    info["constraints"].append(dict(type=child.type.name,owner=t.m_GameObject.read().m_Name,
                        enabled=d.get("m_Enabled"),active=d.get("m_Active"),weight=d.get("m_Weight"),
                        offset=d.get("m_TranslationOffset"),sources=[path(link(s["sourceTransform"]).read())
                        if link(s["sourceTransform"]) else [] for s in d.get("m_Sources",[])]))
            t=t.m_Father.read() if t.m_Father.m_PathID else None
        found.append(info)
    return sorted(found,key=lambda r:r["screen"])

def main(archive,cache,output):
    with ZipFile(archive) as z,output.open("w",encoding="utf8") as f:
        for name,meta in sorted(json.loads(z.read("targets.json")).items()):
            ref=meta["ref"]
            raw=cached(cache,ref)
            original=cameras(raw)
            prepared=cameras(restore_timeline(name,meta,ref,cache,z.read(ref["patch"]))) if original else []
            if original:print(name,len(original),flush=True)
            assert [(x["screen"],x["id"]) for x in original]==[(x["screen"],x["id"]) for x in prepared]
            print(json.dumps(dict(name=name,original=original,prepared=prepared)),file=f,flush=True)
            gc.collect()
if __name__=="__main__":
    main(*(Path(x) for x in sys.argv[1:]))

