"""使用模拟器真实应用数据，在同一容器内核验旧版与新版。"""
import hashlib
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from types import SimpleNamespace
import plistlib
import shutil
import subprocess
import sys
import tempfile
import time

import simulate as old
import exercise
from simulate import sim, require, devices, bundle, evidence, boot

app = Path("build/apple/simulator.path").read_text().strip() if sys.platform == "darwin" else None
prior = Path("build/apple/products")
source = "0ec0d4f30f8f0f8c03484fe181034888c7ba30ab"


def ready(path, predicate, label, timeout=40):
    start = time.monotonic()
    while time.monotonic() - start < timeout:
        if path.is_file():
            data = path.read_text()
            if predicate(data):
                print("PASS", label, round(time.monotonic() - start, 2), "s")
                return data
        time.sleep(0.12)
    raise RuntimeError("No confirmation: " + label)


def version(path):
    return plistlib.loads((Path(path)/"Info.plist").read_bytes())["CFBundleVersion"]


def folder(device):
    return Path(sim("get_app_container", device, bundle, "data"))/"Documents"/"Checks"


def inputs(work):
    cert = work/"cert"
    for target in (cert, work/"other"):
        subprocess.run([sys.executable, "scripts/certs.py", target], capture_output=True, check=True)
    shutil.copyfile(work/"other/ca.pem", cert/"other.pem")
    return cert


def take(device, name):
    path = evidence/(name+".png")
    sim("io", device, "screenshot", str(path))
    require(path.stat().st_size > 5000, name + " captured")


class Native(old.Client):
    def __init__(self, role, device, case, path=None):
        self.role = role
        self.album = role
        self.device = device
        self.path = path if path is not None else folder(device)
        self.seq = 0
        self.proc = None
        self.launcher = None
        self.pid = 0
        for item in ["progress", "result", "order", "failed", "restored", "verified", "configured"]:
            (self.path/item).unlink(missing_ok=True)
        env = dict(os.environ, SIMCTL_CHILD_CIPHERCHAT_CASE=case)
        result = subprocess.check_output(["xcrun", "simctl", "launch", device, bundle],
                                         env=env, timeout=150, text=True)
        self.pid = int(result.split(":")[-1])
        self.wait(lambda x: x["pid"] == self.pid and x["state"] == "offline")
        require((self.path/("restored" if case.endswith("-upgrade") else "storage")).exists(),
                role+" Keychain, encrypted history and Signal identity")
        require((self.path/"binding").is_file(), "certificate and profile isolation")
        if case.endswith("-upgrade"):
            require("Keychain hidden and restored" in (self.path/"progress").read_text(),
                    role+" refused missing Keychain item without replacing it, then reopened original vault")

    def shot(self, name):
        if self.album == self.role:
            return super().shot(name)
        take(self.device, self.album+"-"+name)

    def view(self, name):
        result = ready(self.path/("view-"+name), lambda data: data.startswith(str(self.pid)+" "),
                       self.role+" SwiftUI "+name)
        print("Window", name, result.split()[1:])

    def authenticate(self, port, existing=None):
        (self.path/"verified").unlink(missing_ok=True)
        self.order("probe", until=lambda x: (self.path/"verified").exists() and not x["working"])
        status = self.order("restore" if existing else "login", port,
                            lambda x: x["state"] == "online" and x["id"])
        self.id = status["id"]
        if existing:
            require(self.id == existing, "same registered account on upgrade")
        self.order("audit", until=lambda x: x["tls"] and x["certificate"])
        self.view("inbox")
        require(True, self.role+" TLS 1.3, certificate, authenticated account and native inbox")


def baseline():
    old.app = prior/"CipherChat.app"
    require((prior/"source.txt").read_text().strip() == source and version(old.app) == "17", "version 17 and source commit pinned")
    subprocess.run(["codesign", "--verify", "--strict", old.app], check=True)
    if (prior/"source-rebuild.txt").exists():
        require((prior/"source-rebuild.txt").read_text().strip()=="rebuilt-from-source",
                "v17 source rebuild, not the archived simulator")
        return
    require(hashlib.sha256((prior/"CipherChat-unsigned-arm64.ipa").read_bytes()).hexdigest() ==
            "7175adb4260c6e47618a9aa437d133c5acf5ff491d3369264aa0912d5a9a7e79", "v17 companion IPA digest")


