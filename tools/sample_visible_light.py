"""Sample one Unity light at a paused Live frame through the installed Gaku probes."""

import argparse
import json
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "GakuAutoTools" / "python"))
from client import GakuAutoToolsClient


def call(client, name, **arguments):
    reply = client.call_tool(name, arguments)
    if reply.get("ok") is False:
        raise RuntimeError(f"{name}: {reply}")
    return reply.get("result", reply)


def sample(client, native, seconds, path):
    if native:
        call(client, "motion.live_pause", paused=True)
        call(client, "motion.live_seek", seconds=seconds)
    else:
        call(client, "stage.native_transport", operation="play", value=False)
        call(client, "stage.native_transport", operation="seek", seconds=seconds)

    deadline = time.monotonic() + 10
    while True:
        state = call(client, "motion.live_state" if native else "stage.status")
        paused = state.get("paused") if native else state.get("playing") is False
        ready = state.get("confirmed") if native else state.get("stageCameraOutput")
        if ready and paused and abs(state["time"] - seconds) < 0.002 and not state.get("seekPending"):
            break
        if time.monotonic() >= deadline:
            raise RuntimeError(f"Could not confirm the requested paused time: {state}")
        time.sleep(0.1)

    def probe(**arguments):
        return call(client, "stage.lighting_probe", nativeCamera=native, **arguments)

    try:
        inventory = probe(action="start", fixtureMode="inventory", frames=1)
        matches = [light for light in inventory["otherLights"] if light["path"] == path]
        if len(matches) != 1:
            raise RuntimeError(f"Expected one light at {path!r}, found {len(matches)}")
        light = matches[0]
        probe(action="start", fixtureMode="visibleLights", otherFixtureIds=[light["id"]], frames=120)
        deadline = time.monotonic() + 8
        while True:
            report = probe(action="read", limit=1)
            lights = report.get("visibleLights", {})
            sampled = [
                row for key, row in lights.items()
                if key in ("initializeRenderingData", "rendererSetup", "setupLights", "updateVisibleLights")
                and row.get("readArrays", 0) > 0
            ]
            if sampled:
                break
            if time.monotonic() >= deadline:
                raise RuntimeError(f"No camera-matched visible light sample: {lights}")
            time.sleep(0.1)
        frame = next(iter(report.get("frames", [])), {})
        if abs(frame.get("stageTime", -1) - seconds) >= 0.002:
            raise RuntimeError(f"Probe sampled a different time: {frame}")
        if len({row["index"] >= 0 for row in sampled}) != 1:
            raise RuntimeError(f"Rendering passes disagree on light membership: {lights}")
        return {
            "mode": "native" if native else "stage",
            "time": frame["stageTime"],
            "shot": frame["shot"],
            "light": light,
            "present": sampled[0]["index"] >= 0,
            "visibleLights": lights,
            "drawPasses": report.get("drawPasses"),
        }
    finally:
        probe(action="stop", limit=0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("native", "stage"))
    parser.add_argument("--seconds", type=float, required=True)
    parser.add_argument("--light", required=True, help="Exact Unity hierarchy path")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = sample(GakuAutoToolsClient(), args.mode == "native", args.seconds, args.light)
    output = json.dumps(result, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(output + "\n", encoding="utf-8")
    print(output)


if __name__ == "__main__":
    main()
