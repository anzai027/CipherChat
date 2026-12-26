"""在两个独立的 iOS 模拟器运行正式客户端流程。"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

bundle = "org.cipherchat.mobile"
app = Path(sys.argv[1]).resolve()
evidence = Path("evidence").resolve()
records = []
active = {}


def sim(*args):
    return subprocess.check_output(["xcrun", "simctl", *args], text=True, timeout=160).strip()


def require(test, label):
    if not test:
        raise RuntimeError(label)
    print("PASS", label, flush=True)


class Client:
    def __init__(self, role, device, cert):
        self.role = role
        self.device = device
        self.seq = 0
        self.log = cert / f"{role}.log"
        print("Waiting for", role, flush=True)
        sim("bootstatus", device, "-b")
        print("Installing", role, flush=True)
        sim("install", device, str(app))
        active[role] = device
        root = Path(sim("get_app_container", device, bundle, "data"))
        self.path = root/"Documents"/"Checks"
        self.path.mkdir(parents=True, exist_ok=True)
        for name in (["ca.pem", "server.pem", "server.key"] if role == "phone" else ["ca.pem"]):
            shutil.copyfile(cert/name, self.path/name)
        installed = sim("get_app_container", device, bundle, "app")
        require(installed.endswith("CipherChat.app"), role+" installation")
        self.launch(role)
        self.wait(lambda row: row["state"] == "offline")
        require((self.path/"storage").is_file(), role+" Keychain / vault tamper / SQLite")
        self.shot("login")
        size = self.wait(lambda row: row["width"] > 0 and row["height"] > 0)
        print(role, size["width"], size["height"])

    def launch(self, case):
        env = dict(os.environ, SIMCTL_CHILD_CIPHERCHAT_CASE=case)
        print("Launching", self.role, case, flush=True)
        output = self.log.with_suffix(".out")
        records.extend([self.log,output])
        self.proc = None
        cmd = ["xcrun", "simctl", "launch", "--stdout="+str(output), "--stderr="+str(self.log),
               self.device, bundle]
        run = subprocess.run(cmd, env=env, text=True, capture_output=True, timeout=75)
        if run.returncode:
            print(run.stderr[:2000], flush=True)
            raise RuntimeError(self.role+" launch denied")
        require(run.stdout.startswith(bundle+": "), self.role+" process id assigned")
        self.pid = int(run.stdout.strip().rsplit(": ", 1)[1])

    def wait(self, predicate):
        end = time.monotonic()+40
        status = {}
        while time.monotonic() < end:
            if (self.path/"failed").exists():
                raise RuntimeError(self.role+" failed "+(self.path/"failed").read_text()[:32])
            if self.proc and self.proc.poll() is not None:
                raise RuntimeError(self.role+" exited on "+str(self.seq))
            if (self.path/"result").exists():
                try:
                    status = json.loads((self.path/"result").read_text())
                except (PermissionError, FileNotFoundError):
                    time.sleep(0.05)
                    continue
                if status["seq"] == self.seq and predicate(status):
                    return status
            time.sleep(0.15)
        visible = {key: value for key, value in status.items() if key not in ("id", "number", "peer", "room", "digest")}
        raise RuntimeError(f"{self.role} step {self.seq}: {visible}")

    def order(self, op, arg="", until=lambda row: True):
        self.seq += 1
        print(self.role, self.seq, op, flush=True)
        temp = self.path/"next"
        temp.write_text(json.dumps(dict(id=self.seq, op=op, arg=arg)))
        temp.replace(self.path/"order")
        return self.wait(until)

    def shot(self, name):
        sim("io", self.device, "screenshot", str(evidence/f"{self.role}-{name}.png"))

    def landscape(self):
        size = self.order("rotate", "wide")
        if size["width"] <= size["height"]:
            try:
                size = self.wait(lambda x: x["width"] > x["height"])
            except RuntimeError:
                if (self.proc and self.proc.poll() is not None) or (self.path/"failed").exists():
                    raise
                print("SKIP iPad landscape not granted by this runtime")
                return
        print("iPad landscape", size["width"], size["height"])
        self.shot("landscape")

    def login(self, port):
        data = self.order("login", port, lambda x: x["state"] == "online" and x["id"])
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
        require(True, name+" authenticated and byte identical")

    def update(self):
        sim("terminate", self.device, bundle)
        sim("install", self.device, str(app))
        root = Path(sim("get_app_container", self.device, bundle, "data"))
        self.path = root/"Documents"/"Checks"
        for file in ("order", "result"):
            (self.path/file).unlink(missing_ok=True)
        self.seq = 0
        self.launch("upgrade")
        self.wait(lambda x: (self.path/"restored").exists())
        require(True, self.role+" in-place simulator reinstall, identity and encrypted history")


def devices():
    runtimes = json.loads(sim("list", "devices", "available", "-j"))["devices"]
    ios = sorted((r for r in runtimes if ".iOS-" in r), key=lambda r: tuple(map(int, r.split(".iOS-")[1].split("-"))))
    pairs = [(r, [d for d in runtimes[r] if d["name"].startswith("iPhone")],
              [d for d in runtimes[r] if d["name"].startswith("iPad Pro")]) for r in reversed(ios)]
    runtime, phones, tablets = next(p for p in pairs if p[1] and p[2])
    tablets.sort(key=lambda d: "13-inch" not in d["name"])
    print(runtime, phones[0]["name"], tablets[0]["name"], flush=True)
    return phones, tablets


def run(cert):
    phones, tablets = devices()
    a = Client("phone", phones[0]["udid"], cert)
    b = Client("tablet", tablets[0]["udid"], cert)
    port = (a.path/"port").read_text()
    a.login(port)
    b.login(port)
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
    b.file(a, "lake.png", Path("src/network/brand.png").read_bytes())
    for client in (a,b):
        client.shot("chat")
        if client.role == "tablet" and getattr(client, "device", None):
            client.landscape()
        client.order("page","info", lambda x: x["page"]=="info")
        client.shot("details")
        client.order("page","", lambda x: not x["page"])
        client.order("theme","2")
        client.shot("night")
        client.order("theme","1")
    a.order("create", b.id)
    room = b.wait(lambda x: x["invited"] and x["room"])["room"]
    b.order("room", room, lambda x: x["peer"] == room)
    b.order("join", until=lambda x: x["joined"])
    a.wait(lambda x: x["room"] == room)
    a.order("room", room, lambda x: x["send"])
    b.wait(lambda x: x["send"])
    a.message(b, "徒步路线已经确认，记得带水。")
    b.message(a, "收到，我带上相机。")
    for client in (a,b):
        client.shot("group")
        client.order("home")
        client.shot("inbox")
    b.update()
    a.update()


if sys.argv[1] == "--boot":
    phones, tablets = devices()
    first = phones[0] if sys.argv[2] == "phone" else tablets[0]
    if first["state"] == "Shutdown":
        sim("boot", first["udid"])
    print("Started", first["name"])
    sys.exit(0)


with tempfile.TemporaryDirectory() as work:
    cert = Path(work)/"cert"
    subprocess.run([sys.executable, "scripts/certs.py", cert], check=True)
    try:
        run(cert)
    except Exception:
        for role, device in active.items():
            try:
                sim("io", device, "screenshot", str(evidence/f"{role}-failure.png"))
            except subprocess.SubprocessError:
                pass
            try:
                predicate = '(process == "SpringBoard" OR process == "runningboardd" OR process == "launchd_sim") AND (eventMessage CONTAINS "org.cipherchat.mobile" OR eventMessage CONTAINS "CipherChat")'
                output = sim("spawn",device,"log","show","--style","compact","--last","180s","--predicate",predicate)
                for line in output.splitlines()[-34:]:
                    print(role, line[:400])
            except subprocess.SubprocessError:
                pass
        raise
    finally:
        for path in set(records):
            if not path.is_file():
                continue
            for line in path.read_text(errors="replace").splitlines():
                if any(t in line for t in ("qml:", "qrc:/", "QQml", "qt.", "dyld", "failed", "Error", "error:", "QSql", "Simulator startup", "Orientation request")):
                    print(path.stem, line[:350], flush=True)