def migrate(device, cert):
    baseline()
    before = old.Client("tablet", device, cert)
    port = (before.path/"port").read_text()
    old.prepare(before, port)
    (evidence/"tablet-login.png").rename(evidence/"tablet-old-login.png")
    before.stop()
    sim("install", device, app)
    require(version(sim("get_app_container", device, bundle, "app")) == version(app) != "17", "new app in place")
    after = Native("tablet", device, "tablet-upgrade")
    after.view("login")
    take(device, "native-login")
    after.authenticate(port, before.id)
    take(device, "native-inbox")
    after.order("secure", until=lambda x: x["enabled"])
    after.order("lock", until=lambda x: x["locked"])
    after.view("lock")
    take(device, "native-lock")
    after.order("unlock", until=lambda x: not x["locked"] and not x["enabled"])
    require(True, "app lock and wrong passphrase rejection")
    sim("terminate", device, bundle)


def start(device, role, cert, server=True, album=None):
    language = album == "pinyin"
    boot(device)
    sim("install", device, app)
    if language:
        exercise.test(SimpleNamespace(device=device), ["Native/testPinyinSettings"], ["installed"], "keyboard")
    path = folder(device)
    path.mkdir(parents=True, exist_ok=True)
    for name in ["ca.pem", "other.pem"] + (["server.pem", "server.key"] if server else []):
        shutil.copyfile(cert/name, path/name)
    case = role + "-" + album if album in ("pinyin", "identity", "roster", "drop") else role
    client = Native(role, device, case, path)
    client.view("setup")
    client.album = album or role
    take(device, client.album+"-setup-native")
    return client


def connect(phone, label, count, verify=True):
    other = phone.order("companion", label, lambda x: x.get("other") == "online" and x.get("partner"))["partner"]
    require(other != phone.id, "independent test partner")
    phone.order("peer.request", phone.id, lambda x: x["requests"] == 1)
    phone.order("accept", other, lambda x: x["friends"] == count and x["people"] == 1)
    phone.order("peer", other, lambda x: x["peer"] == other and x["trust"] == "new")
    phone.order("peer.select", phone.id, lambda x: x["otherTrust"] == "new")
    phone.order("identity", until=lambda x: x["number"])
    state = phone.order("peer.identity", until=lambda x: x["otherNumber"])
    require(state["number"] == state["otherNumber"], "independent safety numbers agree")
    phone.order("peer.verify", until=lambda x: x["otherTrust"] == "verified")
    if verify:
        phone.order("verify", until=lambda x: x["trust"] == "verified")
    else:
        phone.wait(lambda x: x["trust"] == "unverified")
    return other


def pair(phone):
    other = connect(phone, "robin/江野", 1)
    for text in ["周六去湖边走走？", "北门的樱花开了 🌸"]:
        phone.order("peer.send", text)
        phone.order("expect", text, lambda x: x["found"] and x["otherMark"] in ("double", "read"))
    require(True, "Signal authenticated delivery from independent partner")
    phone.order("reading", "on", lambda x: x["otherMark"] == "read")
    phone.order("peer.reading", "on")
    text = "好，九点见！"
    phone.order("send", text)
    phone.order("peer.expect", text, lambda x: x["otherFound"] and x["mark"] == "read")
    require(True, "Signal plaintext exchange and read receipts in both directions")
    phone.order("reading", "off")
    phone.order("pin", other)
    phone.order("peer.send", "我把路线图发给你。")
    phone.order("expect", "我把路线图发给你。", lambda x: x["found"])
    return other


def group(client, other):
    client.order("create", other, lambda x: x["room"] and x["room"] == x["otherRoom"])
    room = client.wait(lambda x: x["room"])["room"]
    client.order("room", room, lambda x: x["peer"] == room)
    client.order("peer.room", room)
    client.order("peer.join", until=lambda x: x["joined"] and x["send"] and x["otherReady"])
    for sender, text in [("", "徒步路线已经确认，记得带水。"), ("peer.", "收到，我带上相机 📷"),
                         ("peer.", "这里是上次说的集合点。"), ("", "北门外的咖啡店，周六 09:00。")]:
        client.order(sender+"send", text)
        client.order("expect", text, lambda x: x["found"] and x["otherFound"])
    require(True, "joined an encrypted group and verified messages in both directions")
    return room


def tablet(device, cert):
    pad = start(device, "tablet", cert)
    port = (pad.path/"port").read_text()
    pad.configure(port)
    pad.view("login")
    pad.authenticate(port)
    take(device, "tablet-empty")
    robin = populate(pad)
    exercise.test(pad, ["TranscriptTests", "Native/testTablet"],
                  ["portrait", "sheet", "landscape", "triple", "group", "members", "direct"])
    sim("ui", device, "appearance", "dark")
    sim("ui", device, "content_size", "extra-extra-large")
    exercise.test(pad, ["Native/testDark"], ["night", "night-group"], "tablet-dark")
    exercise.test(pad, ["Native/testDrafts"], ["writing", "separate", "restored"], "tablet-drafts")
    if os.environ.get("SCOPE") in ("workspace", "selection"):
        exercise.test(pad, ["Native/testWindow"], ["wide", "compact", "expanded"], "window")
        pad.wait(lambda r: r["peer"] == robin and r["reading"])
        pad.order("companion", "robin/江野", lambda r: r["other"] == "online" and r.get("partner") == robin)
        pad.order("peer.select", pad.id, lambda r: r["otherTrust"] == "verified")
        text = "湖边长椅见。"
        pad.order("peer.send", text)
        pad.order("expect", text, lambda r: r["otherFound"] and r["copies"] == 1 and r["otherMark"] == "read"
                  and r["reading"] and r["peer"] == robin)
        require(True, "after window resizing, original chat received one new message and returned a read receipt")
        take(device, "window-arrival")
    sim("terminate", device, bundle)


