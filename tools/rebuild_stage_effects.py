"""Rebuild only changed Stage presentation timelines from an existing verified asset store."""
from pathlib import Path
import json
import struct
import sys
import warnings
from zipfile import ZipFile, ZIP_DEFLATED
import UnityPy
from native_effect_tracks import effect_roots, restore_wind_links, tree, kind
from stage_cache_package import cached
from stage_asset_store import checked, digest, blob
from stage_timeline_delta import expand, transform, restore_timeline

warnings.simplefilter("ignore", UserWarning)
UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"


def director(env, label):
    return next(o.read() for o in env.objects if o.type.name == 'PlayableDirector'
                and o.read().m_GameObject.read().m_Name == label)


def ids(asset):
    return [q["m_PathID"] for q in asset.read_typetree()["m_Tracks"]]


def bindings(d):
    return [(q.key.path_id, q.value.file_id, q.value.path_id) for q in d.m_SceneBindings]


def patch_one(args):
    name, ref, meta, store, cache, output = args
    raw = cached(cache, ref)
    native = UnityPy.load(raw)
    original = director(native, "Other")
    old = checked(name, blob(store, meta["sha256"]).read_bytes(), meta)
    stage = UnityPy.load(old)
    active = director(stage, "PropPresentation")
    src, dst = original.m_PlayableAsset.deref(), active.m_PlayableAsset.deref()
    if src.path_id != dst.path_id or not active.m_Enabled or active.m_DirectorUpdateMode != 3:
        raise ValueError(name)
    roots = effect_roots(original)
    before = set(ids(dst))
    restored = roots.keys() - before
    if not restored:
        return None
    keep = before | restored
    added = {obj.path_id for root in restored for obj in roots[root]}
    data = dst.read_typetree()
    data["m_Tracks"] = [q for q in src.read_typetree()["m_Tracks"] if q["m_PathID"] in keep]
    if len(data["m_Tracks"]) != len(keep):
        raise ValueError("Track mismatch")
    dst.save_typetree(data)
    previous = {v.key.path_id: v for v in active.m_SceneBindings}
    active.m_SceneBindings = [previous.get(v.key.path_id, v) for v in original.m_SceneBindings
                              if v.key.path_id in added or v.key.path_id in previous]
    if not previous.keys() <= {v.key.path_id for v in active.m_SceneBindings}:
        raise ValueError("Dropped prepared bindings")
    fixed = restore_wind_links(active, roots)
    active.save()
    new = next(iter(stage.files.values())).save(packer="lz4")
    reloaded = UnityPy.load(new)
    check = director(reloaded, "PropPresentation")
    assert ids(check.m_PlayableAsset.deref()) == [i for i in ids(src) if i in keep]
    assert bindings(check) == bindings(active)
    assert check.m_Enabled and check.m_DirectorUpdateMode == 3
    assert not restore_wind_links(check, roots)
    assert sum(o.type.name == "PlayableDirector" for o in stage.objects) == sum(o.type.name == "PlayableDirector" for o in reloaded.objects)
    diff = []
    for o in reloaded.objects:
        if o.type.name not in {"MonoBehaviour", "PlayableDirector"}:
            continue
        if o.path_id in added and o.assets_file.name == src.assets_file.name:
            assert o.get_raw_data() == src.assets_file.objects[o.path_id].get_raw_data()
    base = expand(raw)[1]
    header, plain = expand(new)
    patch = struct.pack(">I", len(header)) + header + transform(base, plain)
    updated = dict(ref, patch=digest(patch), expanded=len(plain))
    info = dict(bytes=len(new), sha256=digest(new), ref=updated)
    assert restore_timeline(name, info, updated, cache, patch) == new
    (output / updated["patch"]).write_bytes(patch)
    for root in restored:
        for obj in roots[root]:
            tr = obj.read_typetree()
            diff.append([obj.path_id, kind(obj), tr["m_Name"], len(tr["m_Clips"])])
    return dict(name=name, info=info, tracks=diff, fixed=fixed)


def main(store, cache, output, selection):
    from concurrent.futures import ProcessPoolExecutor
    output.mkdir(parents=True, exist_ok=True)
    with ZipFile(store / "1.4.0-native.stagecache") as z:
        files = json.loads(z.read("catalog.json"))["files"]
        refs = json.loads(z.read("timelines.json"))
    tasks = [(k, v, files[k], store, cache, output) for k, v in refs.items()
             if k.endswith("-stage-performance.bundle") and (not selection or Path(k).name in selection)]
    with ProcessPoolExecutor(max_workers=2) as pool:
        for item in pool.map(patch_one, tasks):
            if item:
                target = output / (Path(item["name"]).name + ".json")
                target.write_text(json.dumps(item, indent=2), encoding="utf8")
                print(target.name, item["fixed"], flush=True)


if __name__ == "__main__":
    main(*(Path(x) for x in sys.argv[1:4]), sys.argv[4:])

