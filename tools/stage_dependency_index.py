"""Resolve native dependencies from the same Octo catalog as the game cache."""
import hashlib
import re
import sqlite3
from pathlib import Path


class NativeIndex:
    def __init__(self, catalog, cache, objects):
        self.cache = cache
        self.objects = dict(line.split() for line in objects.splitlines() if line.strip())
        with sqlite3.connect(catalog.resolve().as_uri() + "?mode=ro", uri=True) as db:
            self.rows = {name + ".bundle": (key, md5, size, obj) for key, name, md5, size, obj
                         in db.execute("SELECT id,name,md5,size,object_name FROM entries WHERE section=2")}

    def resolve(self, name):
        key, digest, size, obj = self.rows[name]
        rel = f"{key % 10}/{('A' + str(key)).encode().hex().upper()}/{digest}"
        raw = (self.cache / rel).read_bytes()
        if len(raw) != size or hashlib.md5(raw).hexdigest() != digest or not re.fullmatch(r"[\w-]+", obj, re.ASCII):
            raise ValueError(name)
        self.objects[digest] = obj
        mode = "" if raw.startswith(b"UnityFS") else "masked:"
        return f"{name}\t{mode}{rel}\t{size}\t{hashlib.sha256(raw).hexdigest()}"

    def encode(self):
        return "".join(f"{k}\t{v}\n" for k, v in sorted(self.objects.items())).encode()


def complete(library, local, index):
    changes = {}
    for key in library.keys():
        if not key.endswith(".bundle.deps"):
            continue
        side = key[:-4] + "octo.tsv"
        lines = library.read(side).decode("utf-8-sig").splitlines() if side in library.entries or (library.assets/side).is_file() else []
        found = {line.split()[0] for line in lines if line.strip()}
        missing = set(library.read(key).decode().split()) - local - found
        if missing:
            lines.extend(index.resolve(name) for name in sorted(missing))
            changes[side] = ("\n".join(lines) + "\n").encode()
    return changes


def verify_corrections(archive, objects):
    import io
    import json
    from zipfile import ZipFile
    root = "GakuStage/Prepare/"
    names = archive.namelist()
    if root+"corrections.zip" not in names and root+"corrections.tsv" not in names:
        return {}
    if archive.read(root+"stage_corrections.py") != Path(__file__).with_name("stage_corrections.py").read_bytes():
        raise ValueError("Missing or outdated correction worker")
    if any(n.lower().endswith(".bundle") for n in names):
        raise ValueError("Loose bundle in local reconstruction package")
    targets = {}
    with ZipFile(io.BytesIO(archive.read(root+"corrections.zip"))) as z:
        records = json.loads(z.read("targets.json"))
        expected = {"targets.json"}
        for name, meta in records.items():
            if "patch" in meta:
                key = meta["patch"]
                expected.add(key)
                if hashlib.sha256(z.read(key)).hexdigest() != key:
                    raise ValueError("Invalid correction patch: "+name)
        if sorted(z.namelist()) != sorted(expected):
            raise ValueError("Unexpected correction payload")
    bindings = {}
    for line in archive.read(root+"corrections.tsv").decode().splitlines():
        selector, name, size, sha, source, rel, length, raw, masked = line.split()
        meta = records[name]
        if (rel.split("/")[-1] not in objects or meta["bytes"] != int(size) or meta["sha256"] != sha or
                dict(name=source, relative=rel, bytes=int(length), sha256=raw, masked=bool(int(masked))) not in meta["sources"]):
            raise ValueError("Invalid correction index: "+name)
        targets.setdefault(selector, set()).add(name)
        bindings.setdefault((selector, name), set()).add(source)
    if not records or {n for _, n in bindings} != set(records):
        raise ValueError("Incomplete correction manifest")
    for (_, name), sources in bindings.items():
        if sources != {s["name"] for s in records[name]["sources"]}:
            raise ValueError("Incomplete correction inputs: "+name)
    return targets


def verify_package(archive, library):
    prefix = "GakuStage/Assets/"
    names = set(archive.namelist())
    objects = dict(line.split() for line in archive.read("GakuStage/StageOctoObjects.tsv").decode().splitlines() if line.strip())
    corrections = verify_corrections(archive, objects)
    def read(key):
        if prefix + key in names:
            return archive.read(prefix + key)
        return library.unpack(key) if key in library.entries else b""
    for key in set(library.entries) | {n[len(prefix):] for n in names if n.startswith(prefix)}:
        if not key.endswith(".bundle.deps"):
            continue
        indexed = set()
        for line in read(key[:-4] + "octo.tsv").decode("utf-8-sig").splitlines():
            if not line.strip():
                continue
            name, ref, size, sha = line.split()
            if ref.split("/")[-1] not in objects:
                raise ValueError(f"{key}: missing Octo download object for {name}")
            indexed.add(name)
        for name in read(key).decode().split():
            if name not in indexed and prefix + name not in names and name not in corrections.get(key[:-5], ()):
                raise ValueError(f"{key}: dependency absent from game index and package: {name}")
    import json
    for key in library.entries:
        if key.endswith(".performance.json"):
            timeline = json.loads(read(key)).get("timeline","")
            if timeline.endswith("-venue-effects.bundle") and prefix+timeline not in names and timeline not in corrections.get(
                    key.removesuffix(".performance.json")+".bundle", ()):
                raise ValueError("Missing venue correction: "+timeline)
    catalog = json.loads(archive.read("GakuStage/UI/native_live_stages.json"))
    if not catalog.get("endings"):
        return
    audio = json.loads(archive.read("GakuStage/NativeAudio.json"))
    requests = {r[0]: r for r in (line.split() for line in archive.read(
        "GakuStage/Prepare/requests.tsv").decode().splitlines() if line.strip())}
    versions = {line.split()[0] for line in archive.read("GakuStage/Prepare/versions.tsv").decode().splitlines()}
    for group in catalog["endings"]:
        for entry in group["endingChoices"]:
            key = entry["scene"]+"-"+entry["version"]
            profile = json.loads(read(key+".performance.json"))
            target = profile["timeline"]
            request = requests.get(key, [])
            if (len(request) != 7 or request[1] != target or target not in versions
                    or request[2] != entry["timeline"]+".bundle" or not read(target+".deps")):
                raise ValueError("Missing or inconsistent ending timeline: "+key)
            recipe = audio.get(key, {})
            locations = recipe.get("locations", [])
            resource = profile["vocalResource"]
            refs = {row.split()[0]:row.split()[1].removeprefix("masked:") for row in
                    read(target+".octo.tsv").decode().splitlines() if row.strip()}
            if (recipe.get("resource") != resource or not any(
                    loc["path"] == refs.get(resource+".bundle") and loc["object"] == objects.get(loc["path"].split("/")[-1])
                    for loc in locations)):
                raise ValueError("Missing or inconsistent ending audio: "+key)
