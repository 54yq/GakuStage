"""Pack the original source-track reports by timeline, never by shared venue."""
from pathlib import Path
import gzip, hashlib, json

PROJECT = Path(__file__).resolve().parents[1]

def pack_ending_tracks(cards, packages):
    keys = {v['timeline'] for c in cards for v in c['endingChoices']}
    if len(keys) != 101:
        raise ValueError('Ending timeline set changed')
    blocks, entries = [], {}
    offset = 16384
    for key in sorted(keys):
        report, = (packages/key).glob('*.tracks.json')
        doc = json.loads(report.read_bytes())
        if doc['version'] != 1 or not doc['tracks']:
            raise ValueError(report)
        doc['stage'] = key
        raw = json.dumps(doc, ensure_ascii=False, separators=(',',':')).encode()
        block = gzip.compress(raw, mtime=0)
        entries[key] = [offset,len(block),hashlib.sha256(raw).hexdigest()]
        blocks.append(block)
        offset += len(block)
    header = json.dumps(dict(version=1,entries=entries),separators=(',',':')).encode()
    if len(header)>16384:
        raise ValueError('Ending track index overflow')
    (PROJECT/'data/ending-tracks.bin').write_bytes(header.ljust(16384)+b''.join(blocks))
    (PROJECT/'data/ending-cards.json').write_bytes(json.dumps(cards,ensure_ascii=False,indent=2).encode())

if __name__=='__main__':
    import sys
    pack_ending_tracks(json.loads(Path(sys.argv[1]).read_bytes())['endings'],Path(sys.argv[2]))
