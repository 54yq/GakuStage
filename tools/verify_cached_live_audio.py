"""Compare Octo-rendered audio with installed WAV PCM without writing decoded files."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import io
import json
from pathlib import Path
import subprocess
import sys
import wave


def fingerprint(source):
    with wave.open(source, "rb") as audio:
        return {"format": list(audio.getparams()[:4]),
                "pcmSha256": hashlib.sha256(audio.readframes(audio.getnframes())).hexdigest()}


def compare(row, game):
    assets = game / "GakuLoader/plugins/GakuStage.Assets"
    decoder = Path(__file__).with_name("render_cached_live_audio.py")
    command = [sys.executable, "-B", str(decoder), "--cache", str(game / "octo/v1/400"),
               "--timeline", row["timeline"], "--audio-resource", row["resource"],
               "--duration", str(row["duration"])]
    # Historical default editions can be baked from a replacement singer. Match the old PCM
    # before selecting that route, even if the profile has no vocal version suffix.
    methods = [True, False] if row["version"] else [False, True]
    failures = []
    expected = fingerprint(str(assets / row["wav"]))
    for override in methods:
        try:
            output = subprocess.run(command + (["--vocal-override"] if override else []),
                                    capture_output=True, timeout=45, check=True)
            actual = fingerprint(io.BytesIO(output.stdout))
        except (subprocess.SubprocessError, wave.Error) as error:
            message = getattr(error, "stderr", b"") or b""
            failures.append({"vocalOverride": override, "error": message.decode(errors="replace").splitlines()[-1:]
                             or [str(error)]})
            continue
        if actual == expected:
            return {"state": "pcm_identical", "vocalOverride": override, **actual}
        failures.append({"vocalOverride": override, "actual": actual})
    return {"state": "retain_wav", "expected": expected, "failedAttempts": failures}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("audit", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--profile", action="append", default=[])
    parser.add_argument("--limit", type=int)
    parser.add_argument("--defaults-only", action="store_true")
    parser.add_argument("--jobs", type=int, default=1)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be at least 1")
    audit = json.loads(args.audit.read_text(encoding="utf-8"))
    selected = [row for row in audit["profiles"]
                if row["state"] == "cache_ready_to_verify" and row["wavBytes"]
                and (not args.profile or row["profile"] in args.profile)
                and (not args.defaults_only or not row["version"])]
    if args.limit is not None:
        selected = selected[:args.limit]
    output = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for row, comparison in zip(selected, pool.map(lambda row: compare(row, args.game), selected)):
            result = {**row, **comparison}
            output.append(result)
            args.report.write_text(json.dumps(output, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
            print(row["profile"], result["state"], flush=True)
    if args.defaults_only and any(row["version"] for row in output):
        raise RuntimeError("The default-audio batch included a vocal edition")


if __name__ == "__main__":
    main()
