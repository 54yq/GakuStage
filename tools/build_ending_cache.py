"""Build ending timeline deltas and audio recipes from the game's native bundles."""
import hashlib
import json
import sqlite3
import struct
import subprocess
import sys
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from prepare_native_bundles import CATALOG, PROJECT
from stage_cache_package import paths
from stage_native_layout import recipe
from stage_timeline_delta import decode_native, digest, expand, recovery_record, transform, rebuild_local, restore_timeline
from stage_timeline_versions import write_versions


def build(game, assets, output):
    stage = game/'GakuLoader/plugins/GakuStage'
    cache = game/'octo/v1/400'
    old = stage/'Prepare'
    prepare = output/'Prepare'
    prepare.mkdir(exist_ok=True, parents=True)
    profiles = {}
    recipes = {}
    for path in sorted(assets.glob('*-ending-*.performance.json')):
        p = json.loads(path.read_bytes())
        key = p['stage']+'-'+p['performanceVersion']
        assert path.name == key+'.performance.json'
        profiles[key] = p
        recipes.setdefault(p['stage'], {'versions':{}})['versions'][p['performanceVersion']] = dict(
            timeline=p['timeline'].removesuffix('-stage-performance.bundle'), audioResource=p['vocalResource'])
    cards = json.loads((PROJECT/'data/ending-cards.json').read_bytes())
    assert set(profiles) == {v['scene']+'-'+v['version'] for c in cards for v in c['endingChoices']}
    (output/'recipes.json').write_text(json.dumps(recipes))
    subprocess.run([sys.executable, str(PROJECT/'tools/build_native_audio_index.py'),output/'recipes.json',
                    assets,game,output/'ending-audio.json'], check=True)
    audio = json.loads((output/'ending-audio.json').read_bytes())
    assert audio.keys() == profiles.keys()
    for key, entry in audio.items():
        assert entry['resource'] == profiles[key]['vocalResource']
        assert any((cache/r['path']).is_file() and (cache/r['path']).stat().st_size == r['size']
                   and hashlib.md5((cache/r['path']).read_bytes()).hexdigest() == r['path'][-32:]
                   and r['object'] for r in entry['locations'])
    combined = json.loads((PROJECT/'data/native_audio_index.json').read_bytes())
    combined.update(audio)
    (output/'NativeAudio.json').write_bytes((json.dumps(combined,separators=(',',':'))+'\n').encode())
    # Include all alternate vocals in whole-library repair without forcing
    # the selected mount to load unrelated singers into Unity.
    from stage_dependency_index import NativeIndex
    objects = PROJECT/'data/stage_octo_objects.tsv'
    native = NativeIndex(CATALOG, cache, objects.read_text())
    sidecars = output/'Assets'
    sidecars.mkdir(exist_ok=True)
    grouped = {}
    for key, p in profiles.items():
        grouped.setdefault(p['timeline'],set()).add(audio[key]['resource']+'.bundle')
    for target, vocals in grouped.items():
        deps = (assets/(target+'.deps')).read_text().split()
        lines = [native.resolve(n) for n in dict.fromkeys(deps+sorted(vocals))]
        (sidecars/(target+'.octo.tsv')).write_bytes(('\n'.join(lines)+'\n').encode())
    (output/'StageOctoObjects.tsv').write_bytes(native.encode())
    requests = {line.split()[0]:line for line in (old/'requests.tsv').read_text().splitlines() if line.strip()}
    sources = {}
    with sqlite3.connect(CATALOG.as_uri()+'?mode=ro',uri=True) as db, ZipFile(old/'timelines.zip') as prev, ZipFile(
            prepare/'timelines.zip','w',ZIP_DEFLATED,compresslevel=2) as out:
        targets = json.loads(prev.read('targets.json'))
        for name in prev.namelist():
            if name != 'targets.json':
                out.writestr(name,prev.read(name))
        for key,p in profiles.items():
            target = p['timeline']
            name = target.removesuffix('-stage-performance.bundle')
            if target not in sources:
                k,md5,size,obj = db.execute('SELECT id,md5,size,object_name FROM entries WHERE section=2 AND name=?',(name,)).fetchone()
                rel = paths(k,md5)[0]
                raw = (cache/rel).read_bytes()
                assert hashlib.md5(raw).hexdigest()==md5 and len(raw)==size and obj
                decoded = decode_native(raw,name)
                original,base = expand(decoded)
                expected = (assets/target).read_bytes()
                header,plain = expand(expected)
                patch = struct.pack('>I',len(header))+header+transform(base,plain)
                recovery = recovery_record(base)
                layout = recipe(original,base)
                ref = dict(key=k,md5=md5,raw=digest(raw),header=decoded[:256].hex(),source=name,
                           patch=digest(patch),expanded=len(plain),recovery=digest(recovery),layout=digest(layout))
                meta = dict(bytes=len(expected),sha256=digest(expected),ref=ref)
                assert restore_timeline(target,meta,ref,cache,patch)==expected
                targets[target] = meta
                for data in (patch,recovery,layout):
                    if digest(data) not in out.NameToInfo:
                        out.writestr(digest(data),data)
                sources[target] = [target,name+'.bundle',('' if raw.startswith(b'UnityFS') else 'masked:')+rel,
                                   str(size),digest(raw),obj]
            requests[key]='\t'.join([key,*sources[target]])
        out.writestr('targets.json',json.dumps(targets,separators=(',',':')))
    (prepare/'requests.tsv').write_bytes(''.join(requests[k]+'\n' for k in sorted(requests)).encode())
    write_versions(prepare)
    with ZipFile(prepare/'timelines.zip') as z:
        for target,source in sources.items():
            assert rebuild_local(target,targets[target],cache,z,source[2].removeprefix('masked:'))==(assets/target).read_bytes()
    print('verified',len(profiles),len(sources),len(combined),len(requests))


if __name__ == '__main__':
    build(*(Path(arg).resolve() for arg in sys.argv[1:]))

