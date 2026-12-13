"""Exercise library-only distribution and cleanup in a disposable fixture."""
from pathlib import Path
import tempfile
import shutil
from zipfile import ZipFile
import sys
import stage_legacy_cleanup as cleanup
from stage_resources import Library, NAME
from package_stage_on_demand import package, RUNTIME

installed = Path(sys.argv[1]).resolve()
build = Path(__file__).resolve().parents[1]/'build/stage-library'
with tempfile.TemporaryDirectory(dir=build) as tmp:
    plugins = Path(tmp)/'plugins'
    stage = plugins/'GakuStage'
    assets = stage/'Assets'
    assets.mkdir(parents=True)
    root = stage/'Prepare'
    shutil.copytree(installed/'Prepare',root,ignore=shutil.ignore_patterns('Generated'))
    # Share the installed codec so Windows can remove the fixture DLL at exit.
    codec = Library(installed/'Assets').zstd()
    Library.zstd = lambda self: codec
    (root/'Generated').mkdir()
    (stage/'UI').mkdir()
    shutil.copyfile(installed/'UI/index.html',stage/'UI/index.html')
    shutil.copyfile(installed/'StageOctoObjects.tsv',stage/'StageOctoObjects.tsv')
    shutil.copyfile(build/'Assets'/NAME,assets/NAME)
    db = Library(assets)
    names = db.keys()
    # Only the isolated fixture receives copies for the destructive branch.
    for name in names[:4]:
        (assets/name).write_bytes(db.unpack(name))
    custom = assets/names[0]
    raw = custom.read_bytes()
    modified = bytes([raw[0]^1])+raw[1:]
    custom.write_bytes(modified)
    assert db.read(names[0]) == modified
    cleanup.run(root,lambda *args:False,manual=True)
    assert len(list(assets.iterdir()))==5
    cleanup.run(root,lambda *args:True,manual=True)
    assert custom.read_bytes()==modified and len(list(assets.iterdir()))==2
    custom.write_bytes(raw)
    cleanup.run(root,lambda *args:True,manual=True)
    assert list(assets.iterdir())==[assets/NAME]
    assert not cleanup.release_items(root)
    output = Path(tmp)/'test.zip'
    for rel in RUNTIME:
        if not (stage/rel).exists():
            (stage/rel).parent.mkdir(exist_ok=True,parents=True)
            shutil.copyfile(installed/rel,stage/rel)
    (stage/'ExternalStage/private').mkdir()
    (stage/'ExternalStage/private/song.wav').write_bytes(b'private')
    panel = Path(sys.argv[2]) if len(sys.argv)>2 else installed/'UI'
    package(plugins,panel,build/'native/GakuStage.dll',output)
    with ZipFile(output) as z:
        assert not any('/private/' in n or '/Generated/' in n or n.endswith('.tracks.json') for n in z.namelist())
        assert 'GakuStage/Prepare/stage_resources.py' in z.namelist()
        assert z.read('GakuStage/Assets/'+NAME)==(assets/NAME).read_bytes()
        assert not any('GakuStage/Assets/'+n in z.namelist() for n in names)
    key=names[-1]
    last=assets/key
    last.write_bytes(db.unpack(key))
    with (assets/NAME).open('r+b') as f:
        f.seek(-1,2)
        pos=f.tell()
        b=f.read(1)
        f.seek(pos)
        f.write(bytes([b[0]^1]))
    try:
        cleanup.run(root,lambda *args:True,manual=True)
    except ValueError:
        pass
    else:
        raise AssertionError("Corruption was not detected")
    assert last.exists()
    print("PASS isolated copy detection, changed file, cancellation, library-only repack and corruption guard")