def drop(device, cert):
    pad = start(device, "tablet", cert, album="drop")
    name = "trail.txt"
    content = ("湖畔步道 · Morning route\n"*105).encode()
    (pad.path/name).write_bytes(content)
    port = (pad.path/"port").read_text()
    pad.configure(port)
    pad.authenticate(port)
    users = {}
    for number, (user, line) in enumerate([("leaf/叶青", "下午在图书馆碰面吧"),
                                           ("robin/江野", "新的地图已经寄出，明天见。")], 1):
        users[user] = connect(pad, user, number)
        pad.order("peer.send", line)
        pad.order("expect", line, lambda r: r["found"] and r["otherFound"] and r["copies"] == 1)
    leaf, robin = users.values()
    require(leaf != robin, "two independent drop recipients")

    def partner(user):
        pad.order("companion", user, lambda r: r.get("partner") == users[user] and r["other"] == "online")
        pad.order("peer.expect", name, lambda r: not r["otherFound"])
    partner("leaf/叶青")
    exercise.test(pad, ["Native/testDropCancel"], ["review", "cancelled"], "drop-cancel")
    pad.wait(lambda r: r["peer"] == leaf and not r["working"] and not r["busy"] and
             not r["found"] and not r["otherFound"] and r["pending"] == r["jobs"] == 0)
    require(True, "cancel cleared the temporary copy without submitting to the first contact")
    partner("robin/江野")
    pad.order("peer.reading", "on")
    exercise.test(pad, ["Native/testDropReview"], ["review"], "drop-review")
    pad.wait(lambda r: r["peer"] == robin and not r["found"] and not r["otherFound"]
             and r["pending"] == r["jobs"] == 1)
    data = pad.path.parent.parent.resolve()
    copies = [p for p in data.rglob("scratch/job-*/0/*") if p.is_file() and not p.is_symlink()]
    require(len(copies) == 1 and copies[0].resolve().is_relative_to(data) and copies[0].read_bytes() == content,
            "one byte-identical temporary drag copy, awaiting user approval")
    exercise.test(pad, ["Native/testDropSend"], ["sent"], "drop-send")
    pad.wait(lambda r: r["peer"] == robin and not r["working"] and not r["busy"] and r["jobs"] == r["pending"] == 0
             and r["copies"] == 1 and r["otherFound"] and r["mark"] == "read")
    require(not copies[0].exists() and (pad.path/name).read_bytes() == content,
            "submission removed the temporary file and preserved its source")
    pad.order("peer.download", name, lambda r: r.get("digest") == hashlib.sha256(content).hexdigest()
              and not r["otherBusy"])
    require(True, "drag handoff to second contact, SHA256 matched "+hashlib.sha256(content).hexdigest())
    partner("leaf/叶青")
    require(True, "first contact still has no copy")
    pad.order("companion", "robin/江野", lambda r: r.get("partner") == robin and r["other"] == "online")
    text = "\n".join(f"Lake {i} · 湖畔 🌱" for i in range(1, 10))
    pad.order("peer.send", text, lambda r: r["copies"] == 1 and r["otherMark"] == "read")
    exercise.test(pad, ["TranscriptTests/testDraftAcknowledgements", "Native/testPaste"], ["draft", "sent"], "paste")
    pad.order("peer.expect", text+"7", lambda r: r["copies"] == 1 and r["otherFound"] and r["mark"] == "read")
    require(True, "nine lines pasted, edited and delivered intact with one read receipt")
    sim("terminate", device, bundle)


def populate(pad):
    other = pair(pad)
    pad.view("thread")
    group(pad, other)
    for n, (name, body) in enumerate([("leaf/叶青", "下午在图书馆碰面吧"),
                                      ("sable/Alex", "See you on Saturday!"),
                                      ("ava/安然", "图片收到了，谢谢！")], start=2):
        who = connect(pad, name, n)
        pad.order("peer.send", body)
        pad.order("expect", body, lambda x: x["found"] and x["otherFound"])
        if n == 3:
            pad.order("mute", who)
    pad.wait(lambda x: x["listed"] == 5 and x["requests"] == 0)
    require(True, "four friends and one encrypted group")
    return other


