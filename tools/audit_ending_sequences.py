"""Check full ending records before selecting Live playback resources."""
from collections import Counter
from pathlib import Path
import hashlib,json,sqlite3
from audit_native_lives import CATALOG

DATA=Path(__file__).resolve().parents[1]/'data'

def audit_sequences(game):
    records=json.loads((DATA/'ending-sequences.json').read_bytes())
    pairs=json.loads((DATA/'ending-thumbnails.json').read_bytes())
    assert sorted(pairs)==sorted([[r['timeline'],r['thumbnailAssetId']] for r in records])
    with sqlite3.connect(CATALOG.as_uri()+'?mode=ro',uri=True) as db:
        files={name:(idx,md5) for idx,name,md5 in db.execute(
            "SELECT id,name,md5 FROM entries WHERE section=4 AND (name LIKE 'adv_live_%' OR name LIKE 'sud_vo_adv_live_%')")}
    counts=Counter()
    for record in records:
        before,after=record['beforeAdvAssetId'],record['afterAdvAssetId']
        assert bool(before)==bool(after),record
        counts['three' if before else 'liveOnly']+=1
        for adv in (before,after):
            if not adv:continue
            for name in (adv+'.txt','sud_vo_'+adv+'.acb'):
                if name not in files:
                    counts['unlisted '+name[-3:]]+=1
                    continue
                idx,digest=files[name]
                cache=game/'octo/v1/400'
                path=cache/str(idx%10)/('R'+str(idx)).encode().hex().upper()/digest
                if not path.exists():path=cache/('R'+digest)
                if not path.exists():
                    counts['missing '+name[-3:]]+=1
                    continue
                raw=path.read_bytes()
                assert hashlib.md5(raw).hexdigest()==digest,name
                counts['verified '+name[-3:]]+=1
                if name.endswith('.txt'):
                    for tag in (b'actorlayoutgroup',b'actormotion',b'cameratween'):
                        counts[tag.decode()]+=int(b'['+tag in raw)
    print('Ending sequence audit (references only)',dict(counts))
    return counts

if __name__=='__main__':
    import sys
    audit_sequences(Path(sys.argv[1]))
