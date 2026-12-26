"""Read-only regression of the runtime selectors against the prior rig variants."""
import argparse
import hashlib
from pathlib import Path
import runpy
import subprocess
import warnings

import UnityPy
from prepare_native_bundles import INVENTORY


def definitions(raw):
    result = {}
    for obj in UnityPy.load(raw).objects:
        if (obj.type.name != "MonoBehaviour" or
                obj.parse_monobehaviour_head().m_Script.read().m_ClassName != "ActorMotionDefine"):
            continue
        value = obj.read_typetree()
        base = value["baseAnimation"]
        clip = obj.assets_file.objects[base.pop("clip")["m_PathID"]].read_typetree()
        clip.pop("m_Name")
        result[value.pop("m_Name")] = value, clip
    return result


def verify(game, executable):
    warnings.filterwarnings("ignore", category=Warning, module="UnityPy")
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    stage = game / "GakuLoader/plugins/GakuStage"
    unmask = runpy.run_path(str(INVENTORY))["unmask"]
    lines = []
    count = 0
    seen = set()
    for line in (stage / "Prepare/corrections.tsv").read_text(encoding="utf-8").splitlines():
        _, output, _, digest, name, path, _, raw_hash, masked = line.split("\t")
        tongue = output.startswith("gakustage_no_tongue_")
        if output in seen or not (tongue or output.startswith("gakustage_rig_")):
            continue
        seen.add(output)
        old = (stage / "Assets" / output).read_bytes()
        raw = (game / "octo/v1/400" / path).read_bytes()
        if hashlib.sha256(raw).hexdigest() != raw_hash or hashlib.sha256(old).hexdigest() != digest:
            raise ValueError(f"Cache or baseline changed for {name}")
        source = definitions(unmask(raw, name.removesuffix(".bundle")) if masked == "1" else raw)
        reference = definitions(old)
        if not source:
            raise ValueError(f"No native ActorMotionDefine in {name}")
        prefix = "gakustage_no_tongue_" if tongue else "gakustage_model_rig_"
        for key, (value, clip) in source.items():
            baseline, old_clip = reference[prefix + key.lower()]
            original = value["baseAnimation"].pop("bindings")
            retained = baseline["baseAnimation"].pop("bindings")
            if value != baseline:
                raise ValueError(f"Non-binding differences in {key}")
            if clip != old_clip and (original == retained or
                                     set(k for k in clip if clip[k] != old_clip[k]) != {"m_ClipBindingConstant"}):
                raise ValueError(f"Animation data changed in {key}")
            for binding in original:
                lines.append("\t".join(("tongue" if tongue else "secondary", binding["type"], binding["path"],
                                        binding["name"], "0" if binding in retained else "1")))
            count += 1
    if not seen or not lines:
        raise ValueError("No installed regression baselines")
    subprocess.run([str(executable.resolve()), "--stdin"], input=("\n".join(lines) + "\n").encode(), check=True)
    print(f"Verified {len(seen)} source bundles, {count} definitions, {len(lines)} bindings")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("executable", type=Path, help="compiled test_native_rig_mask.cpp")
    args = parser.parse_args()
    verify(args.game, args.executable)
