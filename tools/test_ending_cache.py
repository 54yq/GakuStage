from pathlib import Path
import json,sys,mmap,hashlib,wave,tempfile
import stage_prepare_worker as worker
import stage_offline_audio as audio
root=worker.ROOT
game=root.parents[3]
assets=root.parent/'Assets'
assert not list(assets.glob('*.bundle')) and not list(assets.glob('*.wav'))
requests={x.split()[0]:x.split() for x in (root/'requests.tsv').read_text().splitlines()}
ver={x.split()[0]:x.split() for x in (root/'versions.tsv').read_text().splitlines()}
ffmpeg=root.parent/'Tools/FFmpeg/ffmpeg.exe'
index=json.loads((root.parent/'NativeAudio.json').read_bytes())
done=set()
with tempfile.TemporaryDirectory() as tmp:
 for key,row in index.items():
  if '-ending-' not in key: continue
  _,target,source,path,*_=requests[key]
  _,sha,size,_=ver[target]
  if target not in done:
   tag='Local\\GakuStageTimeline-test-'+sha
   with mmap.mmap(-1,int(size),tagname=tag) as m:
    assert worker.prepare(root,target,sha,mapping=tag,native_path=path.replace('masked:',''))==0
    assert hashlib.sha256(m[:]).hexdigest()==sha
   done.add(target)
  stage,version=key.split('-ending-')
  dst=Path(tmp)/'sample.wav'
  start=row['start']+min(10,row['duration']/2)
  audio.main(game,stage,'ending-'+version,start,start+2,dst,ffmpeg)
  with wave.open(str(dst)) as f: assert f.getnframes()==96000 and any(f.readframes(96000)),key
  dst.unlink()
  print(key,flush=True)
assert not list(assets.glob('*.bundle')) and not list(assets.glob('*.wav'))
print('verified',len(done),sum('-ending-' in k for k in index))
