"""Build one GakuStage show from a local scene plus motion/camera/audio files."""
import argparse
import ctypes
import json
import os
import shutil
import stat
import tempfile
import wave
import zipfile
from pathlib import Path, PureWindowsPath

FOLDERS = "Scenes Motions Cameras Audio Props Lighting Timelines Lyrics Covers Sources Extras".split()

def unpack(src, root):
    if src.is_dir():
        for f in src.rglob("*"):
            if f.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                raise ValueError(f"Link not supported: {f}")
        return src
    with zipfile.ZipFile(src) as z:
        if len(z.infolist())>30000 or sum(f.file_size for f in z.infolist())>8*1024**3:
            raise ValueError("ZIP exceeds package limit")
        for f in z.infolist():
            rel = PureWindowsPath(f.filename)
            if rel.anchor or not rel.parts or any(k in ("..",".") or ":" in k or k.endswith((" ",".")) or
                    PureWindowsPath(k).is_reserved() for k in rel.parts):
                raise ValueError(f.filename)
            if f.is_dir(): continue
            path = root.joinpath(*rel.parts)
            path.parent.mkdir(parents=True,exist_ok=True)
            with z.open(f) as inp,path.open("xb") as out:
                shutil.copyfileobj(inp,out)
    return root

def convert(dll,work,body,camera,slot,scale):
    # Use the installed converter only. No library from an imported package is loaded.
    backend=ctypes.CDLL(str(dll.resolve(strict=True)),winmode=0x800)
    if backend.GkVmdImporter_AbiVersion()!=4: raise ValueError("VMD importer ABI v4 required")
    args=dict(motion_vmd=str(body),edit_dir="",morph_vmd="",disable_morph=False,
              motions_root=str(work/"converted"),transaction_root=str(work/"transaction"),title=slot,
              fps=30,source_fps=30,rebake_output=False,audio="",clear_audio=False,
              camera_vmd=str(camera or ""),clear_camera=False,camera_fps=60,camera_scale=scale,
              camera_root_registration="auto",log_path=str(work/"convert.log"),timing_jsonl=str(work/"timing.jsonl"))
    for key in ("motions_root","transaction_root"): Path(args[key]).mkdir(exist_ok=True)
    response=ctypes.create_string_buffer(16384)
    run=backend.GkVmdImport_Run
    run.argtypes=[ctypes.c_char_p,ctypes.c_char_p,ctypes.c_int32]
    rc=run(json.dumps(args,ensure_ascii=False).encode(),response,len(response))
    if rc: raise ValueError(response.value.decode(errors="replace"))
    return work/"converted"/slot

def read_formation(dll, clips):
    """Read verified source origins in the same basis as each baked root track."""
    if len(clips)<2 or not dll.is_file(): return {}
    if any(not (p.parent/"source.vmd").is_file() or p.name!="motion.gkclip" for p in clips): return {}
    backend=ctypes.CDLL(str(dll.resolve(strict=True)),winmode=0x800)
    origin=getattr(backend,"GkVmdFormation_ReadOrigin",None)
    if not origin: return {}
    origin.argtypes=[ctypes.c_char_p,ctypes.POINTER(ctypes.c_float)]
    points=[]
    for clip in clips:
        v=(ctypes.c_float*3)()
        if origin(str(clip.parent).encode(),v)!=0: return {}
        points.append(list(v))
    # Vertical registration is calculated against each target skeleton at playback.
    return {f"Place{i+1:02}":dict(x=p[0]-points[0][0],z=p[2]-points[0][2]) for i,p in enumerate(points)}