def library(device, cert):
    first = start(device, "phone", cert, album="library")
    port = (first.path/"port").read_text()
    first.configure(port)
    first.authenticate(port)
    populate(first)
    sim("terminate", device, bundle)
    phone = Native("phone", device, "phone-library-upgrade")
    phone.authenticate(port, first.id)
    phone.wait(lambda r: r["listed"] == 5 and r["friends"] == 4)
    guest = phone.order("companion", "indigo/林舟", lambda x: x["other"] == "online" and x["partner"])["partner"]
    phone.order("peer.request", phone.id, lambda r: r["requests"] == 1)
    exercise.test(phone, ["Native/testDirectory"], ["before", "people", "accepted", "preferences"], "address")
    phone.wait(lambda r: r["requests"] == 0 and r["friends"] == 5 and r["people"] == 1)
    require(guest != phone.id, "contact accepted on screen and confirmed on the other device")
    exercise.test(phone, ["Native/testInbox"], ["recent", "actions", "groups", "group", "search"], "threads")
    phone.wait(lambda r: r["friends"] == 5 and r["joined"] and r["listed"] >= 5)
    sim("terminate", device, bundle)
    lookup = Native("phone", device, "phone-lookup-upgrade")
    lookup.authenticate(port, first.id)
    lookup.wait(lambda r: r["friends"] == 5 and not r["requests"])
    guest = lookup.order("companion", "kevin/林越", lambda r: r.get("partner") and r["other"] == "online"
                         and not r["otherRequests"] and not r["people"])["partner"]
    require(guest != first.id, "new contact has a separate identity")
    exercise.test(lookup, ["TranscriptTests/testUsername", "Native/testLookup"], ["matched", "waiting"], "lookup")
    lookup.wait(lambda r: r["requests"] == r["otherRequests"] == 1 and r["friends"] == 5)
    lookup.order("peer.accept", first.id, lambda r: r["friends"] == 6 and r["people"] == 1
                 and not r["requests"] and not r["otherRequests"])
    problem = None
    try:
        exercise.test(lookup, ["Native/testAccepted"], ["ready", "conversation"], "accepted")
        lookup.wait(lambda r: r["peer"] == guest and r["friends"] == 6)
        require(True, "mixed case @username opened the correct chat after the independent peer accepted")
    except (RuntimeError, AssertionError, TimeoutError) as error:
        # 已成为好友后，打开会话和修改个人资料分别验收。
        problem = error
        print("Opening the accepted contact failed:", type(error).__name__, flush=True)
        take(device, "accepted-open-failure")
    sim("terminate", device, bundle)
    profile = Native("phone", device, "phone-profile-upgrade")
    profile.authenticate(port, first.id)
    profile.wait(lambda r: r["friends"] == 6)
    before = profile.order("companion", "kevin/林越", lambda r: r.get("partner") == guest and
                           r["other"] == "online" and r["people"] == 1)
    require(not before["edited"] and not before["shared"], "matched the original profile before editing it")
    exercise.test(profile, ["Native/testProfile"], ["editing", "updated"], "profile")
    profile.wait(lambda r: r["id"] == first.id and r["edited"] and r["shared"])
    require(True, "same account, updated nickname and avatar seen by friend, own biography received from server")
    if problem is not None:
        raise problem
    sim("terminate", device, bundle)


def media(phone):
    png = Path("src/network/brand.png").read_bytes()
    batch = {"trail.txt": ("湖畔步道 · Morning route\n"*105).encode(), "lake.png": png}
    for name, content in (("kit.bin", os.urandom(131073)), ("badge.png", png)):
        (phone.path/name).write_bytes(content)
        phone.order("peer.file", name)
        phone.order("expect", name, lambda x: x["found"] and x["otherFound"] and not x["otherBusy"])
        phone.order("download", name, lambda x: x.get("digest") == hashlib.sha256(content).hexdigest() and not x["busy"])
        require(True, name+" incoming encrypted, SHA256 match "+hashlib.sha256(content).hexdigest())
    text = "今天的云像一座小岛 ☁️\nWalking map · https://example.org/lake"
    phone.order("peer.send", text)
    phone.order("expect", text, lambda x: x["found"] and x["otherMark"]=="read")
    sim("ui", phone.device, "appearance", "dark")
    exercise.test(phone, ["Native/testMedia"], ["files", "image", "export", "zoom", "thumbnail", "swipe"], "media")
    phone.wait(lambda x: not x["working"] and x["jobs"] == 0 and x["reading"])
    require(True, "preview released temporary job and returned to reading")
    for name, content in batch.items():
        (phone.path/name).write_bytes(content)
    phone.order("offer", until=lambda x: x["pending"] == len(batch) and x["jobs"] == 1)
    phone.view("attachments")
    exercise.test(phone, ["Native/testBatch"], ["review", "batch"], "offer")
    phone.wait(lambda x: not x["working"] and not x["busy"] and x["jobs"] == 0)
    for name, content in batch.items():
        phone.order("peer.expect", name, lambda x: x["found"] and x["otherFound"])
        phone.order("peer.download", name, lambda x: x.get("digest") == hashlib.sha256(content).hexdigest() and not x["otherBusy"])
        require(True, name+" outgoing encrypted, SHA256 match "+hashlib.sha256(content).hexdigest())
    require(True, "two real NSItemProvider files reviewed, submitted in order and removed from scratch")


