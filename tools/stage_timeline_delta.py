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


def layout(data, directory=False):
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
    return info if directory else (pos, blocks, tail)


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
    if key == "env_3d_prod_hifstage-00-00-noon-exam-final02-actor":
        return "tln_hif_final-002_battle"
    if key in ("env_3d_prod_hifstage-00-00-noon-actor", "env_3d_live_hifstage-00-00-noon", "env_3d_live_hifstage-00-00-noon-actor"):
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


# Local timeline recovery: small edits or an insertion must not require a new DLL.
# A page can move in the new UnityFS payload. One missing page per lane can be
# recovered from the lane parity. CRC is only a locator; SHA-256 is authoritative.
PAGE = 4096
LANES = 32


def recovery_record(base):
    import zlib
    parity = [0] * LANES
    table = bytearray()
    for i, start in enumerate(range(0, len(base), PAGE)):
        block = base[start:start + PAGE]
        parity[i % LANES] ^= int.from_bytes(block, "little")
        table.extend(struct.pack("<I", zlib.crc32(block)))
    return (struct.pack("<I", len(base)) + bytes.fromhex(digest(base)) + table
            + b"".join(v.to_bytes(PAGE, "little") for v in parity))


def recover_base(current, record):
    import zlib
    length, = struct.unpack_from("<I", record)
    count = (length + PAGE - 1) // PAGE
    if not 0 < length <= 512 << 20 or len(record) != 36 + count * 4 + LANES * PAGE:
        raise ValueError("Invalid native recovery recipe")
    expected = record[4:36].hex()
    if digest(current) == expected:
        return current
    lanes = [int.from_bytes(record[p:p + PAGE], "little")
             for p in range(36 + count * 4, len(record), PAGE)]
    missing = {}
    result = bytearray(length)
    shift = len(current) - length
    for i in range(count):
        start = i * PAGE
        size = min(PAGE, length - start)
        crc, = struct.unpack_from("<I", record, 36 + 4 * i)
        lane = i % LANES
        for offset in (start, start + shift):
            if offset < 0:
                continue
            block = current[offset:offset + size]
            if len(block) == size and zlib.crc32(block) == crc:
                result[start:start + size] = block
                lanes[lane] ^= int.from_bytes(block, "little")
                break
        else:
            if lane in missing:
                raise ValueError("Native timeline edits exceed local recovery capacity")
            missing[lane] = (start, size)
    for lane, (start, size) in missing.items():
        result[start:start + size] = lanes[lane].to_bytes(PAGE, "little")[:size]
    if digest(result) != expected:
        raise ValueError("Native recovery SHA-256 mismatch")
    return bytes(result)


def decode_native(raw, name):
    if raw.startswith(b"UnityFS"):
        return raw
    key = name.encode("ascii")
    mask = bytearray(len(key) * 2)
    for i, byte in enumerate(key):
        mask[2*i], mask[-1-2*i] = byte, byte ^ 255
    seed = 0x9b
    for byte in mask:
        seed = (((seed & 1) << 7) | (seed >> 1)) ^ byte
    return bytes(v ^ seed ^ mask[i % len(mask)] for i, v in enumerate(raw[:256])) + raw[256:]


def rebuild_local(name, meta, cache, archive, native_path):
    import hashlib
    import re
    ref = meta["ref"]
    if not re.fullmatch(r"(?:[0-9]/[a-fA-F0-9]+/|A)[a-f0-9]{32}", native_path):
        raise ValueError("Invalid Octo timeline path")
    path = cache / native_path
    if not 0 < path.stat().st_size <= 512 << 20:
        raise ValueError("Invalid Octo timeline size")
    raw = path.read_bytes()
    if hashlib.md5(raw).hexdigest() != native_path[-32:]:
        raise ValueError("Current Octo cache checksum mismatch")
    patch = archive.read(ref["patch"])
    if digest(patch) != ref["patch"]:
        raise ValueError("Damaged Stage patch")
    header, base = expand(decode_native(raw, ref["source"]))
    if digest(raw) != ref["raw"]:
        record = archive.read(ref["recovery"])
        if digest(record) != ref["recovery"]:
            raise ValueError("Damaged recovery record")
        try:
            base = recover_base(base, record)
        except ValueError:
            from stage_native_layout import realign
            layout_record = archive.read(ref["layout"])
            if digest(layout_record) != ref["layout"]:
                raise ValueError("Invalid native layout record")
            length, = struct.unpack_from("<I", record)
            if length > 512 << 20:
                raise ValueError("Invalid native payload size")
            base = recover_base(realign(header, base, layout_record, length), record)
    length, = struct.unpack_from(">I", patch)
    plain = transform(base, patch[4+length:], ref["expanded"])
    return checked(name, rebuild(patch[4:4+length], plain), meta)
