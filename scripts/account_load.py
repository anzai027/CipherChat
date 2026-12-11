"""Run paired formal-account Release measurements with temporary certificates."""

import argparse
from contextlib import contextmanager
from datetime import datetime
import json
from pathlib import Path
import os
import subprocess
import sys
import tempfile


@contextmanager
def awake(enabled):
    if not enabled:
        yield
        return
    import ctypes
    state = ctypes.WinDLL("kernel32", use_last_error=True).SetThreadExecutionState
    state.argtypes = [ctypes.c_uint32]
    state.restype = ctypes.c_uint32
    continuous, system = 0x80000000, 0x00000001
    if not state(continuous | system):
        raise OSError("Windows rejected the temporary idle-sleep request")
    try:
        yield
    finally:
        state(continuous)


def selected(value):
    try:
        build, count, run = value.split(":")
        count, run = int(count), int(run)
        if build in ("baseline", "candidate") and 2 <= count <= 100 and run >= 1:
            return build, count, run
    except ValueError:
        pass
    raise argparse.ArgumentTypeError("expected baseline:clients:round or candidate:clients:round")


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
    parser.add_argument("--case", action="append", type=selected, help="run only the given cases, in order")
    parser.add_argument("--keep-awake", action="store_true", help="request no automatic idle sleep during the run")
    args = parser.parse_args()
    if args.rounds < 1 or not 1 <= args.messages <= 100 or any(not 2 <= n <= 100 for n in args.counts):
        parser.error("counts must be 2–100, messages 1–100, and rounds positive")
    if args.soak < 0 or args.soak > 7200 or (args.soak and args.baseline):
        parser.error("soak requires one build and a duration from 1 to 7200 seconds")
    if args.keep_awake and sys.platform != "win32":
        parser.error("--keep-awake requires Windows")

    builds = {"candidate": (args.candidate, "account_load.exe")}
    if args.baseline:
        builds = {"baseline": (args.baseline, args.baseline_driver), **builds}
    cases = args.case or [(name, count, run) for count in args.counts
                          for run in range(1, args.rounds + 1)
                          for name in list(builds)[::1 if run % 2 else -1]]
    if len(set(cases)) != len(cases) or any(name not in builds for name, _, _ in cases):
        parser.error("cases must be unique and have a configured build")
    args.output.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, CIPHERCHAT_TIMING="1")
    failed = False
    with awake(args.keep_awake), tempfile.TemporaryDirectory(prefix="cipherchat-load-certs-") as folder:
        certs = str(Path(folder) / "certs")
        subprocess.run([sys.executable, str(Path(__file__).with_name("certs.py")), certs], check=True)
        with (args.output / "results.jsonl").open("w", encoding="utf-8") as results:
            for name, count, run in cases:
                build, exe = builds[name]
                log = args.output / f"{name}-{count}-{run}.log"
                started = datetime.now().astimezone().isoformat(timespec="seconds")
                print(f"{name} clients={count} round={run}", flush=True)
                result = subprocess.run(
                    [str((build / exe).resolve()), str((build / "chat_server.exe").resolve()),
                     certs, str(count), str(args.messages), str(args.soak)],
                    env=env, capture_output=True, text=True, encoding="utf-8", errors="replace",
                )
                ended = datetime.now().astimezone().isoformat(timespec="seconds")
                log.write_text(result.stdout + result.stderr, encoding="utf-8")
                row = {"build": name, "clients": count, "round": run, "started_at": started, "ended_at": ended,
                       "exit_code": result.returncode, "log": log.name}
                metrics = [json.loads(line) for line in result.stdout.splitlines() if line.startswith("{")]
                if len(metrics) == 1:
                    row.update(metrics[0])
                elif not result.returncode:
                    row["error"] = "missing metrics"
                failed |= bool(result.returncode or "error" in row)
                print(json.dumps(row), file=results, flush=True)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