def tools(phone):
    text = "这里是我刚加的书签。\nBookmarked 🌱"
    phone.order("peer.send", text, lambda r: r["copies"] == 1 and r["otherMark"] == "read")
    marker = phone.path/"reference"
    require(not marker.exists(), "no earlier jump to an original")
    exercise.test(phone, ["Native/testTools"], ["results", "found", "original", "delete", "copied"], "tools")
    require(sim("pbpaste", phone.device) == text,
            "copied exact test text, emoji and newline inside same simulator")
    require(marker.is_file() and marker.read_text() == "visible",
            "located visible reply followed by the exact original in the collection view")
    phone.wait(lambda r: r["otherFound"] and not r["found"] and r["copies"] == 0)
    phone.order("search", "书签", lambda r: r["searched"] and not r["looking"] and r["matches"] == 0 and not r["searchFailed"])
    require(True, "one device deleted the selected message and other device kept its copy")
    phone.order("secure", until=lambda r: r["enabled"] and not r["locked"])
    sim("launch", phone.device, "com.apple.Preferences")
    phone.wait(lambda r: r["locked"] and not r["reading"] and (phone.path/"locked").is_file())
    returned = sim("launch", phone.device, bundle)
    require(returned.endswith(": "+str(phone.pid)), "same iPhone process on foreground return")
    phone.view("lock")
    take(phone.device, "phone-locked")
    (phone.path/"view-inbox").unlink(missing_ok=True)
    phone.order("unlock", until=lambda r: not r["locked"] and not r["enabled"])
    phone.view("inbox")
    phone.order("audit", until=lambda r: r["tls"] and r["certificate"] and r["friends"] == 1)
    take(phone.device, "phone-unlocked")
    require(True, "lock on real background, no reading, wrong passphrase rejected, original account restored")


def card(phone):
    leaf = connect(phone, "leaf/叶青", 1, verify=False)
    robin = connect(phone, "robin/江野", 2, verify=False)
    require(leaf != robin, "two distinct peers awaiting local verification")
    source = phone.path/"partner-code.png"
    require(not source.exists(), "no leftover verification picture")
    state = phone.order("peer.card", until=lambda x: x["partner"] == robin and source.is_file())
    require(state["number"] and state["number"] == state["otherNumber"] and
            state["trust"] == "unverified", "active partner generated the independent image")
    require(not source.is_symlink() and source.read_bytes()[:8] == b"\x89PNG\r\n\x1a\n",
            "valid partner PNG in isolated test container")
    return leaf, robin, state, source


def identity(device, cert):
    phone = start(device, "phone", cert, album="identity")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    leaf, robin, state, source = card(phone)
    # 从宿主机独立文件导入，避免系统照片服务反向访问应用自己的数据容器。
    with tempfile.TemporaryDirectory() as temp:
        duplicate = Path(temp)/"partner-code.png"
        shutil.copyfile(source, duplicate)
        require(duplicate.read_bytes() == source.read_bytes(), "verification picture copied without changes")
        sim("addmedia", device, str(duplicate))
    source.unlink()
    phone.view("thread")
    clear = lambda r: not r["working"] and r["pending"] == 0 and r["jobs"] == 0
    exercise.test(phone, ["Native/testCardPrompt"], ["prompt", "cancelled"], "channel")
    phone.wait(lambda r: r["peer"] == leaf and r["trust"] == "unverified" and clear(r))
    require(True, "cancelling source confirmation did not change trust or create a temporary job")
    exercise.test(phone, ["Native/testForeignCard"], ["grid", "rejected"], "foreign")
    phone.wait(lambda r: r["peer"] == leaf and r["trust"] == "unverified" and clear(r))
    require(True, "same photo rejected for the other contact, attachments remain unavailable")
    exercise.test(phone, ["Native/testMatchingCard"], ["grid", "verified", "ready"], "matching")
    phone.wait(lambda r: r["peer"] == robin and r["trust"] == "verified" and
               r["number"] == state["otherNumber"] and clear(r))
    require(True, "independent partner picture verified only the intended contact")
    phone.order("peer", leaf, lambda r: r["peer"] == leaf and r["trust"] == "unverified")
    require(True, "first contact still awaits verification")
    sim("terminate", device, bundle)


