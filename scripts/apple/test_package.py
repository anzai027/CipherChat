"""检查打包器拒绝条件和模拟器原图尺寸，不代替真机验收。"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from exercise import summary, allowed as screenshot
from links import check
from rotate import geometry
from package import allowed, bundle, orientations, prefix, resources, verify


def binary(platform=2, cpu=0x100000c, signature=False, crypt=0, minimum=18):
    version = struct.pack("<6I", 0x32, 24, platform, minimum << 16, 26 << 16, 0)
    flags = struct.pack("<6I", 0x2c, 24, 0, 0, crypt, 0)
    sign = struct.pack("<4I", 0x1d, 16, 0, 0) if signature else b""
    body = version + flags + sign
    return struct.pack("<8I", 0xfeedfacf, cpu, 0, 2, 2+int(signature), len(body), 0, 0) + body


info = dict(CFBundleIdentifier=bundle, CFBundleExecutable="CipherChat", CFBundleSupportedPlatforms=["iPhoneOS"],
            DTPlatformName="iphoneos", UIDeviceFamily=[1, 2], CFBundlePackageType="APPL", CFBundleVersion="1",
            MinimumOSVersion="18.0", UIRequiredDeviceCapabilities=["arm64"],
            UISupportedInterfaceOrientations=sorted(orientations), UILaunchScreen={}, LSRequiresIPhoneOS=True,
            NSFaceIDUsageDescription="test", NSLocalNetworkUsageDescription="test")
for key in ("CFBundleIcons", "CFBundleIcons~ipad"):
    info[key] = {"CFBundlePrimaryIcon": {"CFBundleIconName": "AppIcon", "CFBundleIconFiles": ["AppIcon"]}}


class Package(unittest.TestCase):
    def test_libraries(self):
        title = "/Users/runner/work/CipherChat.app/CipherChat:\n"
        line = " (compatibility version 1.0.0, current version 1.0.0)"
        self.assertEqual(check(title+"/usr/lib/libSystem.B.dylib"+line), 1)
        for path in ("@rpath/libQt", "/Users/runner/kit", "/opt/homebrew/library", "/usr/lib/../fake"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                check(title+path+line)

    def test_device_header(self):
        verify(info, binary())
        self.assertTrue(allowed(prefix+"Info.plist"))

    def test_arm_simulator(self):
        with self.assertRaisesRegex(ValueError, "PLATFORM_IOS"):
            verify(info, binary(platform=7))

    def test_other_targets(self):
        for code in (binary(cpu=0x1000007), binary(platform=1), binary(platform=6), binary(minimum=17)):
            with self.subTest(header=code[:16]), self.assertRaises(ValueError):
                verify(info, code)

    def test_signed_or_encrypted(self):
        for code in (binary(signature=True), binary(crypt=1)):
            with self.assertRaises(ValueError):
                verify(info, code)

    def test_metadata(self):
        for key, value in dict(CFBundleIdentifier="org.changed", CFBundleSupportedPlatforms=["iPhoneSimulator"],
                               DTPlatformName="iphonesimulator", UIDeviceFamily=[1], UIBackgroundModes=["remote-notification"],
                               UIFileSharingEnabled=True, UIRequiresFullScreen=True, CFBundleVersion="",
                               NSAppTransportSecurity={"NSAllowsArbitraryLoads": True}).items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify(info | {key: value}, binary())

    def test_truncation(self):
        for end in (0, 8, 31, 32, -8, -1):
            with self.subTest(end=end), self.assertRaises(ValueError):
                verify(info, binary()[:end])

    def test_test_hooks(self):
        with self.assertRaisesRegex(ValueError, "simulator hooks"):
            verify(info, binary()+b"CIPHERCHAT_CASE")

    def test_simulator_residue(self):
        for marker in (b"SIMCTL_CHILD_", b"test-account.vault", b"Checks/metrics.jsonl",
                       b"CipherChat.UI.Measure", b"XCTest.framework", b"server.key",
                       b"partner-code.png", b"phone-identity", b"Checks/contrast", b"phone-resume-upgrade",
                       b"bridgeClock", b"tablet-controls-upgrade", b"tablet-speed-upgrade", b"tablet-drop", b"drop.trail"):
            with self.subTest(marker=marker), self.assertRaisesRegex(ValueError, "simulator hooks"):
                verify(info, binary()+marker)

    def test_capabilities(self):
        for key, bad in [("UIRequiredDeviceCapabilities", ["arm64", "telephony"]),
                         ("UISupportedInterfaceOrientations", ["UIInterfaceOrientationPortrait"]),
                         ("CFBundleIcons~ipad", {}), ("CFBundleIcons", {}), ("NSFaceIDUsageDescription", ""),
                         ("NSLocalNetworkUsageDescription", ""), ("LSRequiresIPhoneOS", False)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify(info | {key: bad}, binary())

    def test_resources(self):
        for path in resources:
            self.assertTrue(allowed(prefix+path))
        for path in ["Identity", ".env", "Documents/history", "Info.Plist", "Provisioning.profile", "test.log"]:
            self.assertFalse(allowed(prefix+path))

    def test_files(self):
        for path in ("_CodeSignature/CodeResources", "embedded.mobileprovision", "PlugIns/Service.appex",
                     "Frameworks/Kit", "signing.key", "user.vault", "a/../cert", "a\\file", "/absolute",
                     "shadow.app/file", "Keys.p12", "vault.sqlite", "test.entitlements", "keys.pem"):
            with self.subTest(path=path):
                self.assertFalse(allowed(prefix+path))
        self.assertFalse(allowed("Payload/Other.app/CipherChat"))


class Privacy(unittest.TestCase):
    def test_account_log(self):
        passed = "Test Case '-[Turn.Native testAccount]' passed (21.34 seconds)."
        result = "** TEST EXECUTE SUCCEEDED **"
        failure = "Turn.swift:455: error: "
        events = ["Type text into \"account.password\" SecureTextField", passed, "Keyboard", "Typed: private",
                  "/work/Turn.swift:455: error: -[Turn.Native testAccount] : private",
                  result + " private", result, "Input", "Test Case '-[Turn.private]' started."]
        self.assertEqual(summary(events), [passed, failure + "assertion failed", result])

    def test_account_screens(self):
        for name in ("registered", "signed-out", "returned"):
            self.assertTrue(screenshot("account", name))
        for name in ("account-pass-failure", "registered-failure", "input", "quickpath", "keyboard-keys"):
            self.assertFalse(screenshot("account", name))
        self.assertTrue(screenshot("phone", "keyboard"))
        self.assertTrue(screenshot("lock", "form"))
        self.assertTrue(screenshot("lock", "locked"))
        self.assertTrue(screenshot("lock", "reopened"))
        self.assertFalse(screenshot("lock", "pin-input"))
        self.assertFalse(screenshot("lock", "pin-save-failure"))
        self.assertFalse(screenshot("account", "reopened"))


class Orientation(unittest.TestCase):
    def test_landscape(self):
        self.assertEqual(geometry(1210,834,2420,1668), "landscape")

    def test_panel(self):
        self.assertEqual(geometry(1210,834,1668,2420), "portrait display buffer")

    def test_invalid(self):
        for size in [(834,1210,1668,2420), (1210,834,1668,2400), (1024,768,2048,1536), (1210,834,0,0)]:
            with self.subTest(size=size), self.assertRaises(RuntimeError):
                geometry(*size)


if __name__ == "__main__":
    unittest.main()
