"""在独立 iPad 模拟器中生成真实加密历史，冷启动后测量切换、分页和滚动。"""
import json
import shutil
import statistics
import sys
import tempfile
import time
from pathlib import Path

from studio import Native, bundle, start, connect, run, inputs, exercise, devices, sim, evidence, require, ready


def collect(path, name):
    if not path.is_file():
        return
    target = evidence/(name+".jsonl")
    shutil.copyfile(path, target)
    for line in target.read_bytes().splitlines():
        try:
            row = json.loads(line)
        except (ValueError, UnicodeError):
            print("Incomplete trace in", name, flush=True)
            continue
        if row.get("event") == "shortcut":
            flags = ("command", "modifier", "menu", "newline", "submit")
            print("Shortcut", name, {k: row[k] for k in flags if row.get(k) in (0, 1)}, flush=True)


def inspect(path):
    rows = [json.loads(line) for line in path.read_text().splitlines()]
    layouts = [r["ms"] for r in rows if r["event"] == "layout"]
    drags = [r for r in rows if r["event"] == "drag"]
    pages = [r for r in rows if r["event"] == "prepend"]
    inserts = [r for r in rows if r["event"] == "arrival"]
    for kind, events in [("page", pages), ("arrival", inserts)]:
        require(len(events) > 0 and all(r["offset"] <= 1 and r["visible"] == 1 for r in events),
                kind+" kept the same anchor visible within 1 point")
        print(kind, len(events), "maximum anchor shift in points", max(r["offset"] for r in events))
    require(any(r["rows"] >= 120 for r in pages), "at least two real history pages")
    require(len(layouts) >= 12, "twelve UI requests reached a visible layout")
    print("Layout timing in ms, from selection to first nonempty visible layout, n/median/max",
          len(layouts), round(statistics.median(layouts), 3), round(max(layouts), 3))
    events = [r for r in rows if r["event"] == "layout"]
    require(all(r["recorded"] == 1 and min(r["model"], r["visible"]) >= 0 for r in events),
            "tracked model and visible UI phase independently")
    print("Phase medians, model / visible after model in ms",
          *(round(statistics.median(r[k] for r in events), 3) for k in ("model", "visible")))
    phases = ("model", "view", "prepare", "snapshot", "present")
    require(all(min(r[k] for k in phases) >= 0 and abs(sum(r[k] for k in phases) - r["ms"]) < 0.01
                and r["created"] >= 0 and r["updates"] > 0 for r in events),
            "all phases from selection to visible cells cover each switch")
    for phase in phases:
        spans = [r[phase] for r in events]
        print("Switch phase median/max ms", phase, round(statistics.median(spans), 3), round(max(spans), 3))
    parts = ("encode", "worker", "select", "publish", "decode", "main", "apply")
    require(all(all(k in r and r[k] >= 0 for k in parts) and
                abs(sum(r[k] for k in parts) - r["model"]) < 0.01 for r in events),
            "all switch clocks span the full model duration")
    for name in parts:
        spans = [r[name] for r in events]
        print("Bridge phase median/max ms", name, round(statistics.median(spans), 3), round(max(spans), 3))
    require(events[0]["reused"] == 0 and all(row["reused"] == 1 for row in events[1:]),
            "one UIKit stream served all twelve iPad selections")
    for key in ("geometry", "cells"):
        spans = [r[key] for r in events]
        require(min(spans) >= 0 and max(spans) > 0, key+" timed on the main thread")
        print("Measured within UI processing, median/max ms", key, round(statistics.median(spans), 3), round(max(spans), 3))
    print("New cells by switch", [int(row["created"]) for row in events])
    print("Bubble allocations / configurations", *(sum(r[k] for r in events) for k in ("created", "updates")))
    print("Layout cache hits / misses", *(sum(r[k] for r in events) for k in ("hits", "misses")))
    require(any(r["rows"] >= 60 and r["hits"] > 0 for r in events), "cached geometry served repeated chat")
    require(drags and sum(r["samples"] for r in drags) > 0, "scroll gestures recorded")
    print("Simulator CADisplayLink: drag count, intervals, over 1.5x target, worst ms",
          len(drags), sum(r["samples"] for r in drags), sum(r["late"] for r in drags),
          round(max(r["max"] for r in drags), 3))
    print("Consecutive callback gaps over 1.5x target / worst ms",
          sum(r["slowCallbacks"] for r in drags), round(max(r["longestCallback"] for r in drags), 3))


