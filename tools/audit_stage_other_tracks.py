import json,sys,warnings
from pathlib import Path
from zipfile import ZipFile
import UnityPy
from stage_cache_package import cached
warnings.simplefilter("ignore")
UnityPy.config.FALLBACK_UNITY_VERSION='6000.0.77f1'
store,cache,output=map(Path,sys.argv[1:])
with ZipFile(store/'1.4.0-native.stagecache') as z:
    refs=json.loads(z.read('timelines.json'))
rows=[json.loads(l) for l in (output/'full.jsonl').read_text(encoding='utf8').splitlines()]
details={}
for row in rows:
    name=row['name']
    if not name.endswith('-stage-performance.bundle'):continue
    wanted={(k,n) for k,n,m,c in row.get('removed',[]) if c and not m and k!='AnimationTrack'}
    if not wanted and not any(t=='CinemachineVolumeSettings' for t,n in row['disabled']):continue
    env=UnityPy.load(cached(cache,refs['GakuStage/Assets/'+name]))
    result=[]
    for o in env.objects:
        if o.type.name=='MonoBehaviour' and o.serialized_type.node and any(x.m_Name=='m_FocusTracking' for x in o.serialized_type.node.m_Children):
            d=o.read_typetree()
            if 'm_Profile' in d:
                result.append(['lens',o.read().m_GameObject.read().m_Name,d['m_Profile'],d['m_FocusTracking']])
        if o.type.name!='PlayableDirector':continue
        dr=o.read()
        if dr.m_GameObject.read().m_Name!='Other': continue
        exposed={str(k):v for k,v in dr.m_ExposedReferences.m_References}
        bound={q.key.path_id:q.value for q in dr.m_SceneBindings}
        def label(v):
            if not v or not v.path_id:return None
            ob=v.read()
            return (ob.m_GameObject.read() if hasattr(ob,'m_GameObject') else ob).m_Name
        def visit(asset,refs):
            for ref in refs:
                obj=asset.assets_file.objects[ref["m_PathID"]]
                tr=obj.read_typetree()
                kind=obj.parse_monobehaviour_head().m_Script.read().m_ClassName
                if (kind,tr['m_Name']) in wanted:
                    for c in tr['m_Clips']:
                        d=obj.assets_file.objects[c['m_Asset']['m_PathID']].read_typetree()
                        v=bound.get(obj.path_id)
                        for field in ('volume','m_SourceGameObject','sourceGameObject'):
                            if field in d:v=exposed.get(str(d[field]['exposedName']))
                        result.append([kind,tr['m_Name'],label(v),round(c['m_Start'],4),round(c['m_Start']+c['m_Duration'],4)])
                visit(asset,tr.get('m_Children',[]))
        asset=dr.m_PlayableAsset.deref()
        visit(asset,asset.read_typetree()['m_Tracks'])
    details[name]=result
(output/'omitted.json').write_text(json.dumps(details,indent=2,ensure_ascii=False),encoding='utf8')

