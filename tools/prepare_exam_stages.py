"""Prepare exam scenes from the installed cache without changing ending assets."""
import json
from pathlib import Path
import sqlite3
import UnityPy
from prepared_bundle_source import CATALOG, bundle_input
from stage_resources import Library
from stage_dependency_index import NativeIndex


def prepare(game, output):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    stage = game/'GakuLoader/plugins/GakuStage'
    assets = stage/'Assets'
    library = Library(assets)
    index = NativeIndex(CATALOG, game/'octo/v1/400', (stage/'StageOctoObjects.tsv').read_text('utf-8-sig'))
    output.mkdir(parents=True, exist_ok=True)
    with sqlite3.connect(CATALOG.as_uri()+'?mode=ro', uri=True) as db:
        rows = {i:(n, json.loads(deps)) for i,n,deps in db.execute(
            'select id,name,dependencies from entries where section=2')}

    def original(name):
        return UnityPy.load(bundle_input(dict(id=name, path='', octoMd5=index.rows[name+'.bundle'][1]), game))

    def idle(layout):
        scene = original(layout)
        root, = [o.read() for o in scene.objects if o.type.name=='GameObject' and o.read().m_Name.endswith('_idle-001')]
        transform = root.m_Component[0].component.read()
        group, = [p.read() for p in transform.m_Children if p.read().m_GameObject.read().m_Name=='ActorLayout']
        actor = group.m_Children[0].read()
        point = actor.m_LocalPosition
        assert abs(actor.m_LocalRotation.w-1)<1e-5
        return [round(v,5) for v in (point.x,point.y,point.z)]

    def resolve(key):
        try:
            return index.resolve(key)
        except FileNotFoundError:
            # A missing cache entry may have a separately verified download in the build root.
            import hashlib
            i,md5,size,obj=index.rows[key]
            source=output.parent/md5
            data=source.read_bytes()
            if len(data)!=size or hashlib.md5(data).hexdigest()!=md5:
                raise ValueError(key)
            index.objects[md5]=obj
            prefix='' if data.startswith(b'UnityFS') else 'masked:'
            rel=f"{i%10}/{('A'+str(i)).encode().hex().upper()}/{md5}"
            return f"{key}\t{prefix}{rel}\t{size}\t{hashlib.sha256(data).hexdigest()}"

    def scene_index(name):
        seen = {}
        def visit(i):
            if i in seen:
                return
            key,deps = rows[i]
            for dep in deps:
                visit(dep)
            seen[i]=key+'.bundle'
        visit(index.rows[name+'.bundle'][0])
        files=list(seen.values())
        (output/(name+'.bundle.deps')).write_text(''.join(f+'\n' for f in files[:-1]),encoding='utf8')
        (output/(name+'.bundle.octo.tsv')).write_text(''.join(resolve(f)+'\n' for f in files),encoding='utf8')
        print(name,len(files)-1)

    # Reuse the verified audition actor director. Never show its outdoor set indoors.
    donor = 'env_3d_live_audition-00-00-noon'
    profile = json.loads(library.read(donor+'.performance.json'))
    old = profile['timeline']
    scene = UnityPy.load(str(assets/old))
    for o in scene.objects:
        if o.type.name=='Transform':
            tr=o.read()
            go=tr.m_GameObject.read()
            if (not tr.m_Father.m_PathID or tr.m_Father.read().m_GameObject.read().m_Name=='MasterTimeline') and go.m_Name not in ('MasterTimeline','Actor'):
                go.m_IsActive=False
                go.save()
        elif o.type.name=='PlayableDirector':
            direct=o.read()
            if direct.m_GameObject.read().m_Name!='Actor':
                direct.m_Enabled=0
                direct.m_PlayableAsset.m_PathID=0
                direct.m_PlayableAsset.m_FileID=0
                direct.save()
    timeline='exam-actor-only.bundle'
    bundle,=scene.files.values()
    data=bundle.save(packer='lz4')
    check=UnityPy.load(data)
    assert [o.read().m_GameObject.read().m_Name for o in check.objects if o.type.name=='PlayableDirector' and o.read().m_Enabled]==['Actor']
    (output/timeline).write_bytes(data)
    for suffix in ('.deps','.octo.tsv'):
        (output/(timeline+suffix)).write_bytes(library.read(old+suffix))
    layout=[idle('scl_produce-02_audition_normal-0'+str(i)) for i in range(2)]
    layout.append(idle('scl_audition_normal-00'))
    print('idle positions',layout)
    for i in range(5):
        courtyard=i==4
        name='env_3d_live_courtyard-00-00-noon' if courtyard else f'env_3d_prod_audition-0{i}-00-noon'
        if not courtyard:
            scene_index(name)
        x,y,z=layout[2 if courtyard else i//2]
        marks=[[[[[0,0,0,0,a]] for a in (x+dx,y,z,0,0,0)]] for dx in (0,-1.2,1.2)]
        config=dict(profile,stage=name,timeline=timeline, nativeLightingMaster=False, cameraRenderShadows=True,
                    durationSeconds=profile['hifActorDuration'], hifActorMarks=marks)
        key=name+('-exam' if courtyard else '')
        (output/(key+'.performance.json')).write_text(json.dumps(config,separators=(',',':')),encoding='utf8')
    (output.parent/'StageOctoObjects.tsv').write_bytes(index.encode())


if __name__=='__main__':
    import sys
    prepare(Path(sys.argv[1]),Path(sys.argv[2]))
