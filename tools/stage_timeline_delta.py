"""Lossless patches between native and Stage UnityFS timelines (build/restore only)."""
import ctypes as ct
import os
from pathlib import Path
import struct
import lz4.block

from stage_asset_store import checked, digest

LIB = Path(os.environ.get("STAGE_ZSTD", r"C:\Program Files\Git\ucrt64\bin\libzstd.dll"))
if not LIB.is_absolute():
    raise ValueError("STAGE_ZSTD must be an absolute path")
zstd = ct.CDLL(str(LIB))
ptr, size, integer = ct.c_void_p, ct.c_size_t, ct.c_int


def bind(name, result, *args):
    f = getattr(zstd, "ZSTD_" + name)
    f.restype, f.argtypes = result, args
    return f


create = bind("createCCtx", ptr)
free = bind("freeCCtx", size, ptr)
param = bind("CCtx_setParameter", size, ptr, integer, integer)
prefix = bind("CCtx_refPrefix", size, ptr, ptr, size)
compress = bind("compress2", size, ptr, ptr, size, ptr, size)
bound = bind("compressBound", size, size)
dcreate = bind("createDCtx", ptr)
dfree = bind("freeDCtx", size, ptr)
dprefix = bind("DCtx_refPrefix", size, ptr, ptr, size)
decompress = bind("decompressDCtx", size, ptr, ptr, size, ptr, size)
error = bind("isError", integer, size)


def ok(n):
    if error(n):
        raise ValueError("Zstandard patch failed")
    return n


def transform(base, data, length=None):
    ctx = create() if length is None else dcreate()
    if not ctx:
        raise MemoryError()
    try:
        if length is None:
            # ZSTD_c_compressionLevel, windowLog, enableLongDistanceMatching
            for key, value in ((100, 3), (101, 28), (160, 1)):
                ok(param(ctx, key, value))
            ok(prefix(ctx, base, len(base)))
            func, capacity = compress, bound(len(data))
        else:
            if not 0 < length <= 512 << 20:
                raise ValueError("Invalid uncompressed timeline size")
            ok(dprefix(ctx, base, len(base)))
            func, capacity = decompress, length
        out = ct.create_string_buffer(capacity)
        count = ok(func(ctx, out, capacity, data, len(data)))
        if length is not None and count != length:
            raise ValueError("Wrong patch output size")
        return out[:count]
    finally:
        (free if length is None else dfree)(ctx)


def unpack(data, length, flags):
    kind = flags & 63
    if kind in (2, 3):
        return lz4.block.decompress(data, uncompressed_size=length)
    if kind == 0 and len(data) == length:
        return data
    raise ValueError("Unsupported UnityFS compression")


def layout(data):
    if not data.startswith(b"UnityFS\0"):
        raise ValueError("Not UnityFS")
    version, = struct.unpack_from(">I", data, 8)
    pos = data.index(0, data.index(0, 12) + 1) + 1
    total, packed, plain, flags = struct.unpack_from(">QIII", data, pos)
    if version not in (7, 8) or plain > 8 << 20:
        raise ValueError("Unsupported UnityFS layout")
    pos = (pos + 20 + 15) & ~15
    tail = packed if flags & 128 else 0
    info = unpack(data[-packed:] if tail else data[pos:pos+packed], plain, flags)
    pos += packed - tail
    if flags & 512:
        pos = (pos + 15) & ~15
    count, = struct.unpack_from(">I", info, 16)
    blocks = list(struct.iter_unpack(">IIH", info[20:20+10*count]))
    if len(blocks) != count or sum(b[0] for b in blocks) > 512 << 20:
        raise ValueError("Invalid UnityFS blocks")
    return pos, blocks, tail


def expand(data):
    pos, blocks, tail = layout(data)
    header = data[:pos] + (data[-tail:] if tail else b"")
    parts = []
    for plain, packed, flags in blocks:
        parts.append(unpack(data[pos:pos+packed], plain, flags))
        pos += packed
    if pos + tail != len(data):
        raise ValueError("Unexpected trailing bytes")
    return header, b"".join(parts)


def rebuild(header, data):
    pos, blocks, tail = layout(header)
    if pos + tail != len(header) or len(data) != sum(b[0] for b in blocks):
        raise ValueError("Unexpected block lengths")
    out = bytearray(header[:pos])
    pos = 0
    for plain, packed, flags in blocks:
        block = data[pos:pos+plain]
        if flags & 63:
            block = lz4.block.compress(block, mode="high_compression", compression=9, store_size=False)
        if len(block) != packed:
            raise ValueError("LZ4 encoder mismatch")
        out.extend(block)
        pos += plain
    if tail:
        out.extend(header[-tail:])
    return bytes(out)



