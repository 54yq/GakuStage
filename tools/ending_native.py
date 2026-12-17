"""Use ProduceLive and ProduceGroupLiveCommon environment IDs for normal B/C/D."""
from pathlib import Path
import hashlib
import json

ROOM = 'env_3d_lesson_danceroom-00-00-noon'
ENVIRONMENTS = json.loads((Path(__file__).resolve().parents[1]/'data/ending-environments.json').read_text(encoding='utf8'))
PIPELINE = {'CinemachineTargetGroup','CinemachinePipeline','CinemachineTransposer','CinemachineComposer',
            'CinemachineBasicMultiChannelPerlin','CinemachineSmoothPath'}

def static_actor_layout(environment):
    """Export the original slot Transform when there is no layout animation."""
    import math
    layouts=[]
    for obj in environment.objects:
        if obj.type.name!='MonoBehaviour':
            continue
        head=obj.parse_monobehaviour_head()
        if not head.m_Script.m_PathID or head.m_Script.read().m_ClassName!='CampusActorLayout':
            continue
        ref=obj.read_typetree()['_dataArray'][0]['root']['transform']
        if ref['m_FileID']:
            raise ValueError('External actor mark')
        mark=obj.assets_file.objects[ref['m_PathID']].read()
        parent=mark.m_Father.read()
        if (mark.m_GameObject.read().m_Name!='Actor_00' or
            parent.m_GameObject.m_PathID!=head.m_GameObject.m_PathID or parent.m_Father.m_PathID):
            raise ValueError('Unexpected ending slot hierarchy')
        p,q,s=parent.m_LocalPosition,parent.m_LocalRotation,parent.m_LocalScale
        pos,rot=mark.m_LocalPosition,mark.m_LocalRotation
        if not all(abs(x)<1e-5 for x in (p.x,p.y,p.z,q.x,q.y,q.z,abs(q.w)-1,
                s.x-1,s.y-1,s.z-1,rot.x,rot.z,rot.y**2+rot.w**2-1)):
            raise ValueError('Ending needs full transform composition')
        values=[pos.x,pos.y,pos.z,0.,math.degrees(2*math.atan2(rot.y,rot.w)),0.]
        if not all(map(math.isfinite,values)):
            raise ValueError('Invalid ending transform')
        layouts.append([[[0.,0.,0.,0.,v]] for v in values])
    if len(layouts)!=1:
        raise ValueError('Expected one CampusActorLayout')
    return layouts

def room_index(game, output):
    from audit_native_lives import rows_from_catalog, local_source
    cache = game/'octo/v1/400'
    rows = rows_from_catalog()
    root = next(k for k,r in rows.items() if r['name']==ROOM)
    ordered = {}
    def visit(k):
        if k in ordered:
            return
        row = rows[k]
        for child in row['children']:
            visit(child)
        _,src = local_source(k,row,cache,[])
        raw = src.read_bytes()
        if hashlib.md5(raw).hexdigest()!=row['md5']:
            raise ValueError(row['name'])
        name = row['name']+'.bundle'
        ref = src.relative_to(cache).as_posix()
        prefix = '' if raw.startswith(b'UnityFS') else 'masked:'
        ordered[k]=(name, prefix+ref, str(len(raw)), hashlib.sha256(raw).hexdigest())
    visit(root)
    (output/(ROOM+'.bundle.deps')).write_text(''.join(v[0]+'\n' for k,v in ordered.items() if k!=root),encoding='utf8')
    (output/(ROOM+'.bundle.octo.tsv')).write_text(''.join('\t'.join(v)+'\n' for v in ordered.values()),encoding='utf8')

def restore_switcher(source, prepared, destination):
    import UnityPy
    UnityPy.config.FALLBACK_UNITY_VERSION='6000.0.77f1'
    native=UnityPy.load(source)
    stage=UnityPy.load(str(prepared))
    def objects(env):
        return {(o.assets_file.name,o.path_id):o for o in env.objects if o.type.name=='MonoBehaviour'}
    dest=objects(stage)
    cams=[]
    for key,o in objects(native).items():
        head=o.parse_monobehaviour_head()
        if not head.m_GameObject.m_PathID or not head.m_Script.m_PathID:
            continue
        script=head.m_Script.read().m_ClassName
        if script=='CampusCameraSwitcher':
            for ref in o.read_typetree()['_switchableCameras']:
                a=o.assets_file.objects[ref['m_PathID']].read_typetree()
                camera=o.assets_file.objects[a['virtualCamera']['m_PathID']]
                director=o.assets_file.objects[a['director']['m_PathID']].read()
                name=camera.read().m_GameObject.read().m_Name
                assert director.m_GameObject.read().m_Name==name
                cams.append(name)
        if script in PIPELINE:
            dest[key].set_raw_data(o.get_raw_data())
    if cams!=['CM vcam'+str(i) for i in range(6)]:
        raise ValueError((prepared,cams))
    destination.write_bytes(next(iter(stage.files.values())).save(packer='lz4'))
    return len(cams)
