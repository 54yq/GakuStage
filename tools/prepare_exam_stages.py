"""Prepare exam scenes from the installed cache without changing ending assets."""
import json
from pathlib import Path
import sqlite3
import UnityPy
from prepared_bundle_source import CATALOG, bundle_input
from stage_dependency_index import NativeIndex


def prepare(game, output):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    stage = game/'GakuLoader/plugins/GakuStage'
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

    def dependencies(name):
        seen = {}
        def visit(i):
            if i in seen:
                return
            key,deps = rows[i]
            for dep in deps:
                visit(dep)
            seen[i]=key+'.bundle'
        visit(index.rows[name+'.bundle'][0])
        return list(seen.values())

    def scene_index(name):
        files=dependencies(name)
        (output/(name+'.bundle.deps')).write_text(''.join(f+'\n' for f in files[:-1]),encoding='utf8')
        (output/(name+'.bundle.octo.tsv')).write_text(''.join(resolve(f)+'\n' for f in files),encoding='utf8')
        print(name,len(files)-1)

    scene_index("env_3d_prod_hifstage-00-00-noon")
    from prepare_hif_stage_effects import prepare as prepare_hif, EXAM_STAGE
    from prepare_standalone_venues import prepare as prepare_nia
    from live_warmup import bake
    donor = 'env_3d_live_audition-00-00-noon'
    prepare_nia(game, output.parent, output, output.parent/'nia.json', 'audition-00-00-noon')
    prepare_hif(game, output, output.parent/'hif.json', True)
    prepared_timelines = set()
    for venue in (EXAM_STAGE, donor):
        path = output/(venue+'.performance.json')
        profile = json.loads(path.read_bytes())
        old = profile['timeline']
        prepared_timelines.add(old)
        bake(profile, output/old)
        path.write_text(json.dumps(profile,separators=(',',':')),encoding='utf8')
        deps = (output/(old+'.deps')).read_text().splitlines()
        (output/(old+'.octo.tsv')).write_text(''.join(resolve(k)+'\n' for k in deps),encoding='utf8')

    # Reuse only the actor director in rooms with no battle timeline.
    profile = json.loads((output/(donor+'.performance.json')).read_bytes())
    old = profile['timeline']
    scene = UnityPy.load(str(output/old))
    for o in scene.objects:
        if o.type.name=='Transform':
            tr=o.read()
            go=tr.m_GameObject.read()
            if (not tr.m_Father.m_PathID or tr.m_Father.read().m_GameObject.read().m_Name=='MasterTimeline') and go.m_Name not in ('MasterTimeline','Actor'):
                go.m_IsActive=False
                go.save()
        elif o.type.name in ('Camera','VideoPlayer'):
            data=o.read_typetree()
            data['m_Enabled']=0
            if o.type.name=='VideoPlayer':
                data['m_PlayOnAwake']=False
                data['m_VideoClip']={'m_FileID':0,'m_PathID':0}
            o.save_typetree(data)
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
        # Keep the existing actor-only dependency closure free of movie and crowd bundles.
        lines=(output/(old+suffix)).read_text().splitlines()
        (output/(timeline+suffix)).write_text(''.join(k+'\n' for k in lines if not k.startswith(('crw_', 'eff_cav_mov_'))),encoding='utf8')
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
        config=dict(profile,stage=name,timeline=timeline, nativeLightingMaster=False, offscreenMonitor=False, cameraRenderShadows=True,
                    durationSeconds=profile['hifActorDuration'], hifActorMarks=marks)
        # These layouts are separate prefabs. Keep the variants mutually exclusive.
        group = 'mid-00' if courtyard else ('nia-0'+str(i) if i < 2 else None)
        if group:
            prefab = 'mdl_env_grp_audition-00_'+group
            track = 'exam-actor-'+group+'.bundle'
            deps = (output/(timeline+'.deps')).read_text().splitlines()
            deps = list(dict.fromkeys(deps + dependencies(prefab)))
            (output/track).write_bytes(data)
            (output/(track+'.deps')).write_text(''.join(k+'\n' for k in deps),encoding='utf8')
            (output/(track+'.octo.tsv')).write_text(''.join(resolve(k)+'\n' for k in deps),encoding='utf8')
            config.update(timeline=track, environmentPrefab=prefab)
        prepared_timelines.add(config['timeline'])
        bake(config, output/config['timeline'])
        key=name+('-exam' if courtyard else '')
        (output/(key+'.performance.json')).write_text(json.dumps(config,separators=(',',':')),encoding='utf8')
    from build_corrections import refresh_corrections
    from prepare_hif_stage_effects import SOURCE
    bindings = {}
    for scene in (EXAM_STAGE, donor, 'env_3d_live_courtyard-00-00-noon-exam',
                  *(f'env_3d_prod_audition-0{i}-00-noon' for i in range(4))):
        profile = json.loads((output/(scene+'.performance.json')).read_bytes())
        source = (SOURCE if scene == EXAM_STAGE else 'tln_audition_final-001_battle')+'.bundle'
        name, ref, size, sha = index.resolve(source).split()
        src = dict(name=name, relative=ref.removeprefix('masked:'), bytes=int(size),
                   sha256=sha, masked=ref.startswith('masked:'))
        selectors, previous = bindings.setdefault(profile['timeline'], (set(), src))
        if src != previous:
            raise ValueError('Conflicting timeline inputs: '+scene)
        selectors.add(profile['stage']+'.bundle')
    refresh_corrections(stage, game/'octo/v1/400', output, prepared_timelines, bindings)
    (output.parent/'StageOctoObjects.tsv').write_bytes(index.encode())


if __name__=='__main__':
    import sys
    prepare(Path(sys.argv[1]),Path(sys.argv[2]))
