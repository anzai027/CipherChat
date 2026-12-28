"""只接受独立的 arm64 真机应用，拒绝模拟器、嵌入签名和额外能力。"""
from pathlib import Path
import hashlib
import plistlib
import stat
import struct
import sys
import zipfile

bundle = "org.cipherchat.mobile"
prefix = "Payload/CipherChat.app/"
resources = {"CipherChat", "Info.plist", "PkgInfo", "Assets.car", "AppIcon60x60@2x.png", "AppIcon76x76@2x~ipad.png"}
orientations = {"UIInterfaceOrientation"+mode for mode in ("Portrait", "PortraitUpsideDown",
                                                           "LandscapeLeft", "LandscapeRight")}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(info, code):
    require(info["CFBundleIdentifier"] == bundle and info["CFBundleExecutable"] == "CipherChat", "bundle")
    require(info["CFBundleSupportedPlatforms"] == ["iPhoneOS"] and info["DTPlatformName"] == "iphoneos", "sdk")
    require(set(info["UIDeviceFamily"]) == {1, 2}, "devices")
    require(info["CFBundlePackageType"] == "APPL" and info.get("CFBundleVersion"), "version")
    require(not any(info.get(k) for k in ("UIBackgroundModes", "UIFileSharingEnabled", "UIRequiresFullScreen",
                                          "NSAppTransportSecurity", "LSSupportsOpeningDocumentsInPlace")), "capabilities")
    require(info.get("UIRequiredDeviceCapabilities") == ["arm64"], "unexpected device capability")
    require(set(info.get("UISupportedInterfaceOrientations", [])) == orientations, "tablet orientations")
    require("UILaunchScreen" in info and info.get("LSRequiresIPhoneOS") is True, "launch")
    require(info.get("NSFaceIDUsageDescription") and info.get("NSLocalNetworkUsageDescription"), "privacy prompt")
    for name in ("CFBundleIcons", "CFBundleIcons~ipad"):
        icon = info.get(name, {}).get("CFBundlePrimaryIcon", {})
        require(icon.get("CFBundleIconName") == "AppIcon" and icon.get("CFBundleIconFiles"), "missing icon")
    require(info.get("MinimumOSVersion") in ("18.0", "18.0.0"), "deployment target")
    require(len(code) >= 32, "incomplete header")
    # 无签名包不应包含模拟器的控制、计时和测试账号入口。
    hooks = (b"CIPHERCHAT_CASE", b"SIMULATOR1.org.cipherchat", b"SIMCTL_CHILD_", b"test-account.vault",
             b"Checks/metrics.jsonl", b"CipherChat.UI.Measure", b"XCTest.framework", b"server.key",
             b"partner-code.png", b"phone-identity", b"Checks/contrast", b"phone-resume-upgrade",
             b"bridgeClock", b"tablet-controls-upgrade", b"tablet-speed-upgrade", b"tablet-drop", b"drop.trail")
    require(not any(marker in code for marker in hooks), "simulator hooks")
    magic, cpu, _, kind, count, size, _, _ = struct.unpack_from("<8I", code)
    require((magic, cpu, kind) == (0xfeedfacf, 0x100000c, 2), "arm64 executable required")
    require(0 < count <= 4096 and 32+size <= len(code), "header")
    pos = 32
    platforms = []
    for _ in range(count):
        require(pos+8 <= 32+size, "incomplete command")
        cmd, span = struct.unpack_from("<II", code, pos)
        require(span >= 8 and span % 8 == 0 and pos+span <= 32+size, "command")
        require(cmd != 0x1d, "existing signature")
        if cmd == 0x32:
            require(span >= 24, "LC_BUILD_VERSION")
            platform, minimum, sdk, tools = struct.unpack_from("<4I", code, pos+8)
            require(minimum == 18 << 16 and sdk >= minimum and span == 24+8*tools, "build metadata")
            platforms.append(platform)
        if cmd in (0x21, 0x2c):
            require(span >= 20 and struct.unpack_from("<I", code, pos+16)[0] == 0, "encrypted binary")
        pos += span
    require(pos == 32+size and platforms == [2], "not PLATFORM_IOS")


def allowed(name):
    # 每次新增资源时都要复核个人版归档清单。
    return name.startswith(prefix) and name[len(prefix):] in resources


def check(file):
    with zipfile.ZipFile(file) as archive:
        names = archive.namelist()
        require(len(names) == len(set(x.casefold() for x in names)) and all(map(allowed, names)), "package contents")
        require(all(not stat.S_ISLNK(item.external_attr >> 16) for item in archive.infolist()), "link")
        require(sum(item.file_size for item in archive.infolist()) <= 512*1024*1024, "package too large")
        require({prefix+name for name in resources} == set(names), "resources")
        require(not archive.testzip(), "crc")
        require(archive.getinfo(prefix+"CipherChat").external_attr >> 16 & stat.S_IXUSR, "permissions")
        verify(plistlib.loads(archive.read(prefix+"Info.plist")), archive.read(prefix+"CipherChat"))
    print("PASS iphoneos arm64, iPhone + iPad, unsigned, stable identifier, Payload and CRC")


def pack(app, dest):
    require(app.name == "CipherChat.app" and not app.is_symlink(), "app")
    items = sorted(app.rglob("*"))
    for item in items:
        require(not item.is_symlink() and allowed(prefix+item.relative_to(app).as_posix()), "unexpected file "+item.name)
    verify(plistlib.loads((app/"Info.plist").read_bytes()), (app/"CipherChat").read_bytes())
    temp = dest.with_suffix(".partial")
    with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED) as archive:
        for item in items:
            if item.is_file():
                archive.write(item, prefix+item.relative_to(app).as_posix())
    check(temp)
    temp.replace(dest)
    digest = hashlib.sha256(dest.read_bytes()).hexdigest()
    dest.with_suffix(".ipa.sha256").write_text(f"{digest}  {dest.name}\n")
    print(digest, dest.name)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        check(Path(sys.argv[1]))
    else:
        pack(Path(sys.argv[1]), Path(sys.argv[2]))
