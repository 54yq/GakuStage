"""Build a reusable Stage asset store and export legacy-compatible release trees."""
import argparse
import base64
import hashlib
import json
from pathlib import Path, PureWindowsPath
import re
import tempfile


def digest(data):
    return hashlib.sha256(data).hexdigest()


def validate(files):
    seen = set()
    for name, meta in files.items():
        parts = name.split("/")
        if (not name.startswith("GakuStage/") or "\\" in name or ":" in name
                or any(not p or p.endswith((" ", ".")) or PureWindowsPath(p).is_reserved()
                       for p in parts) or name.casefold() in seen):
            raise ValueError(f"Unsafe or duplicate asset path: {name}")
        seen.add(name.casefold())
        for key in ("sha256", "recipe"):
            if key in meta and not re.fullmatch("[a-f0-9]{64}", meta[key]):
                raise ValueError(f"Invalid {key}: {name}")
        if "recipe" in meta:
            base = files[meta["base"]]
            if "recipe" in base:
                raise ValueError("Nested recipes are unsupported")


def checked(name, data, meta):
    if len(data) != meta["bytes"] or digest(data) != meta["sha256"]:
        raise ValueError(f"Asset mismatch: {name}")
    return data


def fields(data):
    # Keep original whitespace, punctuation, encoding and line endings.
    starts = [0] + [m.start() for m in re.finditer(rb'(?m)^  "[\w-]+"\s*:', data)]
    return [data[a:b] for a, b in zip(starts, starts[1:] + [len(data)])]


def compact_fields(data):
    text = data.decode("utf-8")
    parser = json.JSONDecoder()
    start = pos = 1
    yield b"{"
    while text[pos] != "}":
        _, pos = parser.raw_decode(text, pos)
        if text[pos] != ":":
            raise ValueError("Expected compact JSON")
        _, pos = parser.raw_decode(text, pos + 1)
        yield text[start:pos].encode()
        if text[pos] == "}":
            break
        start = pos
        pos += 1
    yield text[pos:].encode()


def encode(base, variant):
    if base.startswith(b'{"') and variant.startswith(b'{"'):
        try:
            refs = {}
            offset = 0
            for chunk in compact_fields(base):
                refs[chunk] = [offset, len(chunk)]
                offset += len(chunk)
            chunks = [refs[c] if c in refs else base64.b64encode(c).decode("ascii")
                      for c in compact_fields(variant)]
            return json.dumps({"ranges": chunks}, separators=(",", ":")).encode()
        except (IndexError, ValueError):
            pass  # Unrecognized formatting falls back to exact line matching.
    refs = {chunk: i for i, chunk in enumerate(fields(base))}
    chunks = [refs[c] if c in refs else base64.b64encode(c).decode("ascii")
              for c in fields(variant)]
    return json.dumps(chunks, separators=(",", ":")).encode()


def decode(base, recipe):
    parts = json.loads(recipe)
    if isinstance(parts, dict):
        return b"".join(base[c[0]:c[0]+c[1]] if isinstance(c, list)
                        else base64.b64decode(c, validate=True) for c in parts["ranges"])
    chunks = fields(base)
    return b"".join(chunks[c] if isinstance(c, int) else base64.b64decode(c, validate=True)
                    for c in parts)


def blob(store, key):
    return store / "objects" / key[:2] / key


def put(store, data, key):

    target = blob(store, key)
    if target.exists():
        if digest(target.read_bytes()) != key:
            raise ValueError(f"Damaged object: {key}")
        return key, 0
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as tmp:
        tmp.write(data)
    Path(tmp.name).replace(target)
    return key, len(data)


def build(store, manifest, source):
    original = json.loads(manifest.read_bytes())
    files = {n: {"bytes": m["bytes"], "sha256": m["sha256"]}
             for n, m in original["files"].items()}
    validate(files)
    added = saved = count = 0
    last = None
    for name, meta in sorted(files.items()):
        data = checked(name, (source / name).read_bytes(), meta)
        if "-vocal-" in name and name.endswith(".performance.json"):
            parent = name.split("-vocal-")[0] + ".performance.json"
            if parent in files:
                if parent != last:
                    base = checked(parent, (source / parent).read_bytes(), files[parent])
                    last = parent
                recipe = encode(base, data)
                if len(recipe) < len(data):
                    checked(name, decode(base, recipe), meta)
                    saved += len(data) - len(recipe)
                    count += 1
                    data = recipe
                    meta.update(base=parent, recipe=digest(data))
        added += put(store, data, meta.get("recipe", meta["sha256"]))[1]
    catalog = {"format": 1, "release": original.get("release"), "files": files}
    raw = json.dumps(catalog, sort_keys=True, indent=2).encode()
    path = store / "catalogs" / (digest(raw) + ".json")
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists():
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
            tmp.write(raw)
        Path(tmp.name).replace(path)
    elif path.read_bytes() != raw:
        raise ValueError("Damaged catalog")
    print(path, f"files={len(files)} recipes={count} saved={saved} added={added}")


def export(store, catalog, output=None, previous=None):
    raw = catalog.read_bytes()
    index = json.loads(raw)
    if index["format"] != 1 or catalog.stem != digest(raw):
        raise ValueError("Unknown or damaged catalog")
    files = index["files"]
    validate(files)
    old = json.loads(previous.read_bytes())["files"] if previous else {}
    validate(old)
    removed = old.keys() - files.keys()
    if removed:
        raise ValueError(f"Overlay cannot remove {len(removed)} assets. Export a clean tree.")
    if output:
        if output.exists():
            raise FileExistsError(output)
        output.parent.mkdir(parents=True, exist_ok=True)
        temp = Path(tempfile.mkdtemp(dir=output.parent, prefix=output.name + ".partial-"))
    count = size = 0
    last = None
    for name, meta in sorted(files.items()):
        if old.get(name, {}).get("sha256") == meta["sha256"]:
            continue
        if "recipe" in meta:
            parent = meta["base"]
            if parent != last:
                ref = files[parent]
                base = checked(parent, blob(store, ref["sha256"]).read_bytes(), ref)
                last = parent
            recipe = blob(store, meta["recipe"]).read_bytes()
            if digest(recipe) != meta["recipe"]:
                raise ValueError(f"Damaged recipe: {name}")
            data = decode(base, recipe)
        else:
            data = blob(store, meta["sha256"]).read_bytes()
        checked(name, data, meta)
        if output:
            target = temp / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as stream:
                stream.write(data)
        count += 1
        size += len(data)
    if output:
        temp.rename(output)
    print(f"verified={count} bytes={size} unchanged={len(files)-count}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("store", type=Path)
    commands = parser.add_subparsers(required=True, dest="command")
    create = commands.add_parser("build")
    create.add_argument("manifest", type=Path)
    create.add_argument("source", type=Path)
    for action in ("verify", "export"):
        cmd = commands.add_parser(action)
        cmd.add_argument("catalog", type=Path)
        if action == "export":
            cmd.add_argument("output", type=Path)
            cmd.add_argument("--previous", type=Path)
    args = parser.parse_args()
    if args.command == "build":
        build(args.store, args.manifest, args.source)
    elif args.command == "verify":
        export(args.store, args.catalog)
    else:
        export(args.store, args.catalog, args.output, args.previous)

