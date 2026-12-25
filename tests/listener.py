"""用隔离证书检查服务端的监听范围和 TLS。"""
import os
import re
import socket
import ssl
import subprocess
import sys
import tempfile
from pathlib import Path


def check(server, root, ip):
    cert = root / "cert"
    subprocess.run([sys.executable, Path(__file__).parents[1] / "scripts/certs.py",
                    cert, "--ip", ip], check=True, stderr=subprocess.PIPE)
    args = [server, cert / "server.pem", cert / "server.key", "0"]
    env = dict(os.environ, CIPHERCHAT_SERVER_DATA=str(root / "data"))
    env.pop("CIPHERCHAT_BIND", None)
    for bad in ("", "0.0.0.0", "localhost", "::", "224.0.0.1", "255.255.255.255"):
        result = subprocess.run(args, env=dict(env, CIPHERCHAT_BIND=bad), capture_output=True, timeout=8)
        assert result.returncode == 1 and b"Invalid CIPHERCHAT_BIND" in result.stderr
    for bind in (None, ip):
        address = bind or "127.0.0.1"
        if bind:
            env["CIPHERCHAT_BIND"] = bind
        with subprocess.Popen(args, env=env, stdout=subprocess.PIPE) as child:
            try:
                line = child.stdout.readline()
                match = re.search(rb"port (\d+) .*Signal ciphertext routing", line)
                assert match, line
                port = int(match[1])
                ctx = ssl.create_default_context(cafile=str(cert / "ca.pem"))
                ctx.minimum_version = ssl.TLSVersion.TLSv1_3
                with socket.create_connection((address, port), timeout=4) as conn:
                    with ctx.wrap_socket(conn, server_hostname=ip if bind else "localhost") as tls:
                        assert tls.version() == "TLSv1.3"
                try:
                    with socket.create_connection((address, port), timeout=4) as conn:
                        ctx.wrap_socket(conn, server_hostname="wrong.invalid").close()
                    raise AssertionError("wrong hostname accepted")
                except ssl.SSLCertVerificationError:
                    pass
                with socket.socket() as other:
                    other.settimeout(2)
                    assert other.connect_ex(("127.0.0.1" if bind else ip, port)) != 0
            finally:
                child.terminate()
                child.wait(timeout=5)
    assert (root / "data/accounts.sqlite").is_file()
    assert (root / "data/attachments/index.sqlite").is_file()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        check(sys.argv[1], Path(work), "127.0.0.2")
    print("PASS bind, TLS 1.3, hostname rejection, persistent storage")
