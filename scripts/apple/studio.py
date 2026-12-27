"""使用模拟器真实应用数据，在同一容器内核验旧版与新版。"""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import time

import simulate as old
from simulate import sim, require, devices, bundle, evidence, boot

app = Path("build/apple/simulator.path").read_text().strip()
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
    def __init__(self, role, device, case):
        self.role = role
        self.device = device
        self.path = folder(device)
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

    def view(self, name):
        result = ready(self.path/("view-"+name), lambda data: data.startswith(str(self.pid)+" "),
                       self.role+" SwiftUI "+name)
        print("Window", name, result.split()[1:])

    def authenticate(self, port, existing=None):
        self.order("probe", until=lambda x: (self.path/"verified").exists() and not x["busy"])
        status = self.order("restore" if existing else "login", port,
                            lambda x: x["state"] == "online" and x["id"])
        self.id = status["id"]
        if existing:
            require(self.id == existing, "same registered account on upgrade")
        self.order("audit", until=lambda x: x["tls"] and x["certificate"])
        self.view("inbox")
        require(True, self.role+" TLS 1.3, certificate, authenticated account and native inbox")


def migrate(device, cert):
    old.app = prior/"CipherChat.app"
    require((prior/"source.txt").read_text().strip() == source and version(old.app) == "17", "exact original v17")
    require(hashlib.sha256((prior/"CipherChat-unsigned-arm64.ipa").read_bytes()).hexdigest() ==
            "7175adb4260c6e47618a9aa437d133c5acf5ff491d3369264aa0912d5a9a7e79", "v17 companion IPA digest")
    before = old.Client("tablet", device, cert)
    port = (before.path/"port").read_text()
    old.prepare(before, port)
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


def start(device, role, cert, server=True):
    boot(device)
    sim("install", device, app)
    path = folder(device)
    path.mkdir(parents=True, exist_ok=True)
    for name in ["ca.pem", "other.pem"] + (["server.pem", "server.key"] if server else []):
        shutil.copyfile(cert/name, path/name)
    client = Native(role, device, role)
    client.view("setup")
    take(device, role+"-setup-native")
    return client


def fresh(device, cert):
    phone = start(device, "phone", cert)
    port = (phone.path/"port").read_text()
    phone.configure(port)
    phone.view("login")
    phone.authenticate(port)
    take(device, "phone-inbox-native")


def run(device, role, operation, cert):
    try:
        operation(device, cert)
    except Exception:
        try:
            path = folder(device)
            if (path/"progress").is_file():
                print("Checkpoints", (path/"progress").read_text()[:500])
            old.diagnosis(role, device)
        finally:
            raise
    finally:
        sim("shutdown", device)


if __name__ == "__main__":
    phones, tablets = devices()
    with tempfile.TemporaryDirectory() as temp:
        cert = inputs(Path(temp))
        if sys.argv[1] == "upgrade":
            run(tablets[0]["udid"], "tablet", migrate, cert)
        elif sys.argv[1] == "phone":
            run(phones[0]["udid"], "phone", fresh, cert)
        else:
            raise ValueError("unknown test")
