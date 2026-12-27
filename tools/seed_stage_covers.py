"""Prepare missing singer covers for offline installations from the official catalog."""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parents[2] / 'Gakumas-Resource-Downloader'))
from catalog import decode_manifest
from downloads import DownloadCache
import UnityPy
UnityPy.config.FALLBACK_UNITY_VERSION = '6000.0.77f1'


def sources(entries):
    for row in entries:
        if row['section'] != 2:
            continue
        name = row['name']
        match = re.fullmatch(r'img_general_(music_jacket_|live_music-)(all|unit)-([a-z0-9]+)-(\d{3})(?:_(true-end|[abcd]))?', name)
        if not match:
            continue
        prefix, group, singer, number, suffix = match.groups()
        if (prefix == 'music_jacket_') != (suffix is None):
            continue
        yield group + number, singer, suffix or 'jacket', row


def seed(manifest, cache, out, selected):
    stages = json.loads((ROOT/'frontend/native_live_stages.json').read_bytes())['stages']
    ids = {s['id'].split('_')[-1].split('-')[0]:s['id'] for s in stages}
    thumbnails = {asset.removesuffix('-before') for _, asset in
                  json.loads((ROOT/'data/ending-thumbnails.json').read_bytes())}
    out.mkdir(parents=True, exist_ok=True)
    for key, singer, kind, row in sources(manifest['entries']):
        if key not in ids or key + '-' + singer not in selected:
            continue
        if kind in ('jacket', 'true-end'):
            dest = out / (ids[key] + '_' + singer + ('_live' if kind == 'true-end' else '_jacket') + '.webp')
        elif row['name'] in thumbnails:
            dest = out / (row['name'] + '.png')
        else:
            continue
        cache.fetch(row)
        texture, = [o.read() for o in UnityPy.load(str(cache.decode(row))).objects if o.type.name == 'Texture2D']
        im = texture.image.convert('RGB')
        if (kind == 'jacket' and im.width != im.height) or (kind != 'jacket' and not 1.5 <= im.width/im.height <= 2.1):
            raise ValueError((row['name'], im.size))
        if dest.suffix == '.png':
            im.save(dest, 'PNG')
        else:
            im.save(dest, 'WEBP', quality=88, method=4)
        print(row['name'], im.size, texture.m_TextureFormat, dest.name, flush=True)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('manifest', type=Path)
    ap.add_argument('cache', type=Path)
    ap.add_argument('out', type=Path)
    ap.add_argument('singers', nargs='+', help='stage-singer pairs, e.g. all016-amao')
    args = ap.parse_args()
    seed(decode_manifest(args.manifest.read_bytes()), DownloadCache(args.cache), args.out, args.singers)
