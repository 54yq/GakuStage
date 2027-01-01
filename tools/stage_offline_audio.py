"""Portable Stage native BGM worker. Only the shipped Prepare runtime and FFmpeg."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import wave
import zlib
from array import array

HERE = Path(__file__).resolve().parent
os.environ["STAGE_ZSTD"] = str(HERE / "libzstd.dll")
from stage_timeline_delta import decode_native, expand

HZ = 48000
BOOK = 0x9650D164


def read_cache(game, root, recipe):
    cache = game / "octo/v1/400"
    for entry in recipe["locations"]:
        rel = Path(entry["path"])
        if rel.anchor or ".." in rel.parts or not 256 <= entry["size"] <= 64 << 20:
            raise ValueError("invalid audio location")
        for path in (cache / rel, cache / ("A" + rel.name), root / "Assets/OctoRaw/raw" / rel.name):
            if not path.is_file() or path.stat().st_size != entry["size"]:
                continue
            raw = path.read_bytes()
            if hashlib.md5(raw).hexdigest() != rel.name.lower():
                continue
            return expand(decode_native(raw, recipe["resource"]))[1]
    raise FileNotFoundError("audio cache missing or invalid")


def parse_bank(data):
    # Only accept a single stereo 48 kHz stream with a known Vorbis setup.
    pos = data.find(b"FSB5")
    if pos < 0 or data.count(b"FSB5") != 1:
        raise ValueError("ambiguous or missing FSB5")
    version, count, headers, names, size, codec = struct.unpack_from("<6I", data, pos+4)
    mode, = struct.unpack_from("<Q", data, pos+60)
    first = pos+60+headers+names
    if (version, count, codec, mode & ((1 << 34)-1)) != (1, 1, 15, 51) or first+size > len(data):
        raise ValueError("unsupported FSB5 format")
    cursor = pos+68
    setup = None
    while cursor+4 <= pos+60+headers:
        tag, = struct.unpack_from("<I", data, cursor)
        length = (tag >> 1) & 0xffffff
        cursor += 4
        if cursor+length > pos+60+headers:
            raise ValueError("bad FSB5 metadata")
        if tag >> 25 == 11 and length >= 4:
            setup, = struct.unpack_from("<I", data, cursor)
        cursor += length
        if not tag & 1:
            break
    if setup != BOOK:
        raise ValueError("unsupported Vorbis setup")
    return memoryview(data)[first:first+size], mode >> 34


def crc_entry(n):
    value = n << 24
    for _ in range(8):
        value = ((value << 1) & 0xffffffff) ^ (0x04c11db7 if value >> 31 else 0)
    return value


CRC = tuple(map(crc_entry, range(256)))


def page(seq, flags, granule, packets):
    lace = b"".join(b"\xff"*(len(p)//255) + bytes([len(p)%255]) for p in packets)
    header = struct.pack("<4sBBQIIIB", b"OggS", 0, flags, granule, 1, seq, 0, len(lace))
    blob = bytearray(header + lace + b"".join(packets))
    crc = 0
    for byte in blob:
        crc = ((crc << 8) & 0xffffffff) ^ CRC[(crc >> 24) ^ byte]
    struct.pack_into("<I", blob, 22, crc)
    return blob


def ogg(bank, samples, setup):
    ident = struct.pack("<7sIBIiiiBB", b"\x01vorbis", 0, 2, HZ, 0, 0, 0, 0xb8, 1)
    comment = b"\x03vorbis" + bytes(8) + b"\x01"
    yield page(0, 2, 0, [ident])
    yield page(1, 0, 0, [comment, setup])
    pos = granule = previous = 0
    seq, packets = 2, []
    while pos+2 <= len(bank):
        length, = struct.unpack_from("<H", bank, pos)
        if length in (0, 65535):
            break
        pos += 2
        if pos+length > len(bank) or length > 8192 or bank[pos] & 1:
            raise ValueError("invalid Vorbis packet")
        if len(packets) == 7:
            yield page(seq, 0, granule, packets)
            seq, packets = seq+1, []
        # The validated setup has two modes: 256 and 2048 samples.
        block = 2048 if bank[pos] & 2 else 256
        if previous:
            granule += (previous+block)//4
        previous = block
        packets.append(bank[pos:pos+length])
        pos += length
    if not packets or abs(granule-samples) > 2048:
        raise ValueError("incomplete Vorbis bank: %d / %d" % (granule, samples))
    # Keep full final packets on a monotonic clock. FSB padding may span
    # several packets; the sample-domain filter below removes it exactly.
    yield page(seq, 4, granule, packets)


def main(game, stage, version, start, end, output, ffmpeg):
    game = Path(game)
    root = game / "GakuLoader/plugins/GakuStage"
    key = stage if version == "default" else stage+"-"+version
    recipe = json.loads((root/"NativeAudio.json").read_bytes())[key]
    start, end = float(start), float(end)
    if not 0 <= start < end <= 600:
        raise ValueError("invalid range")
    bank, samples = parse_bank(read_cache(game, root, recipe))
    setup = (root/"Tools/AudioDecoder/9650d164.bin").read_bytes()
    if zlib.crc32(setup) != BOOK:
        raise ValueError("invalid Vorbis setup")
    begin = round(HZ*start)
    count = round(HZ*(end-start))
    offset = round(HZ*recipe["start"])
    trim = round(HZ*recipe["clipIn"])
    lo = max(begin, offset)
    hi = min(begin+count, offset+round(HZ*recipe["duration"]), offset+samples-trim)
    if samples > HZ*600 or trim < 0 or not 0 <= recipe["gain"] <= 8:
        raise ValueError("invalid audio recipe")
    result = bytearray(count*4)
    if hi > lo:
        first = trim + lo-offset
        # Attenuate loud sources in floating point before s16 clipping. Keep
        # the legacy PCM path byte-identical for all unadjusted recipes.
        filters = "atrim=start_sample=%d:end_sample=%d,asetpts=N/SR/TB" % (first, first+hi-lo)
        normalized = "authoredGain" in recipe
        if normalized:
            filters += ",volume=" + str(float(recipe["gain"]))
        cmd = [ffmpeg, "-nostdin", "-v", "error", "-xerror", "-f", "ogg", "-i", "pipe:0",
               "-af", filters,
               "-f", "s16le", "-ac", "2", "-ar", str(HZ), "pipe:1"]
        pcm = subprocess.run(cmd, input=b"".join(ogg(bank, samples, setup)),
                             stdout=subprocess.PIPE, check=True, timeout=32,
                             creationflags=subprocess.CREATE_NO_WINDOW).stdout
        if len(pcm) != (hi-lo)*4:
            raise ValueError("decoded audio length mismatch: %d vs %d" % (len(pcm), (hi-lo)*4))
        if not normalized and recipe["gain"] != 1:
            pcm = array("h", (min(32767, max(-32768, round(v*recipe["gain"])))
                              for v in array("h", pcm))).tobytes()
        result[(lo-begin)*4:(hi-begin)*4] = pcm
    with open(output, "xb") as file, wave.open(file, "wb") as wav:
        wav.setparams((2, 2, HZ, 0, "NONE", ""))
        wav.writeframes(result)


if __name__ == "__main__":
    main(*sys.argv[1:])