def measure(device, cert):
    pad = start(device, "tablet", cert)
    port = (pad.path/"port").read_text()
    pad.configure(port)
    pad.authenticate(port)
    contacts = {}
    for n, (name, text) in enumerate([("leaf/叶青", "下午在图书馆碰面吧"),
                                      ("sable/Alex", "See you on Saturday!"),
                                      ("robin/江野", "")], 1):
        contacts[name] = connect(pad, name, n)
        if text:
            pad.order("peer.send", text)
            pad.order("expect", text, lambda x: x["found"] and x["otherFound"] and x["copies"] == 1)
    robin = contacts["robin/江野"]
    pad.order("pin", robin)
    pad.order("reading", "on", lambda r: r["reading"])
    # 每条都由独立的协议客户端发送，收件端和发送端确认后再发下一条。
    clock = time.monotonic()
    captions = ["今天出发的时候天刚亮。", "湖边的风真舒服 🌳", "Coffee by the lake ☕️",
                "木桥左转就是下一段步道。\n沿着河岸走到小屋，我们可以在那里歇一会儿。",
                "到了给我发条消息吧。", "看，刚才飞过去一群白鹭！"]
    for n in range(1, 301):
        text = f"湖畔 {n:03d}  " + captions[n % len(captions)]
        pad.order("peer.send", text, lambda x: x["copies"] == 1 and x["otherFound"] and x["count"] == n
                  and x["otherMark"] == "read")
        if n % 50 == 0:
            print("PASS confirmed messages", n, "setup seconds", round(time.monotonic() - clock, 2), flush=True)
    pad.order("reading", "off")
    sim("terminate", device, bundle)
    restored = Native("tablet", device, "tablet-speed-upgrade")
    restored.authenticate(port, pad.id)
    restored.wait(lambda r: r["listed"] == 3 and r["friends"] == 3)
    restored.order("companion", "robin/江野", lambda x: x.get("partner") == robin and x.get("other") == "online")
    restored.order("peer.select", restored.id, lambda x: x["otherTrust"] == "verified")
    metrics = restored.path/"metrics.jsonl"
    try:
        exercise.test(restored, ["TranscriptTests", "Native/testSwitching"], ["long", "switched"], "switch")
        row = restored.wait(lambda x: x["peer"] == robin and x["reading"] and x["more"])
        require(row["count"] == 60, "cold start loaded the latest 60 message page")
        restored.order("onpage", "新的地图已经寄出，明天见。", lambda r: r["armed"])
        exercise.test(restored, ["Native/testPagination"], ["anchored", "paged", "rotated", "latest"], "page")
        restored.wait(lambda r: r["otherMark"] == "read" and r["copies"] == 1 and r["reading"] and r["held"])
        require(True, "decrypted while reading history, marked read only after returning to the bottom")
        exercise.test(restored, ["Native/testScrolling"], ["measured"], "scroll")
        ready(metrics, lambda value: '"drag"' in value, "display link output")
        inspect(metrics)
        exercise.test(restored, ["Native/testEarlierSearch"], ["empty", "early", "located", "recent"], "archive")
        restored.wait(lambda r: r["peer"] == robin and r["reading"] and r["copies"] == 1 and r["found"])
        require(True, "second search page found message 125 and returned to the latest arrival")
        restored.order("peer.reading", "on")
        exercise.test(restored, ["Native/testKeys"], ["composed", "sent", "new", "find"], "keys")
        restored.order("peer.expect", "Map 425", lambda r: r["otherFound"] and r["copies"] == 1 and r["mark"] == "read")
        require(True, "keyboard command posted exactly once, independent peer read it")
    finally:
        collect(metrics, "timing")


def controls(device, cert):
    # 每个输入设备用例都重新打开同一份真实历史，避免前一页的键盘或菜单挡住后一项。
    pad = start(device, "tablet", cert, album="controls")
    port = (pad.path/"port").read_text()
    pad.configure(port)
    pad.authenticate(port)
    for count, (user, text) in enumerate([("leaf/叶青", "下午在图书馆碰面吧"),
                                          ("robin/江野", "新的地图已经寄出，明天见。")], 1):
        robin = connect(pad, user, count)
        pad.order("peer.send", text)
        pad.order("expect", text, lambda x: x["found"] and x["otherFound"] and x["copies"] == 1)
    pad.wait(lambda r: r["listed"] == 2 and r["friends"] == 2)
    tests = [("pointer", "Pointer", ["hover", "opened", "menu", "closed"]),
             ("standard", "StandardKey", ["before", "after"]),
             ("escape", "EscapeKey", ["multiline", "hidden"]),
             ("add", "NewContactKey", ["new"]),
             ("find", "SearchKey", ["filtered"]),
             ("focused", "FocusedKeys", ["composed", "sent", "new", "find"])]
    errors = []
    sim("terminate", device, bundle)
    for name, case, screens in tests:
        current = Native("tablet", device, "tablet-controls-upgrade")
        current.authenticate(port, pad.id)
        current.wait(lambda r: r["listed"] == 2 and r["friends"] == 2)
        cases = ["Native/test"+case]
        if name == "focused":
            current.order("companion", "robin/江野", lambda r: r.get("partner") == robin and r.get("other") == "online")
            current.order("peer.select", current.id, lambda r: r["otherTrust"] == "verified")
            current.order("peer.reading", "on")
            cases = ["TranscriptTests/testMarkedText", "TranscriptTests/testConfirmedMessage",
                     "TranscriptTests/testConversationBoundary"] + cases
        try:
            exercise.test(current, cases, screens, name)
            if name == "focused":
                current.order("peer.expect", "Map 425", lambda r: r["otherFound"] and r["copies"] == 1 and r["mark"] == "read")
                require(True, "one keyboard message seen and read by the authenticated peer")
        except RuntimeError as error:
            errors.append(name)
            print("FAILED", name, str(error)[:160], flush=True)
        finally:
            metrics = current.path/"metrics.jsonl"
            collect(metrics, "controls")
            sim("terminate", device, bundle)
    if errors:
        raise RuntimeError("iPad input checks failed: "+", ".join(errors))


if __name__ == "__main__":
    _, tablets = devices()
    with tempfile.TemporaryDirectory() as folder:
        if sys.argv[1:] not in ([], ["controls"]):
            raise ValueError("expected no argument or controls")
        index = 1 if sys.argv[1:] else 0
        require(len(tablets) > index and (not index or tablets[index]["udid"] != tablets[0]["udid"]),
                "independent iPad for input and scrolling")
        print("Selected", tablets[index]["name"], flush=True)
        run(tablets[index]["udid"], "tablet", controls if index else measure, inputs(Path(folder)))
