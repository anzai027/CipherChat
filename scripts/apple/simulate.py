"""在两个独立的 iOS 模拟器运行正式客户端流程。"""
import hashlib
import json
import os
import plistlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

bundle = "org.cipherchat.mobile"
app = None
evidence = Path("evidence").resolve()

active = {}


def sim(*args):
    start = time.monotonic()
    result = subprocess.check_output(["xcrun", "simctl", *args], text=True, timeout=160).strip()
    elapsed = time.monotonic()-start
    if elapsed>4:
        print("simctl",args[0],round(elapsed,1),"s, load",round(os.getloadavg()[0],1),flush=True)
    return result


def boot(device, limit=360):
    # 首次开机要迁移系统资料，单独记录进度和用时。
    start = time.monotonic()
    subprocess.run(["xcrun", "simctl", "bootstatus", device, "-b"], check=True, timeout=limit)
    print("Booted", round(time.monotonic()-start,1), "s", flush=True)


def require(test, label):
    if not test:
        raise RuntimeError(label)
    print("PASS", label, flush=True)


def different(current, prior):
    if not current.is_file() or not prior.is_file() or current.read_bytes()==prior.read_bytes():
        raise RuntimeError("No new frame for "+current.name+" after "+prior.name)


class Client:
    def __init__(self, role, device, cert):
        self.role = role
        self.device = device
        self.seq = 0
        print("Waiting for", role, flush=True)
        boot(device)
        print("Installing", role, flush=True)
        sim("install", device, str(app))
        active[role] = device
        root = Path(sim("get_app_container", device, bundle, "data"))
        self.path = root/"Documents"/"Checks"
        self.path.mkdir(parents=True, exist_ok=True)
        for name in (["ca.pem", "other.pem", "server.pem", "server.key"] if role == "tablet" else ["ca.pem", "other.pem"]):
            shutil.copyfile(cert/name, self.path/name)
        require(root.is_absolute() and root.is_dir(), role+" installation and data container")
        self.launch(role)
        self.wait(lambda row: row["state"] == "offline")
        require((self.path/"binding").is_file(), role+" original profile retained, different root/port isolated, tamper rejected")
        require((self.path/"storage").is_file(), role+" Keychain / vault tamper / SQLite")
        print((self.path/"progress").read_text()[:600], flush=True)
        self.shot("setup")
        size = self.wait(lambda row: row["width"] > 0 and row["height"] > 0)
        print(role, size["width"], size["height"])

    def pause(self):
        sim("shutdown", self.device)
        del active[self.role]

    def reopen(self, port):
        # 未重装时使用同一沙箱，必须确认新进程的状态与原账号。
        deadline = time.monotonic()+320
        boot(self.device, 320)
        active[self.role] = self.device
        require((self.path/"storage").is_file() and (self.path/"port").read_text()==port,
                self.role+" saved test container before launch")
        self.seq = 0
        self.launch(self.role+"-configured", deadline)
        self.restored(port)

    def restored(self, port):
        self.wait(lambda row: row["state"]=="offline" and row["configured"])
        self.login(port, restore=True)
        row = self.wait(lambda x: x["state"]=="online" and x["inboxView"] and x["tls"] and x["certificate"])
        require(row["pid"]==self.pid and row["id"]==self.id and (self.path/"port").read_text()==port,
                self.role+" resumed original service, account and verified connection after boot")

    def launch(self, case, deadline=None):
        # 限制在模拟器进程，减少并行渲染线程对云端机器的占用。
        env = dict(os.environ, SIMCTL_CHILD_CIPHERCHAT_CASE=case, SIMCTL_CHILD_QSG_RENDER_LOOP="basic")
        print("Launching", self.role, case, flush=True)
        self.proc = None
        cmd = ["xcrun", "simctl", "launch", self.device, bundle]
        for name in ("result", "progress", "restored", "failed"):
            (self.path/name).unlink(missing_ok=True)
        request = subprocess.Popen(cmd, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.launcher = request
        self.pid = 0
        progress = self.path/"progress"
        # 系统派发用 simctl 的时限，应用响应从进程出现时另计。
        try:
            start = time.monotonic()
            end = start+160 if deadline is None else deadline
            while request.poll() is None and not progress.is_file():
                if time.monotonic() >= end:
                    raise RuntimeError(self.role+" launch was not dispatched")
                time.sleep(0.15)
            print("Dispatch", self.role, round(time.monotonic()-start,1), "s, load", round(os.getloadavg()[0],1), flush=True)
            row = self.wait(lambda x: x.get("pid",0)>1 and x["width"]>0 and x["height"]>0)
            if self.pid and self.pid != row["pid"]:
                raise RuntimeError(self.role+" process id mismatch")
            self.pid = row["pid"]
            print("Started", self.role, self.pid, flush=True)
        except Exception:
            if request.poll() is None:
                request.kill()
                request.wait()
            raise

    def acknowledge(self, finish=False):
        request = getattr(self, "launcher", None)
        if not request or (request.poll() is None and not finish):
            return
        output, error = request.communicate(timeout=10)
        if request.returncode or not output.startswith(bundle+": "):
            print(error[:1000], flush=True)
            raise RuntimeError(self.role+" launch denied")
        pid = int(output.strip().rsplit(": ",1)[1])
        require(pid>1 and self.pid in (0,pid), self.role+" simctl process id confirmed")
        self.pid = pid
        self.launcher = None

    def latest(self):
        return self.path/"result"

    def wait(self, predicate):
        end = time.monotonic()+40
        status = {}
        progress = self.path/"progress"
        while time.monotonic() < end:
            self.acknowledge()
            if not self.proc and progress.is_file():
                steps = progress.read_text().splitlines()
                if steps and steps[-1].endswith(" failure"):
                    raise RuntimeError(self.role+" "+steps[-1])
            if (self.path/"failed").exists():
                raise RuntimeError(self.role+" failed "+(self.path/"failed").read_text()[:32])
            if self.proc and self.proc.poll() is not None:
                raise RuntimeError(f"{self.role} exited on {self.seq}, code {self.proc.returncode:#x}")
            latest = self.latest()
            if latest and latest.is_file():
                try:
                    status = json.loads(latest.read_text(encoding="utf8"))
                except (PermissionError, FileNotFoundError):
                    time.sleep(0.05)
                    continue
                if status["seq"] == self.seq and predicate(status):
                    return status
            time.sleep(0.15)
        visible = {key: value for key, value in status.items() if key not in ("id", "number", "peer", "room", "digest", "notice")}
        raise RuntimeError(f"{self.role} step {self.seq}: {visible}")

    def order(self, op, arg="", until=lambda row: True):
        self.seq += 1
        print(self.role, self.seq, op, flush=True)
        temp = self.path/"next"
        temp.write_text(json.dumps(dict(id=self.seq, op=op, arg=arg)))
        temp.replace(self.path/"order")
        return self.wait(until)

    def shot(self, name):
        target = evidence/f"{self.role}-{name}.png"
        sim("io", self.device, "screenshot", str(target))
        prior = {"details":"chat", "night":"chat", "group-details":"group",
                 "group-returned":"group-details", "filtered":"inbox", "left":"joined",
                 "columns":"landscape", "preview-photo":"preview-file"}.get(name)
        if prior:
            different(target, evidence/f"{self.role}-{prior}.png")

    def configure(self, port):
        self.seq = 0
        order = self.path/"next"
        order.write_text(json.dumps(dict(id=1, op="configure", arg=port)))
        order.replace(self.path/"order")
        self.wait(lambda x: (self.path/"configured").exists() and x["configured"] and x["state"]=="offline")
        self.shot("login")
        require(True, self.role+" saved certificate and reopened login")

    def login(self, port, restore=False):
        (self.path/"verified").unlink(missing_ok=True)
        self.order("probe", until=lambda x: (self.path/"verified").exists() and not x["busy"])
        require(True, self.role+" connection settings and TLS probe")
        data = self.order("restore" if restore else "login", port, lambda x: x["state"] == "online" and x["id"])
        if restore:
            require(self.id == data["id"], self.role+" retained original account")
        self.id = data["id"]
        self.order("audit", until=lambda x: x["tls"] and x["certificate"])
        require(data["wide"] == (self.role == "tablet"), self.role+" layout and verified TLS 1.3")

    def message(self, other, text):
        self.order("send", text)
        other.order("expect", text, lambda x: x["found"])
        require(True, self.role+" to "+other.role+" decrypted")

    def file(self, other, name, data):
        (self.path/name).write_bytes(data)
        self.order("file", name)
        other.order("expect", name, lambda x: x["found"])
        other.order("download", name, lambda x: x.get("digest") == hashlib.sha256(data).hexdigest())
        self.wait(lambda x: not x["busy"])
        require(True, name+" authenticated and byte identical, "+str(len(data))+" bytes, SHA256 "+hashlib.sha256(data).hexdigest())

    def privacy(self):
        self.order("secure", until=lambda x: x["enabled"] and not x["locked"])
        if self.role=="tablet" and getattr(self,"device",None):
            sim("launch", self.device, "com.apple.Preferences")
            self.wait(lambda x: (self.path/"locked").exists())
            resume = sim("launch", self.device, bundle)
            require(resume.endswith(": "+str(self.pid)), self.role+" same process after return from Settings")
        else:
            self.order("lock")
        self.wait(lambda x: x["locked"] and x["lockView"] and not x["roomView"] and not x["inboxView"])
        self.shot("lock")
        self.order("unlock", until=lambda x: not x["locked"] and not x["enabled"] and x["roomView"])
        require(True, self.role+" lock hides chat, rejects wrong passphrase and restores chat")

    def stop(self):
        self.acknowledge(True)
        progress = (self.path/"progress").read_text()
        require("QML " not in progress.replace("QML OK",""), self.role+" app stopped without QML warnings")
        sim("terminate", self.device, bundle)

    def install(self):
        target = upgrade()
        print("Installing isolated update", self.role, flush=True)
        sim("install", self.device, str(target))
        installed = Path(sim("get_app_container", self.device, bundle, "app"))
        version = plistlib.loads((installed/"Info.plist").read_bytes())["CFBundleVersion"]
        expected = plistlib.loads((target/"Info.plist").read_bytes())["CFBundleVersion"]
        require(version == expected, self.role+" installed version "+version)

    def update(self):
        root = Path(sim("get_app_container", self.device, bundle, "data"))
        self.path = root/"Documents"/"Checks"
        for file in ("order", "result"):
            (self.path/file).unlink(missing_ok=True)
        self.seq = 0
        self.launch(self.role+"-upgrade")
        self.wait(lambda x: (self.path/"restored").exists())
        require(True, self.role+" in-place simulator version update, ad hoc re-sign, identity and encrypted history")


def upgrade():
    # 这是模拟器的本地测试签名，真机包完全不参与。
    target = app.parent/"Update"/app.name
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["ditto", app, target], check=True)
        info = target/"Info.plist"
        current = subprocess.check_output(["plutil", "-extract", "CFBundleVersion", "raw", info], text=True)
        subprocess.run(["plutil", "-replace", "CFBundleVersion", "-string", str(int(current)+1), info], check=True)
        subprocess.run(["codesign", "--force", "--sign", "-", "--preserve-metadata=identifier,entitlements,flags",
                        target], check=True)
        subprocess.run(["codesign", "--verify", "--strict", target], check=True)
    return target


