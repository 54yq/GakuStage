"""Decode test_stage_movie's fit clips and verify mask geometry and lyric order."""
from pathlib import Path
import subprocess
import sys

for prefix,fps in [(mode,rate) for mode in ("fit","real") for rate in (60,120)]:
    clip = Path(sys.argv[1]) / f"{prefix}-{fps}.mp4"
    print(clip.name)
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-xerror", "-i", str(clip), "-vf", "scale=480:270",
        "-pix_fmt", "rgb24", "-f", "rawvideo", "-"])
    stride = 480 * 3
    frame = stride * 270
    assert len(raw) == 12 * frame
    for i in range(12):
        data = raw[i*frame:(i+1)*frame]
        column = [data[y*stride+240:y*stride+243] for y in range(270)]
        bars = 3 <= i < 9
        lyrics = 6 <= i < 11
        stripe = [y for y, (r, g, b) in enumerate(column) if r > 160 and g > 128 and b < 80]
        assert stripe and 63 <= stripe[0] <= 65, (fps, i, stripe)
        if not i:
            original = stripe
        assert stripe == original, (fps, i, original, stripe)
        edges = [y for y in range(270) if max(column[y]) > 120]
        assert edges[0] == (33 if bars else 0), (fps, i, edges[0])
        assert edges[-1] == (236 if bars else 269), (fps, i, edges[-1])
        # Measure each colour independently, including same-text style changes.
        if lyrics:
            white, green = [], []
            for y in range(145,270):
                row=data[y*stride:(y+1)*stride]
                for x,(r,g,b) in enumerate(zip(row[::3],row[1::3],row[2::3])):
                    if min(r,g,b)>155:
                        white.append((x,y))
                    if g>110 and g>r+60 and g>b+40:
                        green.append((x,y))
            def bounds(points):
                xs,ys=zip(*points)
                return min(xs),min(ys),max(xs),max(ys)
            jp,zh=bounds(white),bounds(green)
            print(fps,i,jp,zh,flush=True)
            if i in (7,10):
                assert abs(jp[0]-48)<4 and abs(jp[1]-169)<3
                assert abs(zh[2]-432)<4 and abs((zh[1]+zh[3])/2-221)<3
            else:
                assert abs((jp[0]+jp[2])/2-240)<3 and abs(jp[1]-235)<3
                assert abs((zh[0]+zh[2])/2-240)<3 and abs((zh[1]+zh[3])/2-254)<3
                assert jp[3]<zh[1]
        else:
            assert max(data[145*stride+1::3])<80
    print(f"{fps} fps: 12 frames, stripe rows {original}, bars and bilingual text OK")
