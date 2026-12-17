"""Assemble local ending variants without replacing default venue or Live profiles."""
import hashlib, json, re, shutil, wave
from stage_resources import Library
from cri_marker_audit import native_cuts, verify_cuts
from pathlib import Path
from export_native_stages import CHAR_MAP
from ending_native import ENVIRONMENTS, room_index, restore_switcher
from prepared_bundle_source import bundle_input
from prepare_native_camera_optics import camera_optics, UnityPy
from apply_native_camera_optics import timeline_source
root=Path(__file__).resolve().parents[1]
work=root/'build/ending-1214'
game=root.parents[3]/'Normal/gakumas'
from audit_ending_sequences import audit_sequences
audit_sequences(game)
library=Library(game/'GakuLoader/plugins/GakuStage/Assets')
shared={}
for entry in library.entries:
    if entry.endswith('.bundle.octo.tsv'):
        for line in library.read(entry).decode().splitlines():
            name,ref,size,digest=line.split('\t')
            if ref.startswith('masked:'):
                shared[name]=line
output=work/'native/Assets'
output.mkdir(parents=True,exist_ok=True)
room_index(game,output)
def read(path):
    return json.loads(path.read_text(encoding='utf8'))
def write(path,data):
    path.write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf8')
songs={s['timelineAssetKey'][9:]:s for s in read(root/'frontend/native_live_stages.json')['stages'] if s['timelineAssetKey']}
cards=[dict(id='ending-0'+str(i),category='结局舞台',displayName=['结局 01','结局 02 · 天台','结局 03 · 学园花园','结局 04 · 训练室'][i-1],slots=1,endingChoices=[]) for i in range(1,5)]
used={}
def copy(f):
    if f.name in used:
        if used[f.name].read_bytes()!=f.read_bytes(): raise ValueError(f.name)
        return
    used[f.name]=f
    shutil.copyfile(f,output/f.name)
for folder in sorted((work/'packages').glob('tln_live_*normal-*')):
    name=folder.name
    code,num=name[9:].split('-normal-')
    song=code.split('_')[-1]
    source=folder/'Assets'
    base=read(next(source.glob('*.performance.json')))
    timeline=source/base['timeline']
    manifest=source/(timeline.name+'.deps')
    files=read(work/'inputs'/name/'prepared-files.json')
    raw=bundle_input(next(f for f in files if f['id']==name))
    UnityPy.config.FALLBACK_UNITY_VERSION='6000.0.77f1'
    expected_cuts=native_cuts(UnityPy.load(raw))
    if name in ENVIRONMENTS:
        base['stage']=ENVIRONMENTS[name]
        from ending_native import static_actor_layout
        if not base.get('actorLayout'):
            base['actorLayout']=static_actor_layout(UnityPy.load(raw))
        base['endingCameraCount']=restore_switcher(raw,timeline,output/timeline.name)
    else:
        # Ending A uses authored cuts. Static camera prefabs can contain a 0.001 mm placeholder.
        UnityPy.config.FALLBACK_UNITY_VERSION='6000.0.77f1'
        camera_optics(timeline_source(work/'inputs',name),base['cameraShots'])
        for shot in base['cameraShots']:
            if shot['focalLength'] < 1:
                shot['focalLength']=shot['optics']['focal'][0][-1]
        base['nativeFocusComposition']=True
        copy(timeline)
    from live_warmup import bake as bake_warmup
    bake_warmup(base, output/timeline.name)
    copy(manifest)
    refs=[]
    for name_dep in manifest.read_text().splitlines():
        if name_dep not in shared:
            copy(source/name_dep)
            continue
        line=shared[name_dep]
        _,ref,size,digest=line.split('\t')
        raw=(game/'octo/v1/400'/ref.split(':')[1]).read_bytes()
        assert len(raw)==int(size) and hashlib.sha256(raw).hexdigest()==digest
        refs.append(line)
    if refs:
        (output/(timeline.name+'.octo.tsv')).write_text('\n'.join(refs)+'\n',encoding='utf8')
    audio=list(source.glob('sud_music_live_*.wav')) if code.startswith('cmmn_') else [source/base['audio']]
    for wav in audio:
        singer=wav.stem.split('_normal')[0].split('-')[-1] if code.startswith('cmmn_') else code[:4]
        resource='sud_music_live_'+song+'-'+singer+'_normal-'+num
        assert (wav.stem==resource if code.startswith('cmmn_') else (source/(resource+'.bundle')).exists()),(name,resource)
        version='ending-'+num+'-'+singer+'-'+song
        assert re.fullmatch('[a-z0-9-]{1,40}',version)
        with wave.open(str(wav)) as stream:
            assert abs(stream.getnframes()/stream.getframerate()-base['durationSeconds'])<.001
        copy(wav)
        profile=dict(base,performanceVersion=version,audio=wav.name,vocalResource=resource)
        verify_cuts(expected_cuts,profile,name)
        write(output/(base['stage']+'-'+version+'.performance.json'),profile)
        cards[int(num)-1]['endingChoices'].append(dict(version=version,scene=base['stage'],actor=singer,
            label=CHAR_MAP[singer]+' · '+songs[song]['musicTitle'],artId=songs[song]['id'],
            timeline=name,duration=base['durationSeconds']))
for c in cards:
    c['endingChoices'].sort(key=lambda v:(list(CHAR_MAP).index(v['actor']),'-all-' in v['version'],v['version']))
assert [len(c['endingChoices']) for c in cards]==[54,28,28,28]
assert len(set(v['timeline'] for c in cards for v in c['endingChoices']))==101
ui=work/'native/UI'
ui.mkdir(exist_ok=True)
catalog=read(root/'frontend/native_live_stages.json')
from extract_ending_covers import ending_covers, OUT_DIR
(ui/'covers').mkdir(exist_ok=True)
for thumbnail in ending_covers(cards,game):
    shutil.copy2(OUT_DIR/(thumbnail+'.png'),ui/'covers')
from pack_ending_tracks import pack_ending_tracks
pack_ending_tracks(cards,work/'packages')
shutil.copy2(root/'data/ending-tracks.bin',ui)
catalog['endings']=cards
write(ui/'native_live_stages.json',catalog)
print(len(used),len(list(output.iterdir())))