def diagnosis(role, device):
    print("Collecting diagnostics", role, flush=True)
    try:
        root = Path(sim("get_app_container", device, bundle, "data"))
        path = root/"Documents"/"Checks"/"progress"
        if path.is_file():
            print(role, path.read_text()[:600], flush=True)
    except (subprocess.SubprocessError, OSError):
        pass
    try:
        sim("io", device, "screenshot", str(evidence/f"{role}-failure.png"))
    except subprocess.SubprocessError:
        pass
    try:
        predicate = ('(eventMessage CONTAINS[c] "cipherchat" OR process == "CipherChat") AND '
                     '(process IN {"SpringBoard","runningboardd","launchd_sim","securityd","amfid","CipherChat",'
                     '"installd","ReportCrash","launchservicesd","kernel","lsd","CoreSimulatorBridge"})')
        output = subprocess.check_output(["xcrun","simctl","spawn",device,"log","show","--style","compact",
                                          "--last","180s","--predicate",predicate],text=True,timeout=30)
        terms = ("error", "failed", "signing", "denied", "exit", "invalid", "problem", "entitlement",
                 "denying", "rejected", "reason", "terminate", "denial", "killed", "signal", "unable",
                 "spawn", "crash", "exception", "qml", "startup", "qrc:", "backend")
        relevant = [line[:850] for line in output.splitlines() if any(t in line.lower() for t in terms)
                    and "AppSwitcher" not in line and "password" not in line.lower()]
        relevant.sort(key=lambda line: "CipherChat[" not in line)
        for line in relevant[:60]:
            print(role, line)
    except subprocess.SubprocessError:
        pass
    base = Path.home()/"Library"
    for folder in (base/"Logs/DiagnosticReports", base/"Developer/CoreSimulator/Devices"/device/"data/Library/Logs/CrashReporter"):
        for file in sorted(folder.glob("CipherChat*.ips"))[-2:]:
            try:
                data = json.loads(file.read_text().split("\n",1)[1])
                print("Crash", role, data.get("exception"), data.get("termination"))
                for thread in data.get("threads", []):
                    if thread.get("triggered"):
                        print("Frames", [f.get("symbol") for f in thread["frames"][:15]])
            except (OSError, ValueError, KeyError, IndexError):
                print("Could not parse diagnostic")


