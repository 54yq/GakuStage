"""GakuStage metadata library: indexed, individually verified Zstandard frames."""
import ctypes as c
import hashlib
from pathlib import Path
import re
import sys

NAME = "StageResources.gsr"
MAGIC = b"GSR1\n"
LIMIT = 64 << 20


def supported(name):
    return bool(re.fullmatch(r"[a-zA-Z0-9_-]{1,210}\.(?:performance\.json|vocal\.json|venue\.json|bundle\.deps|bundle\.octo\.tsv)", name))


class Library:
    def __init__(self, assets):
        self.assets = Path(assets)
        self.path = self.assets / NAME
        self.entries = {}
        self.dll = None
        if not self.path.exists():
            return
        with self.path.open('rb') as f:
            if f.readline(6) != MAGIC:
                raise ValueError("Invalid Stage library")
            offset = 0
            while True:
                row = f.readline(401)
                if row == b'\n':
                    break
                if not row or len(row) > 400 or len(self.entries) >= 16384:
                    raise ValueError("Invalid Stage library index")
                key, size, packed, sha = row.decode('ascii').split()
                size, packed = int(size), int(packed)
                if (not supported(key) or key in self.entries or not 0 <= size <= LIMIT or
                        not 0 < packed <= LIMIT or not re.fullmatch('[0-9a-f]{64}', sha)):
                    raise ValueError(key)
                self.entries[key] = (offset, size, packed, sha)
                offset += packed
            self.start = f.tell()
            if self.start + offset != self.path.stat().st_size:
                raise ValueError("Truncated Stage library")

    def zstd(self):
        if self.dll is None:
            lib = c.CDLL(str((self.assets.parent/'Prepare/libzstd.dll').resolve()))
            for name, args in [('compressBound', [c.c_size_t]), ('compress', [c.c_void_p,c.c_size_t,c.c_void_p,c.c_size_t,c.c_int]),
                               ('decompress', [c.c_void_p,c.c_size_t,c.c_void_p,c.c_size_t])]:
                fn = getattr(lib, 'ZSTD_'+name)
                fn.restype, fn.argtypes = c.c_size_t, args
            self.dll = lib
        return self.dll

    def unpack(self, key):
        offset, size, packed, sha = self.entries[key]
        with self.path.open('rb') as f:
            f.seek(self.start + offset)
            data = f.read(packed)
        out = c.create_string_buffer(size)
        if (len(data) != packed or self.zstd().ZSTD_decompress(out,size,data,packed) != size or
                hashlib.sha256(out.raw).hexdigest() != sha):
            raise ValueError("Damaged Stage entry: " + key)
        return out.raw

    def read(self, key):
        if not supported(key):
            raise ValueError(key)
        file = self.assets/key
        return file.read_bytes() if file.is_file() else self.unpack(key)

    def keys(self):
        return sorted(set(self.entries) | {f.name for f in self.assets.iterdir() if f.is_file() and supported(f.name)})

    def build(self, overrides=None):
        overrides = overrides or {}
        rows, frames = [], []
        lib = self.zstd()
        for key in sorted(set(self.keys()) | set(overrides)):
            if ("-vocal-" in key and key.endswith(".performance.json") and
                    key.replace(".performance.json", ".vocal.json") in overrides):
                continue
            raw = overrides[key] if key in overrides else self.read(key)
            if not supported(key) or len(raw) > LIMIT:
                raise ValueError(key)
            buf = c.create_string_buffer(lib.ZSTD_compressBound(len(raw)))
            size = lib.ZSTD_compress(buf,len(buf),raw,len(raw),9)
            if not 0 < size <= min(len(buf),LIMIT):
                raise ValueError(key)
            rows.append(f"{key} {len(raw)} {size} {hashlib.sha256(raw).hexdigest()}\n".encode('ascii'))
            frames.append(buf[:size])
        if not rows:
            raise ValueError("Empty Stage library")
        return b''.join([MAGIC,*rows,b'\n',*frames])


if __name__ == '__main__':
    source = Library(sys.argv[1])
    dest = Path(sys.argv[2])
    dest.mkdir(exist_ok=True,parents=True)
    data = source.build()
    with (dest/NAME).open('xb') as out:
        out.write(data)
    index = Library(dest)
    index.dll = source.zstd()
    for key in source.keys():
        if index.unpack(key) != source.read(key):
            raise ValueError(key)
    print(len(index.entries),sum(row[1] for row in index.entries.values()),len(data))
