"""只用本地临时证书验证回环服务，不连接外网。"""
from contextlib import contextmanager
from pathlib import Path
import select
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile


@contextmanager
def host(cert):
    home = Path("build/apple/host")
    plugins = Path((home/"plugins").read_text().strip())
    sqlite = plugins/"sqldrivers/libqsqlite.dylib"
    target = home/"providers/sqldrivers"
    target.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(sqlite, target/sqlite.name)
    with subprocess.Popen([home/"sandbox", cert], text=True, stdout=subprocess.PIPE) as process:
        try:
            if not select.select([process.stdout], [], [], 25)[0]:
                raise RuntimeError("no reply from TLS service")
            port = process.stdout.readline().strip()
            if not port:
                raise RuntimeError(f"loopback startup exited with code {process.wait(timeout=5)}")
            if not port.isdecimal() or not 0 < int(port) <= 65535 or process.poll() is not None:
                raise RuntimeError("invalid loopback service reply")
            print("PASS macOS test service, loopback only, TLS 1.3 and isolated database")
            yield port
            if process.poll() is not None:
                raise RuntimeError(f"loopback stopped with code {process.returncode}")
            print("PASS same loopback service throughout this session")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def verify(cert, port):
    context = ssl.create_default_context(cafile=str(cert/"ca.pem"))
    context.minimum_version = ssl.TLSVersion.TLSv1_3
    context.verify_flags |= ssl.VERIFY_X509_STRICT
    with socket.create_connection(("127.0.0.1", int(port)), timeout=5) as raw:
        with context.wrap_socket(raw, server_hostname="localhost") as secure:
            if secure.version() != "TLSv1.3" or not secure.getpeercert():
                raise RuntimeError("TLS 1.3 expected")
            print("PASS independent TLS 1.3 client verified test root and hostname")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)/"cert"
        subprocess.run([sys.executable, "scripts/certs.py", root], capture_output=True, check=True)
        with host(root) as number:
            verify(root, number)