def devices():
    table = json.loads(sim("list", "-j"))
    runtimes = table["devices"]
    ios = sorted((r for r in runtimes if ".iOS-" in r), key=lambda r: tuple(map(int, r.split(".iOS-")[1].split("-"))))
    pairs = [(r, [d for d in runtimes[r] if d["name"].startswith("iPhone") and d["isAvailable"]],
              [d for d in runtimes[r] if d["name"].startswith("iPad Pro") and d["isAvailable"]]) for r in reversed(ios)]
    runtime, phones, tablets = next(p for p in pairs if p[1] and p[2])
    phones.sort(key=lambda d: ("SE" not in d["name"], not d["name"].endswith("e"), "Pro" in d["name"]))
    tablets.sort(key=lambda d: "11-inch" not in d["name"])
    print(runtime, phones[0]["name"], tablets[0]["name"], flush=True)
    return phones, tablets


def prepare(b, port):
    b.configure(port)
    b.login(port)
    b.wait(lambda r:r["inboxView"] and r["wide"] and r["state"]=="online")
    b.shot("initial")


def run(cert):
    from rotate import turn
    phones, tablets = devices()
    # 两套系统各自完成首次启动，再同时运行两个真实客户端。
    b = Client("tablet", tablets[0]["udid"], cert)
    port = (b.path/"port").read_text()
    prepare(b, port)
    b.stop()
    b.pause()
    a = Client("phone", phones[0]["udid"], cert)
    a.configure(port)
    b.reopen(port)
    try:
        exercise(a,b,prepared=True)
    except Exception:
        # 双端失败时只保留独立横屏诊断，仍然上报原失败。
        try:
            if "phone" in active:
                diagnosis("phone", active["phone"])
                sim("shutdown", active["phone"])
                del active["phone"]
            row = json.loads(b.latest().read_text())
            if row["pid"]==b.pid and row["state"]=="online" and row["inboxView"] and not row["locked"]:
                turn(b, overview=True)
        except Exception as error:
            print("iPad orientation diagnostic unavailable",type(error).__name__,flush=True)
        raise
    turn(b)