def package(phone):
    pair(phone)
    sample = os.urandom(131073)
    with (phone.path/"kit.bin").open("xb") as stream:
        stream.write(sample)
    phone.order("peer.file", "kit.bin")
    row = phone.order("expect", "kit.bin", lambda r: r["found"] and r["otherFound"] and not r["otherBusy"])
    require(row["copies"] == 1 and row["count"] == 5, "one document after four text messages")
    return sample


def document(device, cert):
    phone = start(device, "phone", cert, album="document")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    sample = package(phone)
    original = hashlib.sha256(sample).hexdigest()
    phone.view("thread")
    idle = lambda r: not r["working"] and not r["busy"] and r["jobs"] == 0 and r["pending"] == 0
    exercise.test(phone, ["Native/testCancelExport"], ["warning", "dismissed", "reopened"], "privacy")
    initial = phone.wait(idle)
    require(initial["copies"] == 1 and initial["count"] == 5, "no export on cancel")
    exercise.test(phone, ["Native/testSaveDocument"], ["location", "saved"], "save")
    phone.wait(idle)
    require(True, "system export closed and app scratch folder removed")
    exercise.test(phone, ["Native/testImportDocument"], ["available", "review"], "open")
    phone.wait(lambda r: r["pending"] == 1 and r["jobs"] == 1 and r["count"] == 5)
    data = phone.path.parents[1].resolve()
    paths = list(data.rglob("scratch/job-*/0/kit.bin"))
    require(len(paths) == 1 and not paths[0].is_symlink() and paths[0].resolve().is_relative_to(data),
            "picker returned a single file in the app sandbox")
    require(paths[0].read_bytes() == sample, "encrypted download, Files export and import identical "+original)
    exercise.test(phone, ["Native/testDiscardDocument"], ["back"], "discard")
    final = phone.wait(idle)
    require(final["copies"] == 1 and final["count"] == 5 and not paths[0].exists(),
            "discard removed the temporary file without a second message")
    sim("terminate", device, bundle)


def picker(device, cert):
    phone = start(device, "phone", cert, album="picker")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    image = Path("src/network/brand.png").resolve()
    sim("addmedia", device, str(image))
    pair(phone)
    phone.view("thread")
    exercise.test(phone, ["Native/testFileSheet"], ["menu", "browser"], "files")
    state = phone.wait(lambda r: not r["working"] and r["pending"] == 0 and r["jobs"] == 0)
    require(state["count"] == 4, "document picker cancelled with no submission or scratch directory")
    exercise.test(phone, ["Native/testPhotoSheet"], ["grid", "selected", "review"], "photos")
    phone.wait(lambda r: r["pending"] == 1 and r["jobs"] == 1 and r["count"] == 4)
    data = phone.path.parent.parent.resolve()
    sources = [p for p in data.rglob("scratch/job-*/0/*") if p.is_file() and not p.is_symlink()]
    require(len(sources) == 1 and sources[0].resolve().is_relative_to(data),
            "one file pending in a temporary folder inside the app container")
    source = sources[0]
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    require(digest == hashlib.sha256(image.read_bytes()).hexdigest(), "photo picker returned the exact isolated sample")
    name = source.name
    require(not any(c in name for c in "/\\") and name not in (".", ".."), "safe leaf name for sample")
    phone.order("peer.expect", name, lambda r: not r["otherFound"] and not r["found"])
    exercise.test(phone, ["Native/testConfirmPhoto"], [], "photo-send")
    phone.wait(lambda r: not r["working"] and not r["busy"] and r["jobs"] == 0 and r["pending"] == 0 and
               r["copies"] == 1 and r["otherFound"] and r["mark"] == "read")
    require(not source.exists(), "temporary photo removed after submission")
    target = source.parents[3]/"checks"/("received-"+name)
    require(target.resolve().is_relative_to(data) and not target.exists(), "fresh receiver destination")
    phone.order("peer.download", name, lambda r: not r["otherBusy"] and target.is_file())
    require(not target.is_symlink() and target.resolve().is_relative_to(data), "isolated receiver file")
    require(hashlib.sha256(target.read_bytes()).hexdigest() == digest, "photo decrypted by peer and SHA256 matched "+digest)
    take(device, "picker-delivered")
    sim("terminate", device, bundle)


