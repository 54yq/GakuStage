"""Build offline warmup updates into a separate directory, preserving resource layout."""
import hashlib
import json
from pathlib import Path
import sys
import gc
from zipfile import ZipFile
from stage_resources import Library, NAME
from live_warmup import attach


def build(assets, out, rows):
    lib = Library(assets)
    profiles = [k for k in lib.keys() if k.endswith('.performance.json')]
    changes, packed, used = {}, {}, set()
    def emit(key, raw, new):
        assert (assets/key).read_bytes() == raw
        (out/key).write_bytes(new)
        changes[key] = [hashlib.sha256(x).hexdigest() for x in (raw, new)]
    with (out/'validation.jsonl').open('w', encoding='utf8') as check:
        for key in profiles:
            raw = lib.read(key)
            p = json.loads(raw)
            name = p['timeline']
            used.add(name)
            attach(p, rows[name])
            plan = p['warmup']
            payload = json.dumps(plan,separators=(',',':')).encode()
            if 'warmup' in json.loads(raw):
                new = json.dumps(p,separators=(',',':'),ensure_ascii=False).encode()
            else:
                new = raw.rstrip()[:-1]+b',"warmup":'+payload+b'}'
            assert json.loads(new) == p
            check.write(json.dumps(dict(stage=p['stage'],timeline=name,warmup=plan))+'\n')
            if (assets/key).exists():
                assert key not in lib.entries
                emit(key,raw,new)
            else:
                packed[key]=new
    assert used==rows.keys()
    # Do not import loose ending variants into the shared archive.
    class Packed(Library):
        def keys(self):
            return list(self.entries)
        def read(self,key):
            return self.unpack(key)
    emit(NAME,lib.path.read_bytes(),Packed(assets).build(packed))
    verify=Library(out)
    verify.dll=lib.zstd()
    assert lib.entries.keys()==verify.entries.keys()
    for k in lib.entries:
        assert verify.unpack(k)==(packed[k] if k in packed else lib.unpack(k)),k
    vocals=[k for k in lib.keys() if k.endswith('.vocal.json')]
    for k in vocals:
        base=json.loads(lib.read(k))['stage']+'.performance.json'
        assert base in profiles and 'warmup' in json.loads(verify.read(base))
    (out/'changes.json').write_text(json.dumps(changes,indent=2))
    print(len(profiles),'profiles',len(used),'timelines',len(vocals),'vocals',len(lib.entries),'packed entries',
          sum((out/k).stat().st_size-(assets/k).stat().st_size for k in changes),'bytes added')


def scan_installed(assets):
    """Inspect each distinct timeline once. Restore missing timelines in memory only."""
    from stage_timeline_delta import restore_timeline
    from live_warmup import UnityPy, scan
    UnityPy.config.FALLBACK_UNITY_VERSION = '6000.0.77f1'
    lib = Library(assets)
    names = {json.loads(lib.read(k))['timeline'] for k in lib.keys() if k.endswith('.performance.json')}
    rows = {}
    with ZipFile(assets.parent/'Prepare/timelines.zip') as archive:
        targets = json.loads(archive.read('targets.json'))
        for index, name in enumerate(sorted(names)):
            if Path(name).name != name or not name.endswith('.bundle'):
                raise ValueError(name)
            meta = targets.get(name)
            file = assets/name
            if file.exists() and (not meta or hashlib.sha256(file.read_bytes()).hexdigest()==meta['sha256']):
                source = str(file)
            else:
                ref = meta['ref']
                source = restore_timeline(name, meta, ref, assets.parents[3]/'octo/v1/400', archive.read(ref['patch']))
            rows[name] = scan(source)
            del source
            if index % 4 == 0:
                gc.collect()
    return rows


if __name__=='__main__':
    assets,out=map(Path,sys.argv[1:3])
    assert assets.resolve()!=out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    build(assets,out,scan_installed(assets))
