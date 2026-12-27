"""Shared panel payload and verified migration rules."""
import hashlib
import json
import re
import zlib


def active_assets(ui):
    html = (ui/'index.html').read_bytes()
    names = set(re.findall(rb'assets/([\w-]+\.(?:js|css))', html))
    if not all(any(n.endswith(ext) for n in names) for ext in (b'.js', b'.css')):
        raise ValueError('Unknown panel entry')
    active = set()
    while names:
        path = ui/'assets'/names.pop().decode()
        if path not in active:
            data = path.read_bytes()
            active.add(path)
            names.update(re.findall(rb'''['"/]([\w-]+\.(?:js|css))['"?]''', data))
    return active


def panel_files(ui):
    yield from sorted(active_assets(ui))
    for name in ('index.html','version.txt','GakuMotion-LICENSE.txt','native_live_stages.json',
                 'lyrics_zh.json','native_performance_versions.json','tracks.bin','ending-tracks.bin'):
        if (ui/name).is_file():
            yield ui/name
    if not (ui/'tracks.bin').exists():
        yield from ui.glob('env_3d_live_*.tracks.json')
    from pathlib import Path
    for p in (Path(__file__).resolve().parents[1]/'frontend/covers').iterdir():
        if p.is_file() and (ui/'covers'/p.name).is_file():
            yield ui/'covers'/p.name


def track_copies(ui):
    with (ui/'tracks.bin').open('rb') as f:
        for key, raw, digest in track_entries(f):
            yield ui/(key+'.tracks.json'), len(raw), digest


def track_entries(f):
    index = json.loads(f.read(16384))
    if index['version'] != 1:
        raise ValueError('Unknown track format')
    for key, (start, size, digest) in index['entries'].items():
        if not re.fullmatch(r'env_3d_live_[\w-]+', key) or start != f.tell() or not 0 < size <= 16777216:
            raise ValueError(key)
        decoder = zlib.decompressobj(31)
        raw = decoder.decompress(f.read(size), 16777216)
        if not decoder.eof or decoder.unused_data or hashlib.sha256(raw).hexdigest() != digest:
            raise ValueError(key)
        yield key, raw, digest
    if f.read(1):
        raise ValueError('Unexpected data after track catalog')


def obsolete(ui, regular):
    try:
        active = active_assets(ui)
        if not all(map(regular, active)):
            return []
        if regular(ui/'tracks.bin') and any(ui.glob('*.tracks.json')) and any(
                b'tracks.bin' in p.read_bytes() for p in active if p.suffix == '.js'):
            return [item for item in track_copies(ui) if regular(item[0])]
        return []
    except (ValueError, OSError, TypeError, AttributeError, KeyError, zlib.error):
        return []
