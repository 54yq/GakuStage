from rebuild_stage_effects import *
from concurrent.futures import ProcessPoolExecutor
import re,collections,gc
root=Path('G:/Game/Normal/gakumas')
prep=root/'GakuLoader/plugins/GakuStage/Prepare'
cache=root/'octo/v1/400'
store=Path('build/stage-assets')
def inspect(data):
 name,meta=data
 ref=meta['ref']
 raw=cached(cache,ref)
 path=blob(store,meta['sha256'])
 if path.is_file(): out=checked(name,path.read_bytes(),meta)
 else:
  with ZipFile(prep/'timelines.zip') as z:out=restore_timeline(name,meta,ref,cache,z.read(ref['patch']))
 a,b=UnityPy.load(raw),UnityPy.load(out)
 idx={(o.assets_file.name,o.path_id):o for o in b.objects}
 overlays={};scripts=set();changed=collections.Counter();clips=[];extra=[]
 for o in a.objects:
  ty=o.type.name
  if ty=='MonoScript':
   n=o.read().m_ClassName
   if re.search('Camera|Screen|Lens|Overlay|Projection|Monitor|Image|Particle|Canvas|PostProcess|Blur|Filter|Flare',n):scripts.add(n)
  if ty!='MonoBehaviour':continue
  node=o.serialized_type.node
  if not node or not any(x.m_Name=='_scalerMagnification' for x in node.m_Children):continue
  if kind(o)!='CampusLiveCameraOverlay':continue
  dest=idx.get((o.assets_file.name,o.path_id))
  go=o.parse_monobehaviour_head().m_GameObject.read()
  ids=set()
  def add(tr):
   ids.add(tr.m_GameObject.m_PathID)
   for c in tr.m_Children:add(c.read())
  add(go.m_Component[0].component.read())
  overlays[o.path_id]=(go.m_Name,len(ids),dest is not None and dest.get_raw_data()==o.get_raw_data(),ids)
 if overlays:
  for o in a.objects:
   if o.type.name!='PlayableDirector':continue
   d=o.read();dn=d.m_GameObject.read().m_Name
   if not d.m_PlayableAsset.m_PathID:continue
   refs=dict(o.read_typetree()['m_ExposedReferences']['m_References'])
   bindings={p.key.m_PathID:p.value.m_PathID for p in d.m_SceneBindings}
   targets={i for _,_,_,ids in overlays.values() for i in ids}
   def inside(i):
    if i in targets:return True
    ob=o.assets_file.objects.get(i)
    return ob and ob.type.name in ('Animator','ParticleSystem','Transform','ParticleSystemRenderer') and ob.read().m_GameObject.m_PathID in targets
   keys={str(k):v['m_PathID'] for k,v in refs.items() if v['m_PathID'] in targets}
   slots={k:v for k,v in bindings.items() if inside(v)}
   if not keys and not slots:continue
   asset=d.m_PlayableAsset.deref()
   after=idx.get((o.assets_file.name,o.path_id))
   other=dict(after.read_typetree()['m_ExposedReferences']['m_References']) if after else {}
   live=after.read().m_Enabled if after else False
   def walk(q,path,muted,kept):
    tr=asset.assets_file.objects[q['m_PathID']];t=tr.read_typetree()
    path=path+'/'+t['m_Name'];muted=muted or t['m_Muted']
    for c in t['m_Clips']:
     if not c['m_Asset']['m_PathID']:continue
     ca=asset.assets_file.objects[c['m_Asset']['m_PathID']].read_typetree()
     key=str(ca.get('sourceGameObject',{}).get('exposedName',''))
     target=keys.get(key,slots.get(tr.path_id))
     if not target:continue
     match=key not in keys or other.get(key,{}).get('m_PathID')==target
     clips.append([dn,path,c['m_DisplayName'],round(c['m_Start'],4),round(c['m_Start']+c['m_Duration'],4),bool(muted),bool(kept and live and match),target])
    for child in t['m_Children']:walk(child,path,muted,kept)
   new=after.read().m_PlayableAsset.deref() if after else None
   roots={q['m_PathID'] for q in new.read_typetree()['m_Tracks']} if new else set()
   for q in asset.read_typetree()['m_Tracks']:walk(q,'',False,q['m_PathID'] in roots)
 return dict(name=name,scripts=sorted(scripts),overlays=[v[:3] for v in overlays.values()],clips=clips)
def run(x):
 try:return inspect(x)
 except Exception as err:
  import traceback
  return dict(name=x[0],error=traceback.format_exc())
 finally:gc.collect()
if __name__=='__main__':
 with ZipFile(prep/'timelines.zip') as z:targets=json.loads(z.read('targets.json'))
 with ProcessPoolExecutor(3) as pool,Path('build/stage-camera-overlay/audit.jsonl').open('w',encoding='utf8') as f:
  for r in pool.map(run,targets.items()):print(json.dumps(r,ensure_ascii=False),file=f,flush=True)

