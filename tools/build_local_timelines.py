"""Rebase Stage recipes onto verified current game data; preserve exact output IDs."""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from prepared_bundle_source import WORKSPACE
from stage_cache_package import paths
from stage_native_layout import recipe
from stage_timeline_delta import (decode_native, digest, expand, recovery_record, restore_timeline,
                                  transform, rebuild_local)


def build(root, output, game, manifest, verify_all=False, extra=None):
    sys.path.insert(0, str(WORKSPACE / 'Gakumas-Resource-Downloader'))
    from catalog import decode_manifest
    entries = {r['name']: r for r in decode_manifest(manifest.read_bytes())['entries'] if r['section']==2}
    cache = game / 'octo/v1/400'
    output.mkdir(parents=True, exist_ok=True)
    requests = []
    for line in (root/'requests.tsv').read_text('utf-8-sig').splitlines():
        key, target, bundle, *_ = line.split('\t')
        requests.append((key,target,bundle))
    sources = {}
    records = set()
    with ZipFile(root/'timelines.zip') as old, ZipFile(output/'timelines.zip','x',ZIP_DEFLATED,compresslevel=2) as out:
        old_names = set(old.namelist())
        targets = json.loads(old.read('targets.json'))
        for name, meta in sorted(targets.items(), key=lambda kv:kv[1]['ref']['source']):
            ref = meta['ref']
            native = ref['source']
            row = entries[native]
            relative = paths(row['id'], row['md5'])[0]
            path = next((cache/p for p in paths(row['id'],row['md5']) if (cache/p).is_file()),cache/relative)
            if not path.exists() and extra:
                path = extra / relative
            raw = path.read_bytes()
            if len(raw)!=row['size'] or hashlib.md5(raw).hexdigest()!=row['md5']:
                raise ValueError(path)
            decoded = decode_native(raw,native)
            original_header, base = expand(decoded)
            patch = old.read(ref['patch'])
            if digest(patch)!=ref['patch']:
                raise ValueError(name)
            if digest(raw)!=ref['raw']:
                original = restore_timeline(name,meta,ref,cache,patch)
                header, plain = expand(original)
                patch = struct.pack('>I',len(header))+header+transform(base,plain)
                print('rebased',name,len(patch),flush=True)
                del original,plain
            layout = recipe(original_header,base)
            record = recovery_record(base)
            ref.update(key=row['id'],md5=row['md5'],raw=digest(raw),header=decoded[:256].hex(),
                       patch=digest(patch),recovery=digest(record),layout=digest(layout))
            for data in (patch,record,layout):
                sha=digest(data)
                if sha not in records:
                    out.writestr(sha,data)
                    records.add(sha)
            sources[native+'.bundle'] = (('' if raw.startswith(b'UnityFS') else 'masked:')+relative,
                                         str(len(raw)),digest(raw),row['object_name'])
            del raw,decoded,base
        out.writestr('targets.json',json.dumps(targets,separators=(',',':')))
    with ZipFile(output/'timelines.zip') as archive:
        for name, meta in targets.items():
            ref = meta['ref']
            if ref['source']+'.bundle' not in sources:
                raise ValueError(name)
            if ref['patch'] not in old_names or verify_all:
                relative = paths(ref['key'],ref['md5'])[0]
                rebuild_local(name,meta,cache if (cache/relative).exists() else extra,archive,relative)
    package=(output/'timelines.zip').read_bytes()
    versions=(root/'versions.tsv').read_text('ascii').splitlines()
    versions[0]=f'#stage-v1\t{digest(package)}\t{len(package)}\t-'
    (output/'versions.tsv').write_bytes(('\n'.join(versions)+'\n').encode('ascii'))
    (output/'requests.tsv').write_bytes(''.join('\t'.join([k,t,b,*sources[b]])+'\n' for k,t,b in requests).encode('ascii'))
    print('verified',len(targets),len(sources),len(package))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for arg in ('root','output','game','manifest'):
        p.add_argument(arg,type=Path)
    p.add_argument('--verify-all',action='store_true')
    p.add_argument('--extra',type=Path)
    args=p.parse_args()
    build(args.root,args.output,args.game,args.manifest,args.verify_all,args.extra)
