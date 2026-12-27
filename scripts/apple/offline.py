"""在独立的 iPhone 模拟器上核对断网、补收、原生阅读和进程重启。"""
from pathlib import Path
import tempfile

from studio import Native, start, inputs, pair, group, take, devices, sim, bundle, exercise, ready, require, run


def once(phone, body, mark=None):
    row = phone.order("expect", body, lambda r: r["found"] and (mark is None or r["otherMark"] == mark))
    require(row["copies"] == 1, "one local copy, sender state " + (mark or "checked after restart"))


def disconnect(phone, capture, leave=None):
    friend = pair(phone)
    number = phone.wait(lambda r: r["trust"] == "verified" and r["number"])["number"]
    room = group(phone, friend)
    if leave:
        # iPhone 创建群组后会自动进入群聊，先从当前页面真正返回列表。
        phone.wait(lambda r: r["peer"] == room and r["reading"])
        leave()
        phone.wait(lambda r: not r["reading"] and r["listed"] == 2)
    phone.order("peer", friend, lambda r: r["peer"] == friend and r["trust"] == "verified")
    phone.order("peer.select", phone.id, lambda r: r["otherNumber"] == number and r["otherTrust"] == "verified")
    phone.wait(lambda r: r["listed"] == 2 and not r["reading"])
    direct = "回程的车票已经订好了。"
    shared = "集合地点改到西门。"

    # 只注入系统网络状态，后续仍由真实连接、服务器和两套会话处理。
    phone.order("path", "lost", lambda r: r["state"] == "connecting" and r["other"] == "online")
    pending = phone.order("peer.send", direct, lambda r: r["otherMark"] == "saved")
    require(pending["state"] == "connecting" and not pending["found"] and not pending["reading"],
            "private message accepted while the receiving client was disconnected")
    phone.order("peer.room", room, lambda r: r["otherRoom"] == room and r["otherReady"])
    pending = phone.order("peer.send", shared, lambda r: r["otherMark"] == "saved")
    require(pending["state"] == "connecting" and not pending["reading"],
            "group message accepted while the receiving client was disconnected")
    capture()

    phone.order("path", "ready", lambda r: r["state"] == "online" and r["id"] == phone.id and
                r["friends"] == 1 and r["room"] == room and r["joined"])
    phone.order("audit", until=lambda r: r["tls"] and r["certificate"])
    phone.order("room", room, lambda r: r["peer"] == room and r["send"] and not r["reading"])
    once(phone, shared, "double")
    phone.order("peer.select", phone.id, lambda r: r["otherNumber"] == number and r["otherTrust"] == "verified")
    phone.order("peer", friend, lambda r: r["peer"] == friend and r["number"] == number and
                r["trust"] == "verified" and not r["reading"])
    once(phone, direct, "double")
    require(True, "TLS restored with the original identity, no read before opening either conversation")

    return friend, number, room, direct, shared


def receipts(phone, plan, show):
    friend, _, room, _, shared = plan
    show(False)
    phone.wait(lambda r: r["peer"] == friend and r["reading"] and r["otherMark"] == "read" and r["copies"] == 1)
    phone.order("peer.room", room, lambda r: r["otherReady"])
    phone.order("peer.expect", shared, lambda r: r["otherMark"] == "double")
    require(True, "opening a direct chat read that message only")
    show(True)
    phone.wait(lambda r: r["peer"] == room and r["reading"] and r["otherMark"] == "read" and r["copies"] == 1)
    require(True, "opening the group produced its read receipt")


def confirm(restored, plan):
    friend, number, room, direct, shared = plan
    restored.wait(lambda r: r["listed"] == 2 and r["friends"] == 1 and r["room"] == room and r["joined"])
    restored.order("peer", friend, lambda r: r["peer"] == friend and r["number"] == number and r["trust"] == "verified")
    once(restored, direct)
    restored.order("room", room, lambda r: r["peer"] == room and r["send"])
    once(restored, shared)
    require(True, "after cold restart the same two histories contain exactly one copy each")


def offline(device, cert):
    phone = start(device, "phone", cert, album="resume")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    def leave():
        exercise.test(phone, ["Native/testLeaveCreatedGroup"], ["created", "inbox"], "departure")

    plan = disconnect(phone, lambda: take(device, "resume-waiting"), leave)

    def show(room):
        if room:
            exercise.test(phone, ["Native/testRecoveredGroup"], ["group"], "return-room")
        else:
            exercise.test(phone, ["Native/testRecoveredChat"], ["unread", "private"], "return")

    receipts(phone, plan, show)
    sim("terminate", device, bundle)
    restored = Native("phone", device, "phone-resume-upgrade")
    restored.authenticate(port, phone.id)
    confirm(restored, plan)
    flag = restored.path/"contrast"
    require(not flag.exists(), "no previous accessibility marker")
    exercise.test(restored, ["Native/testSystemContrast"], ["enabled", "marks"], "contrast")
    ready(flag, lambda value: value == "visible", "real high contrast and text alongside blue receipts")
    sim("terminate", device, bundle)


if __name__ == "__main__":
    phones, _ = devices()
    require(len(phones) >= 3 and phones[1]["udid"] not in (phones[0]["udid"], phones[-1]["udid"]),
            "independent container for network interruption")
    print("iPhone reconnect on", phones[1]["name"], flush=True)
    with tempfile.TemporaryDirectory() as folder:
        run(phones[1]["udid"], "phone", offline, inputs(Path(folder)))
