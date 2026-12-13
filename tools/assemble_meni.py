"""Assemble a standalone Stage package from local user assets, without modifying Motion."""
import argparse, hashlib, json, shutil, struct
from pathlib import Path
from import_show import read_formation

def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def assemble(loader, source, target):
    root = target / "meni-shuki-rush"
    files, versions = {}, {}
    def put(src, rel, dedup=False):
        digest = sha(src)
        if dedup and (rel.parts[0], digest) in versions:
            return versions[rel.parts[0],digest]
        dst = root / rel
        dst.parent.mkdir(parents=True,exist_ok=True)
        if not dst.exists():
            with src.open("rb") as inp, dst.open("xb") as out:
                shutil.copyfileobj(inp,out)
        if sha(dst)!=digest:
            raise ValueError(f"Conflicting file: {dst}")
        files[rel.as_posix()] = digest
        versions[rel.parts[0],digest] = rel.as_posix()
        return rel.as_posix()
    for name in ("Scenes","Motions","Cameras","Audio","Props","Lighting","Timelines","Lyrics","Covers","Sources","Extras"):
        (root/name).mkdir(parents=True,exist_ok=True)
    scene = "meni-shuki-rush-scene.bundle"
    put(loader/"plugins/GakuStage/ExternalStage"/scene,Path("Scenes")/scene)
    slots = {}
    for n in range(1,11):
        slot = f"Place{n:02}"
        src = loader/"PluginData/gakumotion/motions"/("cutt_son1156_"+slot)
        if not src.is_dir(): continue
        row = slots[slot] = {}
        for f in sorted(src.iterdir()):
            if not f.is_file(): continue
            category = {"camera.gkcamera":"Cameras","source_camera.vmd":"Cameras","song.wav":"Audio"}.get(f.name,"Motions")
            row[f.name] = put(f,Path(category)/slot/f.name,category!="Motions")
        if sha(source/("cutt_son1156_"+slot+".vmd")) != files[row["source.vmd"]]:
            put(source/("cutt_son1156_"+slot+".vmd"),Path("Sources")/(slot+".vmd"))
    for f in source.rglob("*"):
        if not f.is_file() or f.name.startswith("cutt_son1156_Place"): continue
        rel=f.relative_to(source)
        folder = "Sources"
        if rel.parts[0]=="Prop": folder="Props"
        elif f.name.endswith("_Stage.vmd"): folder="Timelines"
        elif f.suffix.lower()==".wav": folder="Audio"
        elif f.name.startswith("UmaCamera"): folder="Cameras"
        put(f,Path(folder)/rel,folder in ("Audio","Cameras"))
    performance={f"motion{i}": row["motion.gkclip"] for i,row in enumerate(slots.values())}
    performance.update(camera=slots["Place01"]["camera.gkcamera"],audio=slots["Place01"]["song.wav"])
    performance["formation"]=read_formation(loader/"plugins/GakuMotion.VmdImporter.Native.dll",
                                             [root/row["motion.gkclip"] for row in slots.values()])
    if len(performance["formation"])!=10: raise ValueError("Expected ten verified motion origins")
    manifest = dict(version=1, performance=performance, name="Meni Shuki Rush",scene="Scenes/"+scene,slots=slots,sha256=files)
    data = json.dumps(manifest,ensure_ascii=False,indent=2).encode()
    path=root/"stage.json"
    if not path.exists(): path.write_bytes(data)
    assert path.read_bytes()==data
    print(len(slots),len(files),sum((root/k).stat().st_size for k in files), {k:len(set(v.get(k) for v in slots.values())) for k in ("camera.gkcamera","song.wav","motion.gkclip")})

if __name__=="__main__":
    p=argparse.ArgumentParser()
    for key in ("loader","source","target"): p.add_argument(key,type=Path)
    assemble(**vars(p.parse_args()))
