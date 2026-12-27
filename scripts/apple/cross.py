"""iPhone 先运行原第 17 版，保留沙箱覆盖安装，再和独立的原生 iPad 互通。"""
import configparser
import os
import time
from host.check import host, verify as handshake
from pathlib import Path
import subprocess
import tempfile

from studio import Native, start, inputs, version, baseline, old, sim, devices, boot, app, bundle, take, exercise, require


def verify(one, two):
    require(one.id != two.id, "two distinct accounts in two different device containers")
    one.order("request", two.id)
    two.wait(lambda row: row["requests"] == 1)
    two.order("accept", one.id)
    for a, b in [(one, two), (two, one)]:
        a.wait(lambda row: row["friends"] == 1 and row["requests"] == 0)
        a.order("peer", b.id, lambda row: row["peer"] == b.id and row["trust"] == "new")
    before = one.order("identity", until=lambda row: row["number"])["number"]
    after = two.order("identity", until=lambda row: row["number"])["number"]
    require(before == after, "safety number computed independently by Qt mobile and native bridge")
    for client in [one, two]:
        client.order("verify", until=lambda row: row["trust"] == "verified")
    return before


def team(phone, pad):
    room = phone.order("create", pad.id, lambda row: row["room"] and row["joined"])["room"]
    require(bool(room), "Qt mobile group creation acknowledged by host")
    pad.wait(lambda row: row["room"] == room and row["invited"])
    pad.order("room", room, lambda row: row["peer"] == room)
    pad.order("join", until=lambda row: row["joined"])
    phone.wait(lambda row: row["room"] == room)
    phone.order("room", room, lambda row: row["peer"] == room and row["send"])
    pad.wait(lambda row: row["peer"] == room and row["send"])
    phone.message(pad, "周末的小组徒步安排确认了。")
    pad.message(phone, "收到，我带上相机。")
    phone.wait(lambda row: row["roomView"] and row["writable"] and row["bottom"])
    require(True, "joined and decrypted Qt group messages on both clients")
    return room


def check(client, contact, safety, room):
    client.wait(lambda x: x["friends"] == 1 and x["joined"] and x["room"] == room and x["listed"] == 2)
    state = client.order("peer", contact, lambda row: row["peer"] == contact and row["trust"] == "verified")
    require(state["number"] == safety, "same verified safety number and contact after the upgrade")
    for body in ["周六去湖边走走？", "好啊，九点在北门见。", "已经到北门啦。"]:
        client.order("expect", body, lambda row: row["found"] and row["copies"] == 1)
    require(True, "both old private messages and the offline message, one copy each")
    group = client.order("room", room, lambda x: x["peer"] == room and x["send"])
    require(group["joined"], "same group and membership after upgrade")
    for body in ["周末的小组徒步安排确认了。", "收到，我带上相机。"]:
        client.order("expect", body, lambda row: row["found"] and row["copies"] == 1)
    client.order("peer", contact, lambda x: x["peer"] == contact and x["trust"] == "verified")
    require(True, "group history and account checks complete")


def marker(client, existing):
    name = "Existing protected marker" if existing else "New protected marker"
    require(name in (client.path/"progress").read_text(), client.role+" "+name)


def reopen(first, port, cold=False):
    require((first.path/"storage").is_file() and not (first.path/"server.key").exists(),
            "original tablet client container with no server material")
    pad = Native("tablet", first.device, "tablet-upgrade", first.path)
    marker(pad, True)
    if cold:
        pad.view("login")
        exercise.test(pad, ["Native/testRestoredInstallation"], ["version"], "cold-pad")
        pad.wait(lambda row: row["pid"] == pad.pid and row["state"] == "offline" and not row["working"])
        require(True, "login screen displayed previous installation after a cold iPad boot")
    start = time.monotonic()
    pad.authenticate(port, first.id)
    print("iPad session restored in seconds", round(time.monotonic()-start, 3), flush=True)
    return pad


def written(root):
    # 旧版异步保存外观设置，只有原文件实际写入后才能终止旧进程。
    start = time.monotonic()
    while time.monotonic()-start < 10:
        for path in root.glob("**/profiles/*/device.vault.connection.ini"):
            if path.is_symlink() or path.stat().st_size > 65536:
                continue
            prefs = configparser.ConfigParser(interpolation=None)
            try:
                prefs.read_string(path.read_text(encoding="utf-8-sig"))
            except (OSError, UnicodeError, configparser.Error):
                continue
            if prefs.get("mobile", "theme", fallback="") == "2":
                print("PASS dark theme persisted to disk by Qt mobile in ms",
                      round(1000*(time.monotonic()-start), 2), flush=True)
                return
        time.sleep(0.08)
    raise RuntimeError("Qt mobile did not persist the dark theme before shutdown")


def checkup(cert, port, *clients):
    start = time.monotonic()
    handshake(cert, port)
    print("Independent TLS check in ms", round(1000*(time.monotonic()-start), 2), flush=True)
    for client in clients:
        start = time.monotonic()
        state = client.order("audit", until=lambda r: r["state"] == "online" and r["tls"] and r["certificate"])
        require(state["pid"] == client.pid and state["id"] == client.id,
                client.role+" retained account and process on verified connection")
        print(client.role, "audit response in ms", round(1000*(time.monotonic()-start), 2), flush=True)


def retained(restored, contact, safety, room, offline):
    partner = restored.order("peer", contact, lambda row: row["peer"] == contact and row["trust"] == "verified")
    require(partner["number"] == safety, "same number after restarting partner")
    restored.order("expect", offline, lambda row: row["mark"] == "read" and row["copies"] == 1)
    restored.order("expect", "trail.txt", lambda row: row["found"] and row["copies"] == 1)
    restored.order("room", room, lambda row: row["peer"] == room and row["send"] and row["joined"])
    restored.order("expect", "badge.png", lambda row: row["found"] and row["copies"] == 1)
    require(True, "read state, membership and private and group file records preserved after restarting partner")


