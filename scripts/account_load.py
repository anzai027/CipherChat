"""Run paired formal-account Release measurements with temporary certificates."""

import argparse
import json
from pathlib import Path
import os
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--baseline-driver", default="account_load.exe")
    parser.add_argument("--counts", nargs="+", type=int, default=[2, 10, 25, 50, 100])
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--messages", type=int, default=100)
    parser.add_argument("--soak", type=int, default=0)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if args.rounds < 1 or not 1 <= args.messages <= 100 or any(not 2 <= n <= 100 for n in args.counts):
        parser.error("counts must be 2–100, messages 1–100, and rounds positive")
    if args.soak < 0 or args.soak > 7200 or (args.soak and args.baseline):
        parser.error("soak requires one build and a duration from 1 to 7200 seconds")

    builds = [("candidate", args.candidate, "account_load.exe")]
    if args.baseline:
        builds.insert(0, ("baseline", args.baseline, args.baseline_driver))
    args.output.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, CIPHERCHAT_TIMING="1")
    failed = False
    with tempfile.TemporaryDirectory(prefix="cipherchat-load-certs-") as folder:
        certs = str(Path(folder) / "certs")
        subprocess.run([sys.executable, str(Path(__file__).with_name("certs.py")), certs], check=True)
        with (args.output / "results.jsonl").open("w", encoding="utf-8") as results:
            for count in args.counts:
                for run in range(1, args.rounds + 1):
                    for name, build, exe in builds[::1 if run % 2 else -1]:
                        log = args.output / f"{name}-{count}-{run}.log"
                        print(f"{name} clients={count} round={run}", flush=True)
                        result = subprocess.run(
                            [str((build / exe).resolve()), str((build / "chat_server.exe").resolve()),
                             certs, str(count), str(args.messages), str(args.soak)],
                            env=env, capture_output=True, text=True, encoding="utf-8", errors="replace",
                        )
                        log.write_text(result.stdout + result.stderr, encoding="utf-8")
                        row = {"build": name, "clients": count, "round": run,
                               "exit_code": result.returncode, "log": log.name}
                        if not result.returncode:
                            metrics = [json.loads(line) for line in result.stdout.splitlines() if line.startswith("{")]
                            if len(metrics) == 1:
                                row.update(metrics[0])
                            else:
                                row["error"] = "missing metrics"
                        failed |= bool(result.returncode or "error" in row)
                        print(json.dumps(row), file=results, flush=True)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
