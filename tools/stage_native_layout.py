"""Recover the validated UnityFS layout when Unity reordered or repadded objects."""
import struct
import hashlib
import zlib


def sections(header, plain):
    from stage_timeline_delta import layout
    info = layout(header, directory=True)
    pos = 20 + 10 * struct.unpack_from('>I', info, 16)[0]
    count, = struct.unpack_from('>I', info, pos)
    pos += 4
    if count > 256:
        raise ValueError('Invalid UnityFS directory')
    for i in range(count):
        offset, size, flags = struct.unpack_from('>QQI', info, pos)
        pos = info.index(0, pos + 20) + 1
        if offset + size > len(plain):
            raise ValueError('Invalid UnityFS section size')
        yield offset, size, flags & 4


def object_table(buf):
    if struct.unpack_from('>I', buf, 8)[0] != 22 or buf[16]:
        raise ValueError('Unsupported serialized file version')
    data_start, = struct.unpack_from('>Q', buf, 32)
    pos = buf.index(0, 48) + 5
    trees = buf[pos]
    types, = struct.unpack_from('<I', buf, pos + 1)
    pos += 5
    for _ in range(types):
        cls, = struct.unpack_from('<i', buf, pos)
        pos += 23 + (16 if cls == 114 else 0)
        if trees:
            nodes, strings = struct.unpack_from('<II', buf, pos)
            pos += 8 + 32 * nodes + strings
            pos += 4 + 4 * struct.unpack_from('<I', buf, pos)[0]
    count, = struct.unpack_from('<I', buf, pos)
    pos = (pos + 7) & ~3
    if pos + 24 * count > data_start or data_start > len(buf):
        raise ValueError('Invalid native object table')
    return data_start, pos, count


def objects(buf):
    head, pos, count = object_table(buf)
    for pid, off, size, kind in struct.iter_unpack('<qQII', buf[pos:pos + count * 24]):
        yield pid, head + off, size, kind


def recipe(header, plain):
    data = bytearray()
    for start, length, serialized in sections(header, plain):
        part = plain[start:start+length]
        meta = part[:object_table(part)[0]] if serialized else b''
        data.extend(struct.pack('<III', start, length, len(meta)))
        data.extend(meta)
    return zlib.compress(data, 4)


def realign(header, plain, packed, size):
    src = list(sections(header, plain))
    descriptor = zlib.decompress(packed)
    out = bytearray(size)
    pos = 0
    for offset, length, serialized in src:
        start, limit, n = struct.unpack_from('<III', descriptor, pos)
        pos += 12
        if bool(n) != bool(serialized) or start + limit > size or n > limit:
            raise ValueError('Incompatible native section')
        if not serialized:
            out[start:start+min(limit,length)] = plain[offset:offset+min(limit,length)]
            continue
        meta = descriptor[pos:pos+n]
        pos += n
        out[start:start+n] = meta
        part = plain[offset:offset+length]
        by_id = {pid:(off,s,k) for pid,off,s,k in objects(part)}
        for pid,dest,s,k in objects(meta):
            if dest+s > limit:
                raise ValueError('Invalid reconstruction layout')
            if pid in by_id:
                off,actual,kind = by_id[pid]
                if kind==k and off+actual<=length:
                    copied = min(actual,s)
                    out[start+dest:start+dest+copied] = part[off:off+copied]
    if pos != len(descriptor):
        raise ValueError('Native section count changed')
    return bytes(out)
