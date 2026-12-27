"""Merge the prepared exam profiles into the existing Stage resource library."""
import json
from pathlib import Path
from zipfile import ZipFile

from prepared_bundle_source import WORKSPACE
from stage_resources import Library, NAME


def merge_exam(previous, exam, work, index, replacements):
    assets = exam / "Assets"
    prepare = exam / "Prepare"
    prefix = "GakuStage/Assets/"
    base = work / "Assets"
    base.mkdir()
    with ZipFile(previous) as archive:
        # Apply exam bindings on top of an explicitly refreshed Live library.
        # Otherwise --exam silently replaces the --asset input with the old ZIP.
        live = replacements.get(prefix + NAME)
        (base / NAME).write_bytes(live.read_bytes() if live is not None else archive.read(prefix + NAME))

        objects = dict(line.split() for line in archive.read("GakuStage/StageOctoObjects.tsv").decode().splitlines())
    for path in (index.with_name("stage_octo_objects.tsv"), exam / "StageOctoObjects.tsv"):
        for line in path.read_text("utf-8-sig").splitlines():
            key, value = line.split()
            if objects.setdefault(key, value) != value:
                raise ValueError("Conflicting Octo object: "+key)
    (work / "stage_octo_objects.tsv").write_bytes(
        "".join(f"{k}\t{v}\n" for k, v in sorted(objects.items())).encode())
    (work / index.name).write_bytes(index.read_bytes())
    changes = {}
    profiles = sorted(assets.glob("*.performance.json"))
    expected = {"env_3d_prod_hifstage-00-00-noon", "env_3d_live_audition-00-00-noon",
                "env_3d_live_courtyard-00-00-noon-exam"}
    expected.update(f"env_3d_prod_audition-0{i}-00-noon" for i in range(4))
    if {p.name.removesuffix(".performance.json") for p in profiles} != expected:
        raise ValueError("Expected seven exam profiles in isolated output")
    for path in profiles:
        data = path.read_bytes()
        profile = json.loads(data)
        if profile["stage"] != path.name.removesuffix(".performance.json").removesuffix("-exam"):
            raise ValueError("Mismatched exam scene: "+path.name)
        changes[path.name] = data
        for bundle in (profile["stage"]+".bundle", profile["timeline"]):
            if Path(bundle).name != bundle:
                raise ValueError(bundle)
            for suffix in (".deps", ".octo.tsv"):
                side = assets / (bundle + suffix)
                if side.exists() or bundle == profile["timeline"] or bundle.startswith("env_3d_prod_"):
                    changes[side.name] = side.read_bytes()
    for name in ("corrections.tsv", "corrections.zip"):
        replacements["GakuStage/Prepare/"+name] = prepare / name
    output = work / NAME
    library = Library(base)
    library.dll = Library(WORKSPACE.parent/"Normal/gakumas/GakuLoader/plugins/GakuStage/Assets").zstd()
    output.write_bytes(library.build(changes))
    replacements[prefix + NAME] = output
    return work / index.name
