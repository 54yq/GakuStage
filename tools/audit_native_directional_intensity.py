"""Check native directional Light inputs and the old Stage intensity override across the local catalog."""
import argparse
from collections import Counter, defaultdict
from hashlib import md5
import json
from pathlib import Path
import runpy

import UnityPy

from audit_native_lives import rows_from_catalog
from prepare_native_bundles import WORKSPACE
from prepare_roar_timeline import authored_directional_light


def read(path):
    return json.loads(path.read_text("utf-8-sig"))


def directional_lights(environment):
    entries = []
    for obj in environment.objects:
        if obj.type.name != "Light":
            continue
        light = obj.read()
        if light.m_Type != 1:
            continue
        entries.append({"id": obj.path_id, "name": light.m_GameObject.read().m_Name,
                        "enabled": bool(light.m_Enabled), "intensity": light.m_Intensity})
    return entries


def inspect(environment):
    lights = directional_lights(environment)
    result = {"lights": lights}
    try:
        result["equipment"] = authored_directional_light(environment, "Directional Light")
    except (AttributeError, KeyError, LookupError, TypeError, ValueError) as error:
        result["equipmentUnavailable"] = str(error)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--audit", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    catalog = {row["name"]: row for row in rows_from_catalog().values()}
    decode = runpy.run_path(str(WORKSPACE / "Gakumas-Resource-Downloader/downloads.py"))["unmask_bundle"]
    native_info = {}
    for row in read(args.audit)["timelines"]:
        name = row["id"]
        try:
            src = Path(row["source"])
            data = src.read_bytes()
            if not data.startswith(b"UnityFS\0"):
                if md5(data).hexdigest() != catalog[name]["md5"]:
                    raise ValueError("Cached asset changed since the native catalog was indexed")
                data = decode(data, name)
            native_info[name] = inspect(UnityPy.load(data))
        except (AttributeError, KeyError, LookupError, OSError, TypeError, ValueError) as error:
            native_info[name] = {"error": str(error)}

    by_package = defaultdict(list)
    for path in sorted(args.assets.glob("*.performance.json")):
        profile = read(path)
        if profile.get("timeline"):
            by_package[profile["timeline"]].append(
                (path.name, {key: profile.get(key) for key in ("sourceTimeline", "directionalLight")}))

    packages = {}
    for name, profiles in sorted(by_package.items()):
        native_id = profiles[0][1].get("sourceTimeline") or name.removesuffix("-stage-performance.bundle")
        if name == "roar-stage-performance.bundle":
            native_id = "tln_live_jsna-006"
        original = native_info.get(native_id, {})
        before = [row[0] for row in profiles if row[1].get("directionalLight")
                  and not row[1]["directionalLight"].get("rotationOnly")
                  and any(not cue.get("nativeOnly") for cue in row[1]["directionalLight"].get("cues", []))]
        result = packages[name] = {"source": native_id, "profiles": len(profiles), "oldOverrideProfiles": before}
        try:
            imported = inspect(UnityPy.load(str(args.assets / name)))
        except (KeyError, LookupError, OSError, TypeError, ValueError) as error:
            result["error"] = str(error)
            continue
        def light_values(lights):
            return sorted((light["name"], light["enabled"], light["intensity"]) for light in lights)
        result["sourceLights"] = original.get("lights")
        result["importedLights"] = imported["lights"]
        result["serializedIntensityMatches"] = (light_values(original["lights"]) == light_values(imported["lights"])
                                                 if "lights" in original else None)
        result["sourceEquipmentMatches"] = (imported.get("equipment") == original.get("equipment")
                                             if original.get("equipment") else None)
        config = profiles[0][1].get("directionalLight") or {}
        bound = [light for light in imported["lights"] if light["name"] == config.get("light")]
        if len(bound) == 1:
            result["defaultIntensity"] = bound[0]["intensity"]
            result["equipmentStepsDifferentFromDefault"] = sum(
                not cue.get("nativeOnly") and abs(cue["intensity"] - bound[0]["intensity"]) > .001
                for cue in config.get("cues", []))
        result["equipmentUnavailable"] = imported.get("equipmentUnavailable")
        if native_id == "tln_live_hski-004":
            result["wildestFlowerNear27Seconds"] = {
                "nativeRenderAt27_11": 0.1, "oldStageRenderAt27_35": 0.8,
                "oldStageAfterReleasingIntensityOverride": 0.1,
                "serializedEquipmentAt27_35": [cue for cue in config.get("cues", [])
                                               if cue["start"] <= 27.346395 < cue["end"]]}
    summary = {
        "sourceTimelines": len(native_info),
        "sourceReadErrors": sum("error" in row for row in native_info.values()),
        "sourceTimelinesWithDirectionalLights": sum(bool(row.get("lights")) for row in native_info.values()),
        "uniqueInstalledPerformanceBundles": len(packages),
        "installedProfiles": sum(row["profiles"] for row in packages.values()),
        "packagesExposedToOldOverride": sum(bool(row["oldOverrideProfiles"]) for row in packages.values()),
        "profilesExposedToOldOverride": sum(len(row["oldOverrideProfiles"]) for row in packages.values()),
        "serializedIntensityComparisons": dict(Counter(str(row.get("serializedIntensityMatches"))
                                                       for row in packages.values())),
        "equipmentComparisons": dict(Counter(str(row.get("sourceEquipmentMatches"))
                                            for row in packages.values())),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps({"summary": summary, "packages": packages, "native": native_info},
                                     ensure_ascii=False, indent=2) + "\n", "utf-8")
    print(summary, flush=True)


if __name__ == "__main__":
    main()
