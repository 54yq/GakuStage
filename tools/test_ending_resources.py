import sys, json, hashlib, collections, warnings
from pathlib import Path
sys.path.insert(0,'tools')
from ending_native import ENVIRONMENTS,ROOM,PIPELINE
import UnityPy
warnings.simplefilter('ignore')
UnityPy.config.FALLBACK_UNITY_VERSION='6000.0.77f1'
from PIL import Image
base=Path(sys.argv[1])
ui=Path(sys.argv[2]) if len(sys.argv)>2 else base/'UI'
assets=base/'Assets'
catalog=json.loads((ui/'native_live_stages.json').read_text(encoding='utf8'))
pairs=json.loads((Path(__file__).resolve().parents[1]/'data/ending-thumbnails.json').read_text(encoding='utf8'))
expected={(t,n.split('-')[2]):n for t,n in pairs}
assert [len(c['endingChoices']) for c in catalog['endings']]==[54,28,28,28]
versions=set()
for i,c in enumerate(catalog['endings'],1):
 for v in c['endingChoices']:
  n=v['timeline']
  assert v['version'].startswith(f'ending-{i:03d}-') and v['version'] not in versions
  versions.add(v['version'])
  img=expected.pop((n,v['actor']))
  assert img==v['thumbnailAssetId'] and img.split('_')[-1].split('-')[0]=='abcd'[i-1]
  with Image.open(ui/'covers'/(img+'.png')) as cover:
   w,h=cover.size
   assert (w,h)==(256,128) or abs(w/h-16/9)<.02
   cover.verify()
  p=json.loads((assets/(v['scene']+'-'+v['version']+'.performance.json')).read_text(encoding='utf8'))
  assert p['actorTracks']==['Actor_00'] and p['stage']==v['scene'] and p['timeline']==n+'-stage-performance.bundle'
  assert (assets/p['timeline']).is_file() and (assets/p['audio']).is_file()
  assert len(p['actorLayout'])==1 and len(p['actorLayout'][0])==6 and all(ch and ch[0][0]==0 for ch in p['actorLayout'][0])
  if i==1:
   assert p['cameraShots'] and all(len(s['optics']['localPose'])==7 and s['optics']['focal'] and s['focalLength']>=1 for s in p['cameraShots'])
assert not expected
print('PASS',len(versions),'covers, profiles, actors, audio and authored cuts')
count=collections.Counter()
seen=set()
for c in catalog['endings'][1:]:
 for v in c['endingChoices']:
  n=v['timeline']
  assert ENVIRONMENTS[n]==v['scene'] and n not in seen
  seen.add(n)
  profile=json.loads((assets/(v['scene']+'-'+v['version']+'.performance.json')).read_text(encoding='utf8'))
  assert profile['endingCameraCount']==6 and profile['stage']==v['scene'] and profile['timeline']==n+'-stage-performance.bundle'
  assert (assets/profile['audio']).is_file()
  raw=UnityPy.load(str(assets/profile['timeline']))
  from ending_native import static_actor_layout
  assert profile['actorLayout']==static_actor_layout(raw), n
  switch=[]
  def active(go):
   t=go.m_Component[0].component.read()
   return go.m_IsActive and (not t.m_Father.m_PathID or active(t.m_Father.read().m_GameObject.read()))
  for o in raw.objects:
   if o.type.name=='PlayableDirector' and o.read().m_GameObject.read().m_Name in ('Camera','Actor'):
    assert active(o.read().m_GameObject.read())
   if o.type.name!='MonoBehaviour':continue
   head=o.parse_monobehaviour_head()
   if not head.m_Script.m_PathID:continue
   cls=head.m_Script.read().m_ClassName
   if cls in PIPELINE:
    count[cls]+=int(o.read_typetree()['m_Enabled'])
   if cls!='CampusCameraSwitcher':continue
   assert active(head.m_GameObject.read())
   for ref in o.read_typetree()['_switchableCameras']:
    table=o.assets_file.objects
    entry=table[ref['m_PathID']].read_typetree()
    vc=table[entry['virtualCamera']['m_PathID']]
    d=table[entry['director']['m_PathID']].read()
    go=vc.read().m_GameObject.read()
    assert d.m_GameObject.m_PathID==vc.read().m_GameObject.m_PathID and active(go)
    assert not vc.read_typetree()['m_Enabled'] and not d.m_Enabled
    switch.append(go.m_Name)
    count['camera']+=1
    if d.m_PlayableAsset.m_PathID:count['director']+=1
  assert switch==['CM vcam'+str(i) for i in range(6)]
assert seen==set(ENVIRONMENTS)
refs=(assets/(ROOM+'.bundle.octo.tsv')).read_text().splitlines()
for line in refs:
 n,ref,size,sha=line.split('\t')
 raw=((base.parents[2]/'octo/v1/400')/ref.removeprefix('masked:')).read_bytes()
 assert raw.startswith(b'UnityFS') != ref.startswith('masked:'), n
 assert len(raw)==int(size) and hashlib.sha256(raw).hexdigest()==sha
assert [s.split('\t')[0] for s in refs]==(assets/(ROOM+'.bundle.deps')).read_text().splitlines()+[ROOM+'.bundle']
print('PASS',len(seen),len(refs),count)
