"""Build a per-output version index and retain known released output identities."""
from pathlib import Path
import json
import hashlib
from zipfile import ZipFile


def write_versions(root, record=False):
    ledger = Path(__file__).resolve().parents[1] / "data/timeline-history.json"
    history = json.loads(ledger.read_text("utf8"))
    with ZipFile(root / "timelines.zip") as archive:
        targets = json.loads(archive.read("targets.json"))
    package = root / "timelines.zip"
    digest = hashlib.sha256()
    with package.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    lines = [f"#stage-v1\t{digest.hexdigest()}\t{package.stat().st_size}\t-\n"]
    for name, meta in sorted(targets.items()):
        sha = meta["sha256"]
        previous = sorted(set(history.get(name, [])) - {sha})
        history[name] = sorted(previous + [sha])
        lines.append(f"{name}\t{sha}\t{meta['bytes']}\t{','.join(previous) or '-'}\n")
    data = "".join(lines).encode("ascii")
    (root / "versions.tsv").write_bytes(data)
    if record:
        ledger.write_text(json.dumps(history, sort_keys=True, indent=2) + "\n", encoding="utf8")
    print("timeline package", digest.hexdigest(), len(targets))


if __name__ == "__main__":
    import sys
    write_versions(Path(sys.argv[1]), "--record-release" in sys.argv)