def run(phone, tablet, cert, port, stopped):
    baseline()
    first = start(tablet, "tablet", cert, server=False)
    marker(first, False)
    first.configure(port)
    first.authenticate(port)
    # 先单独完成原账号恢复，iPhone 启动期间不在另一台模拟器重复登录。
    sim("terminate", tablet, bundle)
    pad = reopen(first, port)
    checkup(cert, port, pad)
    previous = old.Client("phone", phone, cert)
    previous.configure(port)
    checkup(cert, port, pad)
    previous.login(port)
    checkup(cert, port, previous, pad)
    safety = verify(previous, pad)
    previous.message(pad, "周六去湖边走走？")
    pad.message(previous, "好啊，九点在北门见。")
    previous.wait(lambda row: row["roomView"] and row["writable"])
    room = team(previous, pad)
    checkup(cert, port, previous, pad)
    previous.shot("old-group")
    previous.order("peer", pad.id, lambda row: row["peer"] == pad.id and row["writable"] and row["roomView"])
    previous.shot("old-chat")
    previous.order("theme", "2")
    previous.order("peer", pad.id, lambda row: row["peer"] == pad.id and row["writable"])
    previous.shot("old-night")
    previous.order("home", until=lambda row: row["inboxView"] and not row["roomView"])
    previous.shot("old-inbox")
    written(previous.path.parents[1])
    previous.stop()
    checkup(cert, port, pad)
    pad.order("peer", previous.id, lambda row: row["peer"] == previous.id and row["trust"] == "verified")
    offline = "已经到北门啦。"
    pad.order("send", offline)
    pad.order("expect", offline, lambda row: row["found"] and row["copies"] == 1 and row["mark"] == "saved")
    require(True, "server accepted exactly one pending message before upgraded iPhone logged in")
    sim("install", phone, app)
    require(version(sim("get_app_container", phone, bundle, "app")) == version(app) != "17", "iPhone upgraded in place")
    current = Native("phone", phone, "phone-upgrade")
    marker(current, True)
    current.view("login")
    take(phone, "phone-new-login")
    checkup(cert, port, pad)
    pad.wait(lambda x: x["mark"] == "saved" and x["copies"] == 1)
    current.authenticate(port, previous.id)
    state = current.wait(lambda x: x["tls"] and x["certificate"] and x["friends"] == 1)
    require(state["theme"] == 2, "restored v17 dark theme from existing mobile preferences")
    pad.wait(lambda row: row["mark"] == "double")
    check(current, pad.id, safety, room)
    require(pad.wait(lambda x: x["mark"] == "double")["copies"] == 1,
            "offline message acknowledged after authenticated decryption, no early read")
    # 保留原来的 iPad 会话，确认已读确实对应 iPhone 的界面操作。
    checkup(cert, port, current, pad)
    exercise.test(current, ["Native/testUpgrade"], ["inbox", "direct", "restored-group"], "upgrade-phone")
    checkup(cert, port, current, pad)
    pad.order("peer", current.id, lambda row: row["peer"] == current.id and row["trust"] == "verified")
    pad.order("expect", offline, lambda row: row["mark"] == "read" and row["copies"] == 1)
    require(True, "iPhone saved to double to read only after native chat opened")
    current.order("peer", pad.id, lambda x: x["peer"] == pad.id and x["trust"] == "verified")
    current.message(pad, "新版已安装，聊天记录还在。")
    pad.message(current, "从 iPad 回一条消息 🌱")
    current.file(pad, "trail.txt", os.urandom(131073))
    image = Path("src/network/brand.png").read_bytes()
    pad.file(current, "lake.png", image)
    for client in [current, pad]:
        client.order("room", room, lambda row: row["peer"] == room and row["send"])
    current.message(pad, "新版 iPhone 已加入原有群聊。")
    pad.message(current, "iPad 收到，图片和文件也一起试一下。")
    current.file(pad, "badge.png", image)
    pad.file(current, "kit.bin", os.urandom(262145))
    require(True, "two native devices exchanged private and group texts, images and documents")
    current.order("audit", until=lambda x: x["tls"] and x["certificate"])
    pad.order("audit", until=lambda x: x["tls"] and x["certificate"])
    require(True, "both native processes still online with verified TLS after transfers")
    sim("shutdown", phone)
    stopped.add(phone)
    exercise.test(pad, ["Native/testPartner"], ["received", "group-received"], "upgrade-pad")
    # 单独测试整机冷启动，重启前后都独立检查宿主服务。
    checkup(cert, port, pad)
    sim("shutdown", tablet)
    boot(tablet)
    checkup(cert, port)
    restored = reopen(first, port, cold=True)
    checkup(cert, port, restored)
    retained(restored, current.id, safety, room, offline)
    require(True, "iPad cold boot and authenticated session restored")


if __name__ == "__main__":
    phones, tablets = devices()
    phone, tablet = phones[0]["udid"], tablets[0]["udid"]
    stopped = set()
    try:
        with tempfile.TemporaryDirectory() as temp:
            cert = inputs(Path(temp))
            with host(cert) as port:
                run(phone, tablet, cert, port, stopped)
    except Exception:
        for role, device in (("phone", phone), ("tablet", tablet)):
            if device in stopped:
                print("Already shut down", role, flush=True)
                continue
            try:
                old.diagnosis(role, device)
            except Exception as error:
                print("Diagnostic", role, type(error).__name__)
        raise
    finally:
        for device in (phone, tablet):
            if device in stopped:
                continue
            subprocess.run(["xcrun", "simctl", "shutdown", device], timeout=120, check=False)
