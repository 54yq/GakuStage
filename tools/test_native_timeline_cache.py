"""Run the C++ original path (including rejected Unity opens) with local Octo answers."""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from audit_native_lives import local_source
from prepare_native_bundles import WORKSPACE


def verify(game, executable):
    sys.path.insert(0, str(WORKSPACE / "Gakumas-Resource-Downloader"))
    from catalog import decode_manifest
    table = max((game / "octo/pdb/400").glob("[0-9]*/octocacheevai"),
                key=lambda p: int(p.parent.name))
    cache = game / "octo/v1/400"
    plugins = game / "GakuLoader/plugins"
    entries = decode_manifest(table.read_bytes())["entries"]
    requests = (plugins / "GakuStage/Prepare/requests.tsv").read_text("utf-8-sig").splitlines()
    targets = [row.split()[1] for row in requests if row.split()[2].startswith("tln_live_")]
    assert targets
    with tempfile.TemporaryDirectory(dir=executable.parent) as tmp:
        index = Path(tmp) / "octo.tsv"
        with index.open("w", encoding="utf-8") as output:
            for entry in entries:
                name = entry["name"]
                if entry["section"] != 2 or not name.startswith(("loa_live_", "mog_live_chr_", "mot_live_chr_", "tln_live_")):
                    continue
                path = local_source(entry["id"], entry, cache, ())
                if path:
                    print(name + ".bundle", path[1].relative_to(cache).as_posix(), file=output)
        text = subprocess.check_output([str(executable), str(plugins), str(index)], timeout=600, text=True)
        match = re.fullmatch(r"routes=(\d+) original=(\d+) extra=(\d+)", text.strip())
        assert match and int(match[1]) == len(targets) and int(match[2]) == len(set(targets)), text
        print(text.strip())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    verify(args.game.resolve(), args.executable.resolve())
