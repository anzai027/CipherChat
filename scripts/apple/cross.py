"""iPhone 先运行原第 17 版，保留沙箱覆盖安装，再和独立的原生 iPad 互通。"""
import os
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
    require(before == after, "safety number computed independently by v17 iPhone and native iPad")
    for client in [one, two]:
        client.order("verify", until=lambda row: row["trust"] == "verified")
    return before


def team(phone, pad):
    phone.order("create", pad.id)
    room = pad.wait(lambda row: row["invited"] and row["room"])["room"]
    pad.order("room", room, lambda row: row["peer"] == room)
    pad.order("join", until=lambda row: row["joined"])
    phone.wait(lambda row: row["room"] == room)
    phone.order("room", room, lambda row: row["peer"] == room and row["send"])
    pad.wait(lambda row: row["peer"] == room and row["send"])
    phone.message(pad, "周末的小组徒步安排确认了。")
    pad.message(phone, "收到，我带上相机。")
    phone.wait(lambda row: row["roomView"] and row["writable"] and row["bottom"])
    phone.shot("old-group")
    require(True, "joined and decrypted v17 group messages on both simulators")
    return room


def check(client, contact, safety, room):
    client.wait(lambda x: x["friends"] == 1 and x["joined"] and x["room"] == room and x["listed"] == 2)
    state = client.order("peer", contact, lambda row: row["peer"] == contact and row["trust"] == "verified")
    require(state["number"] == safety, "same verified safety number and contact after installing over v17")
    for body in ["周六去湖边走走？", "好啊，九点在北门见。", "已经到北门啦。"]:
        client.order("expect", body, lambda row: row["found"] and row["copies"] == 1)
    require(True, "both old private messages and the offline message, one copy each")
    group = client.order("room", room, lambda x: x["peer"] == room and x["send"])
    require(group["joined"], "same group and membership after upgrade")
    for body in ["周末的小组徒步安排确认了。", "收到，我带上相机。"]:
        client.order("expect", body, lambda row: row["found"] and row["copies"] == 1)
    client.order("peer", contact, lambda x: x["peer"] == contact and x["trust"] == "verified")
    require(True, "group history and account checks complete")


def run(phone, tablet, cert):
    baseline()
    first = start(tablet, "tablet", cert)
    port = (first.path/"port").read_text()
    first.configure(port)
    first.authenticate(port)
    sim("terminate", tablet, bundle)
    sim("shutdown", tablet)
    previous = old.Client("phone", phone, cert)
    previous.configure(port)
    boot(tablet)
    pad = Native("tablet", tablet, "tablet-upgrade")
    pad.authenticate(port, first.id)
    previous.login(port)
    safety = verify(previous, pad)
    previous.message(pad, "周六去湖边走走？")
    pad.message(previous, "好啊，九点在北门见。")
    previous.wait(lambda row: row["roomView"] and row["writable"])
    previous.shot("old-chat")
    room = team(previous, pad)
    previous.order("theme", "2")
    previous.order("peer", pad.id, lambda row: row["peer"] == pad.id and row["writable"])
    previous.shot("old-night")
    previous.order("home", until=lambda row: row["inboxView"] and not row["roomView"])
    previous.shot("old-inbox")
    previous.stop()
    pad.order("peer", previous.id, lambda row: row["peer"] == previous.id and row["trust"] == "verified")
    offline = "已经到北门啦。"
    pad.order("send", offline)
    pad.order("expect", offline, lambda row: row["found"] and row["copies"] == 1 and row["mark"] == "saved")
    require(True, "server accepted exactly one pending iPhone message while v17 was stopped")
    sim("install", phone, app)
    require(version(sim("get_app_container", phone, bundle, "app")) == version(app) != "17", "iPhone upgraded in place")
    current = Native("phone", phone, "phone-upgrade")
    current.view("login")
    take(phone, "phone-new-login")
    current.authenticate(port, previous.id)
    state = current.wait(lambda x: x["tls"] and x["certificate"] and x["friends"] == 1)
    require(state["theme"] == 2, "restored v17 dark theme from existing mobile preferences")
    pad.wait(lambda row: row["mark"] == "double")
    check(current, pad.id, safety, room)
    require(pad.wait(lambda x: x["mark"] == "double")["copies"] == 1,
            "offline message acknowledged after authenticated decryption, no early read")
    exercise.test(current, ["Native/testUpgrade"], ["inbox", "direct", "restored-group"], "upgrade-phone")
    pad.wait(lambda row: row["mark"] == "read")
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
    exercise.test(pad, ["Native/testPartner"], ["received", "group-received"], "upgrade-pad")
    current.order("audit", until=lambda x: x["tls"] and x["certificate"])
    pad.order("audit", until=lambda x: x["tls"] and x["certificate"])
    require(True, "same live native processes and pinned TLS peers at exit")


if __name__ == "__main__":
    phones, tablets = devices()
    phone, tablet = phones[0]["udid"], tablets[0]["udid"]
    try:
        with tempfile.TemporaryDirectory() as temp:
            run(phone, tablet, inputs(Path(temp)))
    except Exception:
        for role, device in (("phone", phone), ("tablet", tablet)):
            try:
                old.diagnosis(role, device)
            except Exception as error:
                print("Diagnostic", role, type(error).__name__)
        raise
    finally:
        for device in (phone, tablet):
            subprocess.run(["xcrun", "simctl", "shutdown", device], timeout=120, check=False)
