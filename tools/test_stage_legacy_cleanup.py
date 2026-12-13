"""Run only against the isolated copy built under build/stage-cleanup/fixture."""
from pathlib import Path
import json
import sys
from zipfile import ZipFile
import tempfile
import shutil

base = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve() if len(sys.argv)>1 else base / 'build'
stage = build/'stage-cleanup/fixture/GakuStage'
sys.path.insert(0, str(base/'tools'))
import stage_legacy_cleanup as cleanup

with tempfile.TemporaryDirectory(dir=build/'stage-cleanup') as folder:
    test = Path(folder)/'GakuStage'
    shutil.copytree(stage,test,ignore=shutil.ignore_patterns("Generated"))
    root = test/'Prepare'
    shutil.copyfile(base/'data/legacy-1.4.0.json',root/'legacy-1.4.0.json')
    (test/'UI/assets').mkdir(parents=True,exist_ok=True)
    (test/'UI/index.html').write_text('assets/new.js assets/new.css')
    for ext in ('js','css'):
        (test/'UI/assets'/('new.'+ext)).write_text('active')
    state = root/'Generated'
    assert not state.exists()
    def fail(*args):
        raise AssertionError(args)
    cleanup.run(root,fail)
    marker=state/cleanup.DONE
    assert marker.exists()
    marker.unlink()
    ledger=cleanup.catalog(root)
    original=ZipFile(next((build/'release-1.4.0').glob('*minimal.zip')))
    old=[]
    for name in ledger:
        path=test/'UI/assets'/name
        if name.endswith(('.js','.css')):
            path.write_bytes(original.read('GakuStage/UI/assets/'+name))
            old.append(path)
    for timeline in (False,True):
        for name,(size,sha,*rest) in sorted(ledger.items(),key=lambda item:item[1][0]):
            blob=build/'stage-assets/objects'/sha[:2]/sha
            if name.endswith('.bundle') and bool(rest)!=timeline and blob.is_file():
                path=test/'Assets'/name
                shutil.copyfile(blob,path)
                old.append(path)
                break
    assert len(old)==4
    print([p.name for p in old])
    stamp=state/(old[-1].name+'.stamp')
    stamp.write_text('registered')
    def decline(message,ask):
        print(message)
        assert ask and '3 个' in message and cleanup.amount(sum(p.stat().st_size for p in old[:3])) in message
        return False
    cleanup.run(root,decline)
    assert all(p.exists() for p in old) and not marker.exists()
    (state/'legacy-prompts.off').touch()
    marker.write_text('{"removed":17}')
    cleanup.run(root,decline)
    cleanup.run(root,decline)
    assert all(p.exists() for p in old)
    def confirm(message,ask=False):
        if ask:
            old[1].write_bytes(b'x'*old[1].stat().st_size)
        else: print(message)
        return True
    cleanup.run(root,confirm,manual=True)
    assert not old[0].exists() and old[1].exists() and not old[2].exists() and old[3].exists()
    cleanup.run(root,fail)
    assert marker.exists()
    messages = []
    cleanup.run(root,messages.append,manual=True)
    assert len(messages)==1 and "没有可释放" in messages[0]
    cleanup.run(root,fail)
    print('PASS')

