"""使用 XCTest 操作前台真实应用，导出指定截图、测量结果及运行日志。"""
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from rotate import derived, prepare


def allowed(role, name):
    if role == "account":
        return name in {"registered", "signed-out", "returned"}
    if role == "lock":
        return name in {"form", "locked", "reopened"}
    return True


def collect(bundle, role, evidence):
    with tempfile.TemporaryDirectory() as temp:
        target = Path(temp)/"attachments"
        result = subprocess.run(["xcrun", "xcresulttool", "export", "attachments", "--path", bundle,
                                 "--output-path", target], capture_output=True, text=True, timeout=90)
        if result.returncode:
            raise RuntimeError("xcresulttool export: "+result.stderr[:320])
        index = json.loads((target/"manifest.json").read_text())
        names = []
        for case in index:
            for item in case.get("attachments", []):
                label = item.get("suggestedHumanReadableName", "")
                match = re.match(r"View-([a-z-]+)", label)
                if not match:
                    continue
                name = match[1].rstrip("-")
                if not allowed(role, name):
                    continue
                file = target/Path(item["exportedFileName"]).name
                if len(name) > 60 or file.read_bytes()[:8] != b"\x89PNG\r\n\x1a\n":
                    raise RuntimeError("unexpected screenshot")
                destination = evidence/(role+"-ui-"+name+".png")
                if destination.exists():
                    raise RuntimeError("repeated screenshot name: "+name)
                shutil.copyfile(file, destination)
                names.append(name)
        print("XCTest captures", names, flush=True)
        return set(names)


def summary(lines):
    # 账号用例不保留键盘操作、元素快照或原始输入。
    selected = []
    for raw in lines:
        line = raw.strip()
        if re.fullmatch(r"Test Case '-\[Turn\.(Native testAccount|Native testPasscode|TranscriptTests testPasswordEntry)\]' (started|passed|failed)( \([0-9.]+ seconds\))?\.", line):
            selected.append(line)
        elif re.fullmatch(r"\*\* TEST (EXECUTE )?(SUCCEEDED|FAILED) \*\*", line):
            selected.append(line)
        elif re.fullmatch(r"Executed \d+ tests?, with \d+ failures? \(\d+ unexpected\) in [0-9.]+ \([0-9.]+\) seconds", line):
            selected.append(line)
        elif re.search(r"Turn\.swift:\d+: error: ", line):
            selected.append(re.search(r"Turn\.swift:\d+: error: ", line).group(0)+"assertion failed")
    return selected


def test(client, cases, required, name=None):
    label = name or client.role
    evidence = Path("evidence")
    plans = list((derived/"Build/Products").glob("Turn*.xctestrun"))
    if len(plans) != 1:
        raise RuntimeError("Expected an XCTest bundle")
    result = derived/(label+".xcresult")
    args = ["xcodebuild", "test-without-building", "-xctestrun", plans[0],
            "-destination", "platform=iOS Simulator,id="+client.device, "-parallel-testing-enabled", "NO",
            "-resultBundlePath", result]
    args.extend("-only-testing:Turn/"+case for case in cases)
    log = evidence/(label+"-xctest.log")
    private = label in ("account", "lock")
    if (("Native/testAccount" in cases) != (label == "account") or
            ("Native/testPasscode" in cases) != (label == "lock")):
        raise ValueError("each credential test requires a separate protected report")
    with (tempfile.TemporaryFile(mode="w+", encoding="utf8", errors="replace") if private else log.open("w")) as stream:
        command = subprocess.run(args, text=True, stdout=stream, stderr=subprocess.STDOUT, timeout=450)
        if private:
            stream.seek(0)
            log.write_text("\n".join(summary(stream))+"\n")
    lines = log.read_text(errors="replace").splitlines()
    for line in lines:
        if any(marker in line for marker in ("Test Case", "measured [", "error:", "Executed ", "TEST ", "failed")):
            print(line[:520], flush=True)
    captures = collect(result, label, evidence)
    if command.returncode or not any(re.search(r"\*\* TEST.*SUCCEEDED \*\*", line) for line in lines):
        raise RuntimeError("XCTest failed, see "+log.name)
    if not set(required).issubset(captures):
        raise RuntimeError("Missing captures: "+str(set(required)-captures))
    print("PASS XCTest", label, " ".join(cases), flush=True)
