"""在 Windows 回环连接中测量真实服务器，只使用合成正文。"""
import argparse
import asyncio
import ctypes
from ctypes import wintypes
import json
import math
import os
from pathlib import Path
import socket
import ssl
import statistics
import struct
import subprocess
import sys
import tempfile
import time


def frame(message):
    data = json.dumps(message, ensure_ascii=False).encode()
    return struct.pack(">I", len(data)) + data


async def read(reader):
    size, = struct.unpack(">I", await reader.readexactly(4))
    if not 0 < size <= 65536:
        raise ValueError("invalid frame")
    return json.loads(await reader.readexactly(size))


def sample(process):
    times = [ctypes.c_ulonglong() for _ in range(4)]
    handle = wintypes.HANDLE(int(process._handle))
    if not ctypes.windll.kernel32.GetProcessTimes(handle, *(ctypes.byref(t) for t in times)):
        raise ctypes.WinError()

    class Memory(ctypes.Structure):
        _fields_ = [("size", wintypes.DWORD), ("faults", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in
            ("peak", "working", "pagedpeak", "paged", "poolpeak", "pool", "swap", "swappeak")]

    memory = Memory()
    memory.size = ctypes.sizeof(memory)
    if not ctypes.windll.psapi.GetProcessMemoryInfo(handle, ctypes.byref(memory), memory.size):
        raise ctypes.WinError()
    return (times[2].value + times[3].value) / 1e7, memory.peak / 1048576


async def trial(exe, folder, count, parallel):
    context = ssl.create_default_context(cafile=str(folder / "ca.pem"))
    context.minimum_version = ssl.TLSVersion.TLSv1_3
    sockets = [None] * count
    stages = dict(tcp=0, tls=0, login=0)
    receipts = set()
    arrivals = set()
    starts = {}
    delays = []
    duplicate = 0
    with subprocess.Popen([exe, folder / "server.pem", folder / "server.key", "0"],
                          stdout=subprocess.PIPE, creationflags=subprocess.CREATE_NO_WINDOW) as server:
        try:
            port = int(server.stdout.readline().split()[4])
            async def login(index):
                raw = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                raw.setblocking(False)
                try:
                    await asyncio.get_running_loop().sock_connect(raw, ("127.0.0.1", port))
                    stages["tcp"] += 1
                    reader, writer = await asyncio.open_connection(
                        sock=raw, ssl=context, server_hostname="localhost")
                except BaseException:
                    raw.close()
                    raise
                stages["tls"] += 1
                sockets[index] = reader, writer
                writer.write(frame({"type": "login", "name": f"user{index}"}))
                assert (await read(reader))["type"] == "welcome"
                stages["login"] += 1

            try:
                if parallel:
                    await asyncio.gather(*(login(i) for i in range(count)))
                else:
                    for index in range(count):
                        await login(index)
            except (OSError, asyncio.IncompleteReadError) as error:
                print(json.dumps(dict(requested=count, **stages, error=str(error), sent=0)), flush=True)
                return False

            async def participant(index):
                nonlocal duplicate
                reader, writer = sockets[index]
                peer = (index + 1) % count
                previous = (index - 1) % count
                for number in range(1, 101):
                    label = f"{index}/{number} 中文 English 🙂\n"
                    body = label + "x" * (1024 - len(label.encode()))
                    starts[index, number] = time.perf_counter()
                    writer.write(frame(dict(type="send", id=str(number), to=f"user{peer}", text=body)))
                    await writer.drain()
                    while (index, number) not in receipts or (previous, number) not in arrivals:
                        message = await read(reader)
                        kind = message["type"]
                        if kind == "users":
                            continue
                        if kind == "ack":
                            key = (index, int(message["id"]))
                            assert key in starts
                            duplicate += key in receipts
                            receipts.add(key)
                        elif kind == "private":
                            sender, serial = map(int, message["text"].split(" ", 1)[0].split("/"))
                            expected = f"{sender}/{serial} 中文 English 🙂\n"
                            assert message["text"] == expected + "x" * (1024 - len(expected.encode()))
                            assert sender == previous and message["from"] == f"user{sender}"
                            key = (sender, serial)
                            duplicate += key in arrivals
                            arrivals.add(key)
                            delays.append(1000 * (time.perf_counter() - starts[key]))
                        else:
                            raise ValueError(kind)

            before, _ = sample(server)
            start = time.perf_counter()
            await asyncio.gather(*(participant(i) for i in range(count)))
            elapsed = time.perf_counter() - start
            after, memory = sample(server)
            # 用同连接上的有序响应检查最后一条消息之后的重复帧。
            for reader, writer in sockets:
                writer.write(frame(dict(type="send", id="101", to="absent", text="end")))
                while True:
                    extra = await read(reader)
                    if extra["type"] == "error" and extra["code"] == "offline" and extra["id"] == "101":
                        break
                    if extra["type"] in ("private", "ack"):
                        duplicate += 1
                    else:
                        assert extra["type"] == "users"
            delays.sort()
            result = dict(clients=count, **stages, sent=len(starts), ack=len(receipts), received=len(arrivals),
                          duplicates=duplicate, disconnects=0, seconds=round(elapsed, 4),
                          per_second=round(len(arrivals)/elapsed, 1),
                          mean_ms=round(statistics.mean(delays), 3),
                          cpu_percent=round(100*(after-before)/elapsed/os.cpu_count(), 2),
                          peak_mib=round(memory, 2))
            for percent in (50, 95, 99):
                result[f"p{percent}_ms"] = round(delays[math.ceil(len(delays)*percent/100)-1], 3)
            print(json.dumps(result), flush=True)
            assert len(starts) == len(receipts) == len(arrivals) == count*100 and duplicate == 0
            return True
        finally:
            for pair in sockets:
                if pair:
                    pair[1].close()
            server.terminate()


async def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    parser.add_argument("--counts", nargs="+", type=int, default=[2, 10, 32, 50, 63, 64, 65, 80, 100])
    parser.add_argument("--parallel", action="store_true")
    args = parser.parse_args()
    success = True
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp) / "cert"
        subprocess.run([sys.executable, "scripts/certs.py", folder], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        for count in args.counts:
            passed = await asyncio.wait_for(trial(args.directory / "tls_test_server.exe", folder, count, args.parallel), 60)
            if not passed:
                success = False
    return 0 if success else 2


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