def create(args):
    target=args.output.resolve()
    source=args.source.resolve(strict=True)
    if target.exists() or target.is_relative_to(source): raise ValueError("Choose a new output directory outside the source")
    target.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent,prefix=".building-") as directory:
        work=Path(directory)
        os.environ["TEMP"]=os.environ["TMP"]=directory
        src=unpack(source,work/"unpacked")
        configs=list(src.rglob("stage.json"))
        if len(configs)>1: raise ValueError("Choose one show at a time")
        out=work/"built"
        if configs:
            shutil.copytree(configs[0].parent,out)
            config=json.loads((out/"stage.json").read_text(encoding="utf-8-sig"))
        else:
            for folder in FOLDERS: (out/folder).mkdir(parents=True)
            files=sorted(f for f in src.rglob("*") if f.is_file())
            def pick(suffix): return [p for p in files if p.suffix.lower() in suffix]
            def one(values,kind):
                if len(values)>1: raise ValueError(f"Multiple {kind} files. Specify a stage.json to select a version.")
                return values[0] if values else None
            def copy(f,folder):
                dest=out/folder/f.name
                dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(f,dest)
                return dest.relative_to(out).as_posix()
            dependencies=set()
            for index in pick((".deps",)):
                for dep in index.read_text(encoding="utf-8-sig").splitlines():
                    if not dep.strip(): continue
                    if PureWindowsPath(dep).name!=dep or ":" in dep or dep in (".",".."): raise ValueError(dep)
                    dependencies.add(index.parent/dep)
            scene=one([f for f in pick((".bundle",".unity3d")) if f not in dependencies],"scene")
            if not scene: raise ValueError("Export a Unity scene bundle first. PMX geometry alone cannot run in Unity.")
            config=dict(version=1,name=target.name,scene=copy(scene,"Scenes"))
            index=Path(str(scene)+".deps")
            if index.exists():
                copy(index,"Scenes")
                for dep in dependencies:
                    if dep.parent==scene.parent: copy(dep,"Scenes")
            perf={}
            if args.timeline:
                perf["embeddedTimeline"]=True
                if args.timeline!="*": perf["director"]=args.timeline
            cameras=pick((".gkcamera",))
            audio=one(pick((".wav",)),"audio")
            if audio: perf["audio"]=copy(audio,"Audio")
            clips=pick((".gkclip",))
            vmd=pick((".vmd",))
            cam=one([f for f in vmd if any(k in f.stem.lower() for k in ("camera","カメラ","镜头"))],"camera VMD")
            if not clips:
                bodies=[f for f in vmd if f!=cam and not any(k in f.stem.lower() for k in ("stage","ステージ","舞台"))]
                if len(bodies)>10: raise ValueError("Select up to ten character tracks")
                for i,body in enumerate(bodies):
                    slot=f"Place{i+1:02}"
                    folder=convert(args.converter,work,body,cam if i==0 else None,slot,args.scale)
                    clips.append(folder/"motion.gkclip")
                    if i==0 and cam: cameras.append(folder/"camera.gkcamera")
            if len(clips)>10: raise ValueError("Select up to ten character tracks")
            for i,body in enumerate(clips):
                perf[f"motion{i}"]=copy(body,f"Motions/Place{i+1:02}")
            formation=read_formation(args.converter,clips)
            # Coincident origins from separate solo exports carry no group layout.
            if formation and max(p["x"]**2+p["z"]**2 for p in formation.values())>.0001: perf["formation"]=formation
            camera=one(cameras,"camera")
            if camera: perf["camera"]=copy(camera,"Cameras")
            for f in files:
                if f in (scene,audio,camera,index) or f in clips or f in dependencies: continue
                rel=f.relative_to(src)
                category=rel.parts[0] if rel.parts[0] in FOLDERS else "Sources"
                if f.suffix.lower() in (".lrc",".srt",".ass"): category="Lyrics"
                dest=(out if rel.parts[0]==category else out/category)/rel
                dest.parent.mkdir(parents=True,exist_ok=True)
                if not dest.exists(): shutil.copy2(f,dest)
            if perf: config["performance"]=perf
            (out/"stage.json").write_text(json.dumps(config,ensure_ascii=False,indent=2),encoding="utf8")
        def asset(key,folder):
            path=(out/key).resolve(strict=True)
            if not path.is_relative_to(out/folder) or not path.is_file(): raise ValueError(key)
            return path
        if config.get("version")!=1: raise ValueError("stage.json version 1 required")
        with asset(config["scene"],"Scenes").open("rb") as f:
            if f.read(8)!=b"UnityFS\0": raise ValueError("Invalid UnityFS scene")
        for key,value in config.get("performance",{}).items():
            if key.startswith("motion") or key=="camera":
                with asset(value,"Cameras" if key=="camera" else "Motions").open("rb") as f:
                    if not f.read(8).startswith(b"GKCAM" if key=="camera" else b"GKCLIP"): raise ValueError(value)
            if key=="audio":
                with wave.open(str(asset(value,"Audio"))) as wav:
                    if wav.getnchannels()!=2 or wav.getsampwidth()!=2: raise ValueError("Stereo PCM16 WAV required")
        for folder in FOLDERS: (out/folder).mkdir(exist_ok=True)
        if not out.name or not target.name or target.name.startswith(".building-"): raise ValueError("Invalid target")
        out.rename(target)
        print(target/"stage.json")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--timeline",nargs="?",const="*",help="Use embedded PlayableDirector, optionally by object name")
    p.add_argument("--converter",type=Path,default=Path("G:/Game/Normal/gakumas/GakuLoader/plugins/GakuMotion.VmdImporter.Native.dll"))
    p.add_argument("--scale",type=float,default=.083)
    create(p.parse_args())
