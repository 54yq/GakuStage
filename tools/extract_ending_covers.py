from pathlib import Path
import json,io
from audit_native_lives import rows_from_catalog, local_source
from prepared_bundle_source import bundle_input
from extract_stage_covers import PROJECT,WORKSPACE,OUT_DIR,CACHE_DIR,Image,UnityPy

def ending_covers(cards,game):
    rows={r['name']:(k,r) for k,r in rows_from_catalog().items()}
    pairs=json.loads((PROJECT/'data/ending-thumbnails.json').read_text(encoding='utf8'))
    sources={(t,n.split('-')[2]):n for t,n in pairs}
    assert len(sources)==len(pairs)==138
    found={}
    for card in cards:
        for v in card['endingChoices']:
            name=sources[v['timeline'],v['actor']]
            assert name.split('_')[-1].split('-')[0]=='abcd'[int(v['version'][7:10])-1]
            k,r=rows[name]
            _,path=local_source(k,r,game/'octo/v1/400',[],[CACHE_DIR/'raw',WORKSPACE/'Gakumas-Resource-Downloader/data/cache/raw'])
            raw=bundle_input(dict(id=name,path=str(path),octoMd5=r['md5']))
            if raw.startswith(b'UnityFS'):
                obj,=[o for o in UnityPy.load(raw).objects if o.type.name=='Texture2D']
                im=obj.read().image
            else:
                im=Image.open(io.BytesIO(raw))
            w,h=im.size
            if (w,h)!=(256,128) and abs(w/h-16/9)>.02:raise ValueError((name,im.size))
            dest=OUT_DIR/(name+'.png')
            im.convert('RGB').save(dest,'PNG')
            v['thumbnailAssetId']=name
            found[name]=(w,h)
    assert len(found)==138
    return found
if __name__=='__main__':
    import collections
    game=WORKSPACE.parent/'Normal/gakumas'
    file=game/'GakuLoader/plugins/GakuStage/UI/native_live_stages.json'
    catalog=json.loads(file.read_text(encoding='utf8'))
    print(collections.Counter(ending_covers(catalog['endings'],game).values()))
    (PROJECT/'build/ending-1214/ending-catalog.json').write_text(json.dumps(catalog,ensure_ascii=False,indent=2),encoding='utf8')



