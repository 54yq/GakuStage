"""Check 12-bit test IDs in 1440p60 and 2160p120 test outputs."""
import json
import subprocess as sp
import sys
from collections import Counter

for path in sys.argv[1:]:
    stream = json.loads(sp.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_streams",
        "-of", "json", path]))["streams"][0]
    mode = (stream["width"],stream["height"],stream["r_frame_rate"])
    assert mode in [(2560,1440,"60/1"),(3840,2160,"120/1")]
    crop = "576:36:96:360" if mode[0]==3840 else "768:48:128:480"
    raw = sp.check_output([
        "ffmpeg", "-v", "error", "-i", path, "-an", "-vf",
        f"crop={crop},scale=12:1:flags=area,format=gray",
        "-fps_mode", "passthrough", "-f", "rawvideo", "-"])
    ids = [sum((v > 72) << i for i,v in enumerate(raw[n:n+12])) for n in range(0,len(raw),12)]
    assert len(ids) == int(stream["nb_frames"]) and ids[0] == 1
    steps = Counter(y-x for x,y in zip(ids,ids[1:]))
    assert min(steps) >= 0
    print(path, "frames", len(ids), "distinct", len(set(ids)), "steps", steps,
          "fps", round(len(set(ids))/float(stream["duration"]),3))