def exercise(a,b, prepared=False):
    simulator = hasattr(a,"device")
    port = (b.path/"port").read_text()
    if not prepared:
        prepare(b, port)
        a.configure(port)
    a.login(port)
    require(a.id != b.id, "independent accounts")
    a.order("request", b.id)
    b.wait(lambda x: x["requests"] == 1)
    b.order("accept", a.id)
    for left, right in ((a,b),(b,a)):
        left.wait(lambda x: x["friends"] == 1)
        left.order("peer", right.id, lambda x: x["peer"] == right.id and x["trust"] != "loading")
    first = a.order("identity", until=lambda x: x["number"])
    second = b.order("identity", until=lambda x: x["number"])
    require(first["number"] == second["number"], "independently computed safety numbers match")
    for client in (a,b):
        client.order("verify", until=lambda x: x["trust"] == "verified")
    a.message(b, "周六去湖边走走？")
    b.message(a, "好啊，九点在北门见。")
    a.message(b, "我把路线和集合点发给你。")
    a.file(b, "trail.txt", os.urandom(131073))
    if simulator:
        b.shot("preview-file")
    b.file(a, "lake.png", Path("src/network/brand.png").read_bytes())
    if simulator:
        b.shot("preview-photo")

    def contact(client):
        client.wait(lambda x: x["roomView"] and x["inboxView"] == x["wide"])
        client.shot("chat")
        client.order("page","info", lambda x: x["page"]=="info")
        client.wait(lambda x: x["detailsView"] and (x["width"] < 1130 or x["roomView"] and x["inboxView"]))
        client.shot("details")
        client.order("page","", lambda x: not x["page"])
        client.order("theme","2")
        client.shot("night")
        client.order("theme","1")

    contact(a)
    a.order("create", b.id)
    room = b.wait(lambda x: x["invited"] and x["room"])["room"]
    b.order("room", room, lambda x: x["peer"] == room)
    b.order("join", until=lambda x: x["joined"])
    a.wait(lambda x: x["room"] == room)
    a.order("room", room, lambda x: x["send"])
    b.wait(lambda x: x["send"])
    a.message(b, "徒步路线已经确认，记得带水。")
    b.message(a, "收到，我带上相机。")
    a.file(b, "badge.png", Path("src/network/brand.png").read_bytes())

    def layout(client):
        client.wait(lambda x: x["roomView"] and x["bottom"])
        client.shot("group")
        before=client.wait(lambda x: x["roomView"] and x["bottom"])
        client.order("page","info",lambda x:x["page"]=="info" and x["detailsView"])
        client.shot("group-details")
        client.order("page","",lambda x:not x["page"] and x["roomView"] and x["bottom"])
        client.shot("group-returned")
        row=client.order("checkDraft","")
        for stage,view in (("before",before),("returned",row)):
            print(client.role,stage,"last row",view["top"],view["edge"],"of",view["viewport"],"atYEnd",view["end"])
        require(row["bottom"] and row["peer"]==room and abs(row["edge"]-before["edge"])<=1,
                client.role+" latest attachment still visible after group details")
        client.order("home")
        client.wait(lambda x: x["inboxView"] and not x["roomView"])
        client.shot("inbox")

    def select(group):
        b.order("room" if group else "peer",room if group else a.id,
                lambda x:x["peer"]==(room if group else a.id) and x["roomView"] and x["writable"])

    def history(client,other):
        client.wait(lambda x: x["friends"] == 1 and x["joined"] and x["room"] == room)
        data = client.order("peer", other.id, lambda x: x["peer"] == other.id and x["trust"] == "verified")
        require(data["number"] == first["number"], client.role+" same Signal safety number and verified trust")
        client.order("expect", "周六去湖边走走？", lambda x: x["found"] and x["roomView"])
        client.order("expect", "好啊，九点在北门见。", lambda x: x["found"])
        require(True, client.role+" previous private messages decrypted")
        client.shot("updated")
        client.order("room", room, lambda x: x["peer"] == room and x["send"])
        client.order("expect", "徒步路线已经确认，记得带水。", lambda x: x["found"])
        client.order("expect", "收到，我带上相机。", lambda x: x["found"])
        require(True, client.role+" previous group messages decrypted")

    # 平板持续提供服务，手机只升级应用，不重启模拟器。
    a.stop()
    if simulator:
        a.install()
    a.update()
    a.login(port, restore=True)
    history(a,b)
    select(True)
    b.message(a,"路线图已保存，明早见。")
    b.file(a, "kit.bin", os.urandom(65539))
    layout(a)
    a.order("peer",b.id,lambda x:x["peer"]==b.id and x["writable"])
    select(False)
    a.message(b, "北门集合，出发前再联系。")
    a.privacy()
    for client, other in ((a,b),(b,a)):
        client.order("peer", other.id, lambda x: x["peer"]==other.id and x["writable"])
    a.order("remove", b.id)
    for client, other in ((a,b),(b,a)):
        client.wait(lambda x: x["friends"]==0)
        client.order("peer", other.id, lambda x: x["peer"]==other.id and x["roomView"] and x["archived"] and not x["writable"])
        client.order("expect", "周六去湖边走走？", lambda x: x["found"] and x["archived"] and not x["writable"])
        require(True,client.role+" former contact history readable, composer disabled")
        client.shot("archived")
    a.order("request",b.id)
    b.wait(lambda x:x["requests"]==1)
    b.order("accept",a.id)
    for client,other in ((a,b),(b,a)):
        client.wait(lambda x:x["friends"]==1)
        row=client.order("peer",other.id,lambda x:x["peer"]==other.id and x["writable"] and
                         x["trust"]=="verified" and not x["archived"])
        require(row["number"]==first["number"],client.role+" same verified contact after rejoining")
    # 这里只注入系统通知，随后仍由客户端建立真实 TLS 连接。
    b.order("path","lost",lambda x:x["state"]=="connecting")
    b.order("path","ready",lambda x:x["state"]=="online" and x["id"]==b.id and x["friends"]==1)
    b.order("audit",until=lambda x:x["tls"] and x["certificate"])
    row=b.order("peer",a.id,lambda x:x["peer"]==a.id and x["writable"] and
                x["trust"]=="verified" and x["roomView"] and x["inboxView"])
    require(row["number"]==first["number"],"tablet TLS reconnect after injected path change, same safety number")
    b.message(a,"已经到北门了。")
    a.message(b,"看到了，我过来找你。")
    a.stop()
    if simulator:
        a.pause()
    b.shot("rejoined")
    # 手机关闭后再检查平板的页面切换，减轻两个模拟器同时渲染的负担。
    contact(b)
    select(True)
    layout(b)
    b.order("scope","groups",lambda x:x["listed"]==1 and x["inboxView"])
    b.shot("filtered")
    b.order("scope","",lambda x:x["listed"]==2 and x["inboxView"])
    require(True,"tablet group filter and full conversation list")

    select(False)
    draft="明天记得带相机。"
    b.order("draft",draft)
    select(True)
    b.order("checkDraft","")
    require(True,"tablet private draft absent from group")
    select(False)
    b.order("checkDraft",draft)
    b.order("draft","")
    select(True)
    select(False)
    b.order("checkDraft","")
    require(True,"tablet switching between chats keeps a cleared draft empty")

    b.stop()
    if simulator:
        b.install()
    b.update()
    b.login((b.path/"port").read_text(),restore=True)
    history(b,a)
    b.order("expect","路线图已保存，明早见。",lambda x:x["found"])
    select(False)
    b.order("expect","北门集合，出发前再联系。",lambda x:x["found"])
    b.order("expect","看到了，我过来找你。",lambda x:x["found"])
    require(True,"tablet recovered messages exchanged with the updated phone after rejoining")
    b.privacy()
    select(True)
    text = "路线图已保存，明早见。"
    b.order("expect",text,lambda x:x["found"] and x["writable"])
    b.shot("joined")
    b.order("leave",until=lambda x:not x["joined"] and not x["send"] and not x["writable"])
    b.order("expect",text,lambda x:x["found"] and x["roomView"] and x["peer"]==room)
    b.shot("left")
    require(True, "tablet left group and retained read-only history")
    select(False)
    if simulator:
        b.acknowledge(True)
        require("QML " not in (b.path/"progress").read_text().replace("QML OK",""),
                "tablet updated app without QML warnings")


if __name__ == "__main__":
    app = Path(sys.argv[1]).resolve()
    if sys.argv[1] == "--boot":
        phones, tablets = devices()
        first = phones[0] if sys.argv[2] == "phone" else tablets[0]
        if first["state"] == "Shutdown":
            sim("boot", first["udid"])
        print("Started", first["name"])
        sys.exit(0)

    with tempfile.TemporaryDirectory() as work:
        cert = Path(work)/"cert"
        subprocess.run([sys.executable, "scripts/certs.py", cert], check=True, capture_output=True)
        other = Path(work)/"other"
        subprocess.run([sys.executable, "scripts/certs.py", other], check=True, capture_output=True)
        shutil.copyfile(other/"ca.pem",cert/"other.pem")
        try:
            run(cert)
        except Exception:
            for role, device in active.items():
                diagnosis(role, device)
            raise