def source_name(name):
    import re
    key = Path(name).stem.rsplit("-stage-", 1)[0]
    if key in ("env_3d_live_hifstage-00-00-noon", "env_3d_live_hifstage-00-00-noon-actor"):
        return "tln_hif_final-001_battle"
    if key == "roar":
        return "tln_live_jsna-006"
    if key == "tln_live_all-018-change":
        return "tln_live_all-018"
    if key.startswith("tln_live_"):
        return key
    match = re.match(r"env_3d_live_([a-z]+)(\d{3})-", key)
    if match:
        return "tln_live_" + "-".join(match.groups())


def restore_timeline(name, meta, ref, cache, patch):
    from stage_cache_package import cached
    raw = cached(cache, ref)
    if raw is None:
        raise ValueError(f"Missing native timeline for {name}. Use the original package.")
    if digest(patch) != ref["patch"]:
        raise ValueError(f"Damaged patch for {name}")
    base = expand(raw)[1]
    length, = struct.unpack_from(">I", patch)
    data = transform(base, patch[4+length:], ref["expanded"])
    return checked(name, rebuild(patch[4:4+length], data), meta)


def convert(package, cache, db, output):
    from concurrent.futures import ThreadPoolExecutor
    from contextlib import closing
    import json
    import sqlite3
    from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED
    from prepared_bundle_source import decoder
    from stage_cache_package import paths
    from stage_asset_store import validate

    unmask = decoder()
    if output.exists():
        raise FileExistsError(output)
    partial = output.with_suffix(output.suffix + ".partial")
    with ZipFile(package) as z, closing(sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)) as conn:
        files = json.loads(z.read("catalog.json"))["files"]
        validate(files)
        if "timelines.json" in z.namelist():
            raise ValueError("Already converted")
        tasks = []
        for name, meta in files.items():
            if not name.endswith(("-stage-performance.bundle", "-stage-timeline.bundle")):
                continue
            native = source_name(name)
            rows = conn.execute("SELECT id,md5 FROM entries WHERE section=2 AND name=? ORDER BY id",
                                (native,)).fetchall()
            tasks.append((name, meta, native, rows))

        def make(task):
            name, meta, native, rows = task
            for key, md5 in rows:
                for path in paths(key, md5):
                    source = cache / path
                    if not source.is_file():
                        continue
                    raw = source.read_bytes()
                    try:
                        decoded = unmask(raw, native)
                        base = expand(decoded)[1]
                        target = checked(name, z.read("objects/" + meta["sha256"]), meta)
                        header, plain = expand(target)
                        patch = struct.pack(">I", len(header)) + header + transform(base, plain)
                        if len(patch) >= len(target):
                            continue
                        ref = dict(key=key, md5=md5, raw=digest(raw), header=decoded[:256].hex(),
                                   patch=digest(patch), expanded=len(plain), source=native)
                        del base, plain, target, raw, decoded
                        restore_timeline(name, meta, ref, cache, patch)
                        return name, ref, patch
                    except (ValueError, struct.error, lz4.block.LZ4BlockError) as e:
                        print("fallback", name, e, flush=True)
            return name, None, None

        refs = {}
        with ZipFile(partial, "x", ZIP_DEFLATED, compresslevel=1) as out:
            with ThreadPoolExecutor(max_workers=2) as pool:
                for name, ref, patch in pool.map(make, tasks):
                    if ref:
                        refs[name] = ref
                        out.writestr("patches/" + ref["patch"], patch, ZIP_STORED)
                    print(name, len(patch) if ref else "retained", flush=True)
            required = {m.get("recipe", m["sha256"]) for n, m in files.items() if n not in refs}
            for entry in z.namelist():
                if entry.startswith("objects/") and entry[8:] not in required:
                    continue
                out.writestr(entry, z.read(entry))
            out.writestr("timelines.json", json.dumps(refs, sort_keys=True))
    partial.rename(output)
    print("verified", len(refs), "of", len(tasks), "archive", output.stat().st_size)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("package", "cache", "database", "output"):
        parser.add_argument(field, type=Path)
    args = parser.parse_args()
    convert(args.package, args.cache, args.database, args.output)

