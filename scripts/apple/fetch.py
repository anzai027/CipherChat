"""下载并复核构建依赖，缓存命中时也检查摘要。"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import subprocess

root = Path("build/apple/downloads")
qt = "https://download.qt.io/online/qtsdkrepository/mac_x64/"
sub = "https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/"
github = "https://github.com/"
files = [
    (github+"jedisct1/libsodium/releases/download/1.0.22-RELEASE/libsodium-1.0.22.tar.gz",
     "adbdd8f16149e81ac6078a03aca6fc03b592b89ef7b5ed83841c086191be3349"),
    (github+"openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz",
     "809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03"),
    (github+"zxing-cpp/zxing-cpp/archive/refs/tags/v2.3.0.zip",
     "89b70f6175c6347d72bdc72722d643c0f461dc8a0d9bbc4c927a240b32b706f2"),
    (github+"protocolbuffers/protobuf/releases/download/v33.5/protoc-33.5-osx-aarch_64.zip",
     "7084c6482e3bb416a33fe2162ba566711773b842e6953bf6cb181647b9ef57c0"),
    (sub+"qtbase-everywhere-src-6.12.1.tar.xz",
     "cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53"),
]
for line in Path(__file__).with_name("qt.lock").read_text().splitlines():
    tag, digest, name = line.split()
    directory = ("desktop/qt6_6121/qt6_6121/qt.qt6.6121.clang_64" if tag == "mac"
                 else f"ios/qt6_6121/qt6_6121_{tag}/qt.qt6.6121.qtforios.{tag}")
    files.append((qt+directory+"/"+name, digest))


def verify(path, expected):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest() == expected


def fetch(entry):
    url, expected = entry
    path = root / url.split("/")[-1]
    if path.is_file() and verify(path, expected):
        print("cache", path.name, flush=True)
        return
    temp = path.with_suffix(".part")
    subprocess.run(["curl", "--proto", "=https", "--proto-redir", "=https",
                    "-fsSL", "--retry", "3", "--retry-all-errors", "--connect-timeout", "20",
                    "--max-time", "240", url, "-o", temp], check=True)
    if not verify(temp, expected):
        raise ValueError("SHA256 mismatch: "+path.name)
    temp.replace(path)
    print("verified", path.name, flush=True)


if __name__ == "__main__":
    root.mkdir(exist_ok=True, parents=True)
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(fetch, files))
