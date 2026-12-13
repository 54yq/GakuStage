"""Isolated regression test for managed timeline release."""
import hashlib
import tempfile
from pathlib import Path
import stage_legacy_cleanup as release
import stage_cache_package as cache

build = Path(__file__).resolve().parents[1] / 'build/stage-resource-release'
build.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(dir=build) as tmp:
    stage = Path(tmp)/"game/GakuLoader/plugins/GakuStage"
    p = stage/'Prepare'
    assets = stage/'Assets'
    state = p/'Generated'
    state.mkdir(parents=True)
    assets.mkdir()
    name = 'test.bundle'
    data = b'UnityFS' + bytes(200)
    sha = hashlib.sha256(data).hexdigest()
    file = assets/name
    receipt = state/(name+'.stamp')
    file.write_bytes(data)
    receipt.write_text(f"{sha} {len(data)} 123")
    (p/'requests.tsv').write_text(f"x {name} a b c d e")
    (p/'versions.tsv').write_text(f"header\n{name} {sha} {len(data)} -")
    (p/'stage_prepare_worker.py').write_text('--memory-v1')
    for suffix in ['.deps','.octo.tsv']:
        (assets/(name+suffix)).write_text('test')
    user = assets/'custom.bundle'
    user.write_bytes(data)
    release.package = lambda root: {name:dict(bytes=len(data),sha256=sha,ref={})}
    release.catalog = lambda root: {}
    release.candidates = lambda *args: []
    cache.cached = lambda *args: None
    assert not release.generated(p)
    cache.cached = lambda *args: b'ok'
    assert not release.generated(p,name)
    one, = release.generated(p)
    assert release.verify(p,one)==len(data)
    release.run(p,lambda *args:False,manual=True)
    assert file.exists() and receipt.exists()
    def modified(message,ask=False):
        if ask: file.write_bytes(bytes(len(data)))
        return True
    release.run(p,modified,manual=True)
    assert file.exists() and receipt.exists()
    file.write_bytes(data)
    release.run(p,lambda *args:True,manual=True)
    assert not file.exists() and not receipt.exists() and user.read_bytes()==data
    receipt.write_text(f"{sha} {len(data)} 123")
    orphan, = release.generated(p)
    file.write_bytes(data)
    assert release.verify(p,orphan,True) is None and receipt.exists()
    assert not release.generated(p,name)
    print('PASS missing source, active stage, decline, mutation, release, orphan race and user assets')
