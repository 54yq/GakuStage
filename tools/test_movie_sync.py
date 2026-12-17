"""Compare decoded presentation times of flash/tone pairs, including codec priming."""
import json, sys, subprocess, array
from pathlib import Path
from fractions import Fraction

def run(*args):
    return subprocess.check_output(args)

paths=sorted(Path(sys.argv[1]).glob("*-av.*"))
assert paths
for path in paths:
    streams=json.loads(run("ffprobe","-v","error","-show_streams","-of","json",path))["streams"]
    v,a=streams
    fps=int(Fraction(v["avg_frame_rate"]))
    assert int(a["sample_rate"])==48000
    expected=(1920,1080) if path.stem in ("30-av","60-av") else (384,256)
    if "--gpu" in sys.argv[2:] and path.stem=="hevc_nvenc-120-av":
        expected=(2560,1440)
    assert (v["width"],v["height"])==expected
    def decode(*args):
        return run("ffmpeg","-v","error","-i",path,*args,"pipe:1")
    frames=decode("-an","-vf",f"scale=2:2,settb=1/{fps},setpts=N","-pix_fmt","gray","-vsync","0","-f","rawvideo")[::4]
    audio=array.array("h",decode("-vn","-ac","1","-f","s16le"))
    stamps=json.loads(run("ffprobe","-v","error","-show_frames","-show_entries",
        "frame=media_type,best_effort_timestamp_time,nb_samples","-of","json",path))["frames"]
    times=[float(f["best_effort_timestamp_time"]) for f in stamps if f["media_type"]=="video"]
    packets=[(float(f["best_effort_timestamp_time"]),int(f["nb_samples"])) for f in stamps if f["media_type"]=="audio"]
    assert len(times)==len(frames)==fps*3
    flashes=[i for i,p in enumerate(frames) if p>180]
    assert flashes==[fps,2*fps],flashes
    for frame in flashes:
        sample=next(i for i in range(int((frame/fps-.2)*48000),len(audio)) if abs(audio[i])>1000)
        for pts,count in packets:
            if sample<count: break
            sample-=count
        delta=pts+sample/48000-times[frame]
        print(path.name,v["codec_name"],a["codec_name"],frame,f"{delta*1000:.3f}ms")
        assert abs(delta)<1/fps
