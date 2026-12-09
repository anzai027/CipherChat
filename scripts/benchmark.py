"""以相同消息驱动器比较 TLS 和 Signal，服务器在单独的进程中。"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from load import sample

parser = argparse.ArgumentParser()
parser.add_argument("build", type=Path)
parser.add_argument("--counts", type=int, nargs="+", default=[2, 10, 50, 100])
parser.add_argument("--rounds", type=int, default=3)
parser.add_argument("--host", choices=("localhost", "127.0.0.1"), default="localhost")
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
build = args.build.resolve()
with tempfile.TemporaryDirectory() as temp, args.output.open("x", encoding="utf-8") as output:
    root = Path(temp)
    cert = root / "cert"
    subprocess.run([sys.executable, "scripts/certs.py", cert], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for run in range(args.rounds):
        for count in args.counts:
            for mode in (["tls", "signal"] if run % 2 == 0 else ["signal", "tls"]):
                work = root / f"{run}-{count}-{mode}"
                work.mkdir()
                env = dict(os.environ, CIPHERCHAT_SERVER_DATA=str(work), CIPHERCHAT_BENCH_HOST=args.host)
                server = "tls_test_server"
                if mode == "signal":
                    server = "signal_test_server" if (build / "signal_test_server.exe").exists() else "chat_server"
                with subprocess.Popen([build / (server + ".exe"), cert / "server.pem", cert / "server.key", "0"],
                                      env=env, stdout=subprocess.PIPE, creationflags=subprocess.CREATE_NO_WINDOW) as proc:
                    try:
                        port = proc.stdout.readline().split()[4].decode()
                        result = work / "result.json"
                        baseline, _ = sample(proc)
                        start = time.perf_counter()
                        with subprocess.Popen([build / "message_bench.exe", mode, str(count), port, cert / "ca.pem", result],
                                              env=env, creationflags=subprocess.CREATE_NO_WINDOW) as client:
                            try:
                                code = client.wait(timeout=1800)
                            except BaseException:
                                client.kill()
                                raise
                            wall = time.perf_counter() - start
                            cpu, memory = sample(client)
                            used, peak = sample(proc)
                        row = json.loads(result.read_text(encoding="utf-8")) if result.exists() else {}
                        row.update(round=run+1, mode=mode, clients=count, exit=code, wall=wall, host=args.host,
                                   client_cpu_seconds=cpu, server_cpu_seconds=used-baseline,
                                   client_cpu_percent=100*cpu/wall/os.cpu_count(),
                                   server_cpu_percent=100*(used-baseline)/wall/os.cpu_count(),
                                   client_peak_mib=memory, server_peak_mib=peak)
                        print(json.dumps(row), file=output, flush=True)
                        if code:
                            raise SystemExit(code)
                    finally:
                        proc.terminate()