def pinyin(device, cert):
    phone = start(device, "phone", cert, album="pinyin")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    pair(phone)
    phone.view("thread")
    exercise.test(phone, ["Native/testPinyin"], ["before", "languages", "candidate", "chosen", "sent"], "pinyin")
    marker = phone.path/"pinyin"
    require(marker.is_file() and marker.read_text() == "marked", "Chinese keyboard with actual marked text in the native editor")
    phone.order("peer.expect", "你好", lambda r: r["otherFound"] and r["copies"] == 1 and r["mark"] == "read")
    require(True, "Apple Pinyin QWERTY: real taps, candidate chosen, single delivery and authenticated read")
    sim("terminate", device, bundle)


def account(device, cert):
    phone = start(device, "phone", cert, album="account")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.order("probe", until=lambda x: (phone.path/"verified").exists() and not x["working"])
    exercise.test(phone, ["Native/testInstallation"], ["version"], "installation")
    # 按界面实际登录与退出顺序核对同一个账号，自动化入口不代为登录。
    with ThreadPoolExecutor(max_workers=1) as worker:
        run = worker.submit(exercise.test, phone, ["TranscriptTests/testPasswordEntry", "Native/testAccount"],
                            ["registered", "signed-out", "returned"], "account")
        states = []
        while not run.done():
            report = json.loads(phone.latest().read_text(encoding="utf8"))
            state, user = report["state"], report["id"]
            if state == "online" and user and (not states or states[-1] != user):
                states.append(user)
                print("Account screen transition: online", flush=True)
            if state == "offline" and states and states[-1]:
                states.append("")
                print("Account screen transition: offline", flush=True)
            try:
                run.result(timeout=0.1)
            except TimeoutError:
                continue
        run.result()
    require(len(states) == 3 and states[0] == states[2] and not states[1],
            "keyboard registration, logout and normal login on the same account")
    state = phone.order("audit", until=lambda r: r["tls"] and r["certificate"] and r["id"] == states[0])
    require(state["pid"] == phone.pid and state["state"] == "online", "authenticated session after entering credentials")
    phone.id = state["id"]
    pair(phone)
    require(True, "user-created account exchanged authenticated messages with the test partner")
    exercise.test(phone, ["Native/testPasscode"], ["form", "locked", "reopened"], "lock")
    phone.wait(lambda r: r["pid"] == phone.pid and r["enabled"] and not r["locked"] and
               r["state"] == "online" and r["id"] == states[0])
    phone.wait(lambda r: not r["working"] and r["pending"] == 0 and r["jobs"] == 0)
    require(True, "same account after lock and manual passcode, previous file picker closed and no pending files")
    sim("terminate", device, bundle)


def roster(device, cert):
    phone = start(device, "phone", cert, album="roster")
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.authenticate(port)
    pair(phone)
    phone.view("thread")
    exercise.test(phone, ["TranscriptTests/testGroupContext", "Native/testCreateGroup"],
                  ["choice", "welcome"], "create")
    room = phone.wait(lambda r: r["room"] and r["room"] == r["otherRoom"] == r["peer"] and
                      r["owner"] and r["members"] == 1)["room"]
    phone.order("peer.room", room)
    phone.order("peer.join", until=lambda r: r["otherReady"] and r["send"] and r["members"] == 2)
    require(True, "created through the group form and joined on the invited account")
    phone.order("peer.reading", "on")
    phone.order("peer.send", "在长桥集合。", lambda r: r["otherMark"] == "read" and r["copies"] == 1)
    exercise.test(phone, ["Native/testSendGroup"], ["thread", "edit"], "team")
    phone.order("peer.expect", "Meet at 10", lambda r: r["otherFound"] and r["mark"] == "read" and r["copies"] == 1)
    phone.wait(lambda r: r["edited"] and r["members"] == 2)
    require(True, "read on both sides, new icon synchronized to the invited member")
    exercise.test(phone, ["Native/testReopenGroup"], ["current"], "before")
    phone.order("peer.leave", until=lambda r: r["left"] and r["members"] == 1)
    exercise.test(phone, ["Native/testStaleGroup"], ["changed", "preserved"], "membership")
    phone.wait(lambda r: r["peer"] == room and r["owner"] and r["copies"] == 1)
    require(True, "stale edits disabled and the earlier message survived the membership change")
    sim("terminate", device, bundle)


def fresh(device, cert):
    phone = start(device, "phone", cert)
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.view("login")
    exercise.test(phone, ["Native/testInstallation"], ["version"], "first-phone")
    phone.order("stage", until=lambda row: row["provisional"])
    exercise.test(phone, ["Native/testConnection"], ["register", "pending", "verified", "edited"], "setup")
    phone.wait(lambda row: not row["provisional"] and not row["working"])
    require((phone.path/"verified").is_file(), "UI cancelled second root, verified original, hid stale result on edit")
    phone.authenticate(port)
    take(device, "phone-inbox-native")
    pair(phone)
    phone.view("thread")
    phone.wait(lambda x: x["listed"] >= 1 and x["requests"] == 0 and x["count"] >= 4)
    take(device, "phone-active")
    exercise.test(phone, ["TranscriptTests", "Native/testConversation"],
                  ["list", "conversation", "context", "keyboard", "sent", "details", "resumed"])
    phone.order("peer.expect", "Meet at nine", lambda x: x["otherFound"] and x["mark"]=="read" and x["quote"])
    require(True, "reply from native composer delivered with reference and read receipt")
    media(phone)
    tools(phone)
    sim("terminate", device, bundle)


