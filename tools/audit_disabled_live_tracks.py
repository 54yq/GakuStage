from pathlib import Path
import json,zipfile,collections,csv,gc,sys
from concurrent.futures import ProcessPoolExecutor
from rebuild_stage_effects import cached,UnityPy,kind
from stage_timeline_delta import restore_timeline
game=Path('G:/Game/Normal/gakumas')
prep=game/'GakuLoader/plugins/GakuStage/Prepare/timelines.zip'
cache=game/'octo/v1/400'
def audit(pair):
 name,m=pair
 r=m['ref']
 with zipfile.ZipFile(prep) as z:data=restore_timeline(name,m,r,cache,z.read(r['patch']))
 src=UnityPy.load(cached(cache,r));dst=UnityPy.load(data)
 idx={(o.assets_file.name,o.path_id):o for o in dst.objects}
 def after(o):return idx.get((o.assets_file.name,o.path_id))
 rows=[];count=0;nodes={}
 def ancestry(f,k):
  if not k or k not in f.objects:return ('','')
  if (f.name,k) in nodes:return nodes[f.name,k]
  o=f.objects[k]
  if o.type.name!='GameObject':
   if o.type.name not in ['Transform','Animator','Light','MonoBehaviour','ParticleSystem','Camera','PlayableDirector','Renderer','MeshRenderer','RectTransform']:return ('','')
   go=o.parse_monobehaviour_head().m_GameObject if o.type.name=='MonoBehaviour' else o.read().m_GameObject
   if not go.path_id:return ('','')
   return ancestry(f,go.path_id)
  g=o.read();p=g.m_Component[0].component.read().m_Father
  prefix,reason=ancestry(f,p.path_id) if p.path_id else ('','')
  path=prefix+'/'+g.m_Name
  other=after(o)
  if not other:reason='missing object'
  elif g.m_IsActive and not other.read().m_IsActive:reason=reason or 'disabled '+path
  nodes[f.name,k]=(path,reason)
  return path,reason
 for o in src.objects:
  if o.type.name!='PlayableDirector':continue
  d=o.read()
  if not d.m_PlayableAsset.path_id:continue
  dn=d.m_GameObject.read().m_Name
  nxt=after(o)
  a=d.m_PlayableAsset.deref()
  if not hasattr(a,'read_typetree'):continue
  aa=after(a)
  keys=set(x['m_PathID'] for x in aa.read_typetree().get('m_Tracks',[])) if aa else set()
  def bindings(dr):return {s.key.path_id:s.value.path_id for s in dr.m_SceneBindings}
  b=bindings(d);bb=bindings(nxt.read()) if nxt else {}
  refs=dict(d.m_ExposedReferences.m_References);rr=dict(nxt.read().m_ExposedReferences.m_References) if nxt else {}
  _,off=ancestry(o.assets_file,d.m_GameObject.path_id)
  if not nxt or (d.m_Enabled and not nxt.read().m_Enabled):off='director off'
  def walk(x,path,muted,reason):
   nonlocal count
   k=x['m_PathID'];t=a.assets_file.objects[k];v=t.read_typetree()
   if 'm_Muted' not in v:return
   count+=1;path=path+'/'+v['m_Name'];muted=muted or v['m_Muted']
   tt=after(t);ch=set(c['m_PathID'] for c in v.get('m_Children',[]))
   if not tt:reason='missing track'
   elif tt.get_raw_data()!=t.get_raw_data():
    u=tt.read_typetree();ch={c['m_PathID'] for c in u.get('m_Children',[])}
    if u['m_Muted']:reason='muted'
    elif len(u['m_Clips'])<len(v['m_Clips']):reason='clips removed'
   if b.get(k) and bb.get(k)!=b[k]:reason='binding changed'
   dest,inactive=ancestry(o.assets_file,b.get(k))
   why='native muted' if muted else reason or inactive
   if why:rows.append([name,dn,path,kind(t),why,dest,len(v['m_Clips']),'',''])
   if not muted and not reason:
    for c in v['m_Clips']:
     i=c['m_Asset']['m_PathID']
     if not i:continue
     ca=a.assets_file.objects[i]
     if not any(s in ca.get_raw_data() for s in (b'ControlPlayable',b'VolumeTimeline',b'CampusLight')):continue
     for field in ('sourceGameObject','volume','_anchorReference'):
      z=ca.read_typetree();ref=z.get(field) or z.get('behaviour',{}).get(field)
      if not ref:continue
      key=ref['exposedName'];target=getattr(refs.get(key),'path_id',0)
      cur=getattr(rr.get(key),'path_id',0)
      label,missing=ancestry(o.assets_file,target)
      if target and cur!=target:missing='reference changed'
      if missing:rows.append([name,dn,path,field,missing,label,1,round(c['m_Start'],4),c['m_DisplayName']])
   for child in v.get('m_Children',[]):walk(child,path,muted,reason if child['m_PathID'] in ch else 'removed')
  for x in a.read_typetree().get('m_Tracks',[]):walk(x,'',False,off if x['m_PathID'] in keys else 'removed')
 gc.collect()
 return name,count,rows
if __name__=='__main__':
 out=Path('build/stage-disabled-tracks');out.mkdir(exist_ok=True)
 with zipfile.ZipFile(prep) as z:refs=json.loads(z.read('targets.json'))
 with ProcessPoolExecutor(3) as pool,(out/'tracks.jsonl').open('w',encoding='utf8') as f:
  tasks={k:pool.submit(audit,(k,v)) for k,v in refs.items()}
  for name,task in tasks.items():
   try:print(json.dumps(task.result(),ensure_ascii=False),file=f,flush=True)
   except Exception as ex:print(name,repr(ex),flush=True)


