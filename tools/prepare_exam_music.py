"""Prepare local exam music from verified game cache pairs. No bundled audio."""
from pathlib import Path
import hashlib
import sqlite3
import subprocess
import tempfile
import wave
import struct
from prepare_native_bundles import CATALOG


def table(d):
 # CRI UTF: offsets are relative to byte 8. Respect per-column storage.
 assert d[:4]==b'@UTF'
 off,st,bin_,cols,step,count=struct.unpack_from('>HII4xHHI',d,10)
 def string(i):
  p=8+st+i
  return d[p:d.index(b'\0',p)].decode(errors='replace')
 def val(k,j):
  f=['B','b','H','h','I','i','Q','q','f','d','I','II'][k]
  x=struct.unpack_from('>'+f,d,j)
  v=string(x[0]) if k==10 else d[8+bin_+x[0]:8+bin_+x[0]+x[1]] if k==11 else x[0]
  return v,j+struct.calcsize('>'+f)
 out=[]
 for i in range(count):
  row={};p=32;r=8+off+i*step
  for _ in range(cols):
   flag,name=struct.unpack_from('>BI',d,p);p+=5
   k=flag&15
   if flag&0x40:v,r=val(k,r)
   elif flag&0x20:v,p=val(k,p)
   else:v=0
   row[string(name)]=v
  out.append(row)
 return out

def build(db, game, out, name, decoder):
    def read(ext):
        key, md5 = db.execute('SELECT id,md5 FROM entries WHERE section=4 AND name=?',
                              (name + ext,)).fetchone()
        raw = (game/'octo/v1/400'/str(key%10)/f'R{key}'.encode().hex().upper()/md5).read_bytes()
        if hashlib.md5(raw).hexdigest() != md5:
            raise ValueError(name + ext)
        return raw

    acb = table(read('.acb'))[0]
    awb = read('.awb')
    if awb[:8] != b'AFS2\x02\x04\x04\x00' or struct.unpack_from('<I', awb, 8)[0] != 2:
        raise ValueError('Expected a two-stream bank')
    ids = struct.unpack_from('<II', awb, 16)
    offsets = struct.unpack_from('<III', awb, 24)
    alignment = struct.unpack_from('<H', awb, 12)[0]
    blocks = table(acb['BlockTable'])
    assert table(acb['BlockSequenceTable'])[0]['BlockIndex'] == struct.pack('>HH', 0, 1)
    assert [b['NumLoops'] for b in blocks] == [0, 65535]
    parts = []
    for block in blocks:
        track = table(acb['TrackTable'])[int.from_bytes(block['TrackIndex'], 'big')]
        cmd = table(acb['TrackEventTable'])[track['EventIndex']]['Command']
        assert cmd[:5] == bytes.fromhex('07d0040002')
        ref = table(acb['SynthTable'])[int.from_bytes(cmd[5:7], 'big')]['ReferenceItems']
        assert ref[:2] == bytes.fromhex('0001')
        wav = table(acb['WaveformTable'])[int.from_bytes(ref[2:], 'big')]
        i = ids.index(wav['StreamAwbId'])
        start = (offsets[i]+alignment-1)//alignment*alignment
        hca = awb[start:offsets[i+1]]
        assert hca[:4] == b'HCA\0' and wav['NumChannels']==2 and wav['SamplingRate']==48000
        frames = wav['NumSamples']
        assert abs(frames-block['Length']*48)<48
        # Let vgmstream handle HCA encoder delay and channel reconstruction.
        # ACB waveform order is not necessarily the order of the streams in AWB.
        with tempfile.TemporaryDirectory(dir=out.parent) as temp:
            src = Path(temp)/'music.awb'
            dest = Path(temp)/'decoded.wav'
            src.write_bytes(awb)
            subprocess.run([decoder,'-i','-s',str(i+1),'-o',dest,src],
                           check=True,stdout=subprocess.DEVNULL)
            with wave.open(str(dest),'rb') as decoded:
                if (decoded.getnchannels(), decoded.getframerate(), decoded.getsampwidth()) != (2,48000,2):
                    raise ValueError('Wrong decoder output format')
                if not frames <= decoded.getnframes() <= frames+48:
                    raise ValueError((name,frames,decoded.getnframes()))
                clip=decoded.readframes(frames)
        if len(clip)!=frames*4 or not any(clip):
            raise ValueError('Empty or truncated exam audio: '+name)
        parts.append(clip)
    with wave.open(str(out/(name+'.wav')),'wb') as f:
        f.setparams((2,2,48000,0,'NONE','not compressed'))
        for part in parts:
            f.writeframes(part)
    print(name,[len(p)//4 for p in parts])
    return len(parts[0])//4


def prepare(game,out,decoder):
    out.mkdir(parents=True,exist_ok=True)
    with sqlite3.connect(CATALOG.as_uri()+'?mode=ro',uri=True) as db:
        banks = ['2nd-audition-001','3rd-selection-audition-01']
        banks += [f'3rd-final-audition-{i:02}' for i in range(1,10)]
        banks += [f'audition-{i:02}' for i in range(1,5)]
        for bank in banks:
            name='sud_bgm_produce_'+bank
            frame=build(db,game,out,name,decoder)
            (out/(name+'.loop')).write_text(str(frame),encoding='ascii')


if __name__=='__main__':
    import sys
    prepare(Path(sys.argv[1]),Path(sys.argv[2]),Path(sys.argv[3]).resolve(strict=True))
