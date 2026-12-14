"""Serial Windows group tests. Never discard a failed round."""
from account_load import awake
from pathlib import Path
import ctypes as c
import datetime
import json
import os
import subprocess
import sys
import time

kernel = c.WinDLL("kernel32")
number = c.c_ulonglong


def sample():
    ticks = number()
    values = [number() for _ in range(3)]
    if not kernel.QueryUnbiasedInterruptTime(c.byref(ticks)) or not kernel.GetSystemTimes(
            *(c.byref(v) for v in values)):
        raise OSError("clock counters")
    return dict(time=datetime.datetime.now().astimezone().isoformat(),
                mono=time.monotonic(), awake=ticks.value / 1e7,
                system=[v.value for v in values])


def run(folder, path, index):
    name = folder / (str(index) + "-" + path.name)
    start = sample()
    with name.with_suffix(".log").open("x") as log, name.with_suffix(".jsonl").open("x") as stats:
        with subprocess.Popen(["ctest", "--test-dir", str(path), "-V", "--no-tests=error",
                               "-R", r"^cipherchat\.group_capacity$"],
                              stdout=log, stderr=subprocess.STDOUT) as process:
            while process.poll() is None:
                row = sample()
                row["log_bytes"] = log.tell()
                print(json.dumps(row), file=stats, flush=True)
                try:
                    process.wait(10)
                except subprocess.TimeoutExpired:
                    pass
    end = sample()
    sec = end["mono"] - start["mono"]
    result = dict(run=name.name, start=start["time"], end=end["time"], seconds=sec,
                  gap=sec - (end["awake"] - start["awake"]), code=process.returncode)
    with (folder / "summary.jsonl").open("a") as file:
        print(json.dumps(result), file=file)
    print(result, flush=True)
    return process.returncode


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    folder.mkdir()
    paths = [Path(p).resolve(strict=True) for p in sys.argv[3:]]
    failed = False
    with awake(True):
        for i in range(int(sys.argv[2])):
            if os.environ.get("CIPHERCHAT_GROUP_MIXED") == "1":
                os.environ["CIPHERCHAT_GROUP_ROUND"] = str(int(sys.argv[2]) * 1000 + i + 1)
            for path in paths:
                failed |= bool(run(folder, path, i + 1))
                if failed and os.environ.get("CIPHERCHAT_GROUP_MIXED") == "1":
                    sys.exit(1)
    sys.exit(int(failed))