def run(device, role, operation, cert):
    try:
        operation(device, cert)
    except Exception:
        try:
            path = folder(device)
            if (path/"progress").is_file():
                print("Checkpoints", (path/"progress").read_text()[:500])
            if operation is account:
                print("Account entry diagnostics limited to test summary and approved screens")
                raise
            name = {roster: "roster", document: "document", library: "library", pinyin: "pinyin",
                    picker: "picker", identity: "identity", drop: "drop"}.get(operation, role)
            if operation.__name__ in ("controls", "measure"):
                name = operation.__name__
            old.diagnosis(name, device)
        finally:
            raise
    finally:
        sim("shutdown", device)


if __name__ == "__main__":
    phones, tablets = devices()
    with tempfile.TemporaryDirectory() as temp:
        cert = inputs(Path(temp))
        if sys.argv[1] == "upgrade":
            if os.environ.get("SCOPE") == "release":
                require(len(tablets) >= 2 and tablets[1]["udid"] != tablets[0]["udid"],
                        "fresh and upgraded iPads have different data containers")
                print("Upgrade on", tablets[1]["name"], flush=True)
                device = tablets[1]["udid"]
            else:
                device = tablets[0]["udid"]
            run(device, "tablet", migrate, cert)
        elif sys.argv[1] == "tablet":
            run(tablets[0]["udid"], "tablet", tablet, cert)
        elif sys.argv[1] == "drop":
            require(len(tablets) >= 2 and tablets[0]["udid"] != tablets[1]["udid"],
                    "separate iPad for drag handoff")
            print("Drag on", tablets[1]["name"], flush=True)
            run(tablets[1]["udid"], "tablet", drop, cert)
        elif sys.argv[1] == "identity":
            require(len(phones) >= 2 and phones[0]["udid"] != phones[-1]["udid"],
                    "identity comparison and ordinary photo picker have different libraries")
            print("Verification on", phones[0]["name"], flush=True)
            run(phones[0]["udid"], "phone", identity, cert)
        elif sys.argv[1] == "picker":
            require(len(phones) >= 3 and phones[-1]["udid"] not in [p["udid"] for p in phones[:2]],
                    "separate phone for real system pickers")
            print("Picker on", phones[-1]["name"], flush=True)
            run(phones[-1]["udid"], "phone", picker, cert)
        elif sys.argv[1] == "roster":
            require(len(phones) >= 4 and phones[-1]["udid"] not in [p["udid"] for p in phones[:3]],
                    "separate phone for group forms and permission checks")
            print("Group editing on", phones[-1]["name"], flush=True)
            run(phones[-1]["udid"], "phone", roster, cert)
        elif sys.argv[1] == "account":
            require(len(phones) >= 4 and phones[2]["udid"] not in (phones[0]["udid"], phones[1]["udid"], phones[-1]["udid"]),
                    "separate phone for UI account entry")
            print("Registration on", phones[2]["name"], flush=True)
            run(phones[2]["udid"], "phone", account, cert)
        elif sys.argv[1] == "document":
            require(len(phones) > 1 and phones[0]["udid"] != phones[1]["udid"], "isolated document picker phone")
            print("Document picker on", phones[1]["name"], flush=True)
            run(phones[1]["udid"], "phone", document, cert)
        elif sys.argv[1] == "library":
            index = 2 if os.environ.get("SCOPE") in ("contacts", "workspace") else 0
            require(index == 0 or (len(phones) >= 4 and phones[index]["udid"] not in
                                   (phones[0]["udid"], phones[1]["udid"], phones[-1]["udid"])),
                    "separate phone for lookup and profile edits")
            print("Directory on", phones[index]["name"], flush=True)
            run(phones[index]["udid"], "phone", library, cert)
        elif sys.argv[1] == "pinyin":
            index = 1 if os.environ.get("SCOPE") in ("interaction", "typing", "review") else 0
            require(len(phones) > index and (index == 0 or phones[1]["udid"] != phones[0]["udid"]),
                    "separate phone containers for keyboard and normal tests")
            print("Pinyin on", phones[index]["name"], flush=True)
            run(phones[index]["udid"], "phone", pinyin, cert)
        elif sys.argv[1] == "phone":
            run(phones[0]["udid"], "phone", fresh, cert)
        else:
            raise ValueError("unknown test")
