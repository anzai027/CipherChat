"""在已启动的 iPad 模拟器上请求真实设备转向。"""
import json
from pathlib import Path
import struct
import subprocess
import time

project = Path("scripts/apple/Turn.xcodeproj")
derived = Path("build/apple/Turn")
log = Path("evidence/turn.log")


def prepare():
    # 测试工具独立签名，永远不会装进真机包。
    with log.open("w") as stream:
        subprocess.run(["xcodebuild", "build-for-testing", "-quiet", "-project", project,
                        "-scheme", "Turn", "-configuration", "Debug",
                        "-destination", "generic/platform=iOS Simulator", "-derivedDataPath", derived],
                       stdout=stream, stderr=subprocess.STDOUT, check=True, timeout=180)


def geometry(w, h, width, height):
    # simctl 有时按面板的物理方向保存原图，实际窗口方向从应用获取。
    if w <= h or w < 1130 or min(h, width, height) <= 0:
        raise RuntimeError("Expected a landscape iPad window")
    if width * h == height * w:
        return "landscape"
    if height * h == width * w:
        return "portrait display buffer"
    raise RuntimeError(f"Unexpected screenshot size {width} x {height}")


def check(client, tag, details=None):
    row = client.wait(lambda r: r["width"] > r["height"] and r["width"] >= 1130 and
                      r["inboxView"] and not r["locked"] and
                      (details is None or (r["roomView"] and r["detailsView"] == details and r["writable"])))
    if (row["pid"] != client.pid or row["state"] != "online" or row["id"] != client.id or
            (details is not None and row["trust"] != "verified")):
        raise RuntimeError("iPad account or connection changed on rotation")
    client.shot(tag)
    with (log.parent / ("tablet-" + tag + ".png")).open("rb") as file:
        width, height = struct.unpack(">II", file.read(24)[16:24])
    layout = geometry(row["width"], row["height"], width, height)
    after = json.loads(client.latest().read_text())
    if any(row[key] != after[key] for key in ("pid","id","width","height","state","inboxView","roomView","detailsView","locked")):
        raise RuntimeError("iPad view changed during capture")
    print("PASS iPad", tag, row["width"], row["height"], "points,", width, height, "pixels", layout, flush=True)


def turn(client, overview=False):
    plans = list((derived / "Build/Products").glob("Turn*.xctestrun"))
    if len(plans) != 1:
        print("SKIP iPad landscape check, simulator test bundle unavailable. See turn.log")
        return
    args = ["xcodebuild", "test-without-building", "-xctestrun", plans[0],
            "-destination", "platform=iOS Simulator,id=" + client.device,
            "-parallel-testing-enabled", "NO"]
    with log.open("a") as stream, subprocess.Popen(args, stdout=stream, stderr=subprocess.STDOUT) as test:
        try:
            deadline = time.monotonic() + 240
            while test.poll() is None and time.monotonic() < deadline:
                row = json.loads(client.latest().read_text())
                if row["width"] > row["height"]:
                    break
                time.sleep(0.25)
            else:
                raise RuntimeError("Simulator rotation did not reach the app. See turn.log")
            if overview:
                check(client, "overview")
            else:
                check(client, "landscape", False)
                client.order("page", "info", lambda r: r["page"] == "info")
                check(client, "columns", True)
            client.stop()
            if test.wait(timeout=90):
                raise RuntimeError("XCTest reported a failure. See turn.log")
            print("PASS iPad XCTest", "orientation diagnostic" if overview else "landscape", flush=True)
        finally:
            if test.poll() is None:
                test.terminate()
                try:
                    test.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    test.kill()


if __name__ == "__main__":
    prepare()
