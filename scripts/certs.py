"""生成本地测试证书，只向新目录写入文件。"""
import argparse
from pathlib import Path
import subprocess
import ipaddress
import re

parser = argparse.ArgumentParser()
parser.add_argument("directory", type=Path)
parser.add_argument("--dns", default="localhost")
parser.add_argument("--ip", type=ipaddress.ip_address, default=ipaddress.ip_address("127.0.0.1"))
args = parser.parse_args()
if not re.fullmatch(r"[A-Za-z0-9.-]{1,253}", args.dns):
    parser.error("invalid DNS name")
args.directory.mkdir(parents=True, exist_ok=False)

(args.directory / "req.cnf").write_text("[req]\ndistinguished_name=dn\n[dn]\n")
def run(*args_):
    subprocess.run(["openssl", *args_], cwd=args.directory, check=True)

run("req", "-config", "req.cnf", "-x509", "-newkey", "rsa:3072", "-nodes", "-days", "7", "-sha256",
    "-subj", "/CN=CipherChat Local Test CA", "-keyout", "ca.key", "-out", "ca.pem",
    "-addext", "basicConstraints=critical,CA:TRUE,pathlen:0",
    "-addext", "keyUsage=critical,keyCertSign,cRLSign")
run("req", "-config", "req.cnf", "-new", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=" + args.dns,
    "-keyout", "server.key", "-out", "server.csr")
ext = args.directory / "server.ext"
ext.write_text(f"subjectAltName=DNS:{args.dns},IP:{args.ip}\nbasicConstraints=critical,CA:FALSE\n"
               "extendedKeyUsage=serverAuth\nkeyUsage=critical,digitalSignature\n")
run("x509", "-req", "-in", "server.csr", "-CA", "ca.pem", "-CAkey", "ca.key",
    "-CAcreateserial", "-days", "6", "-sha256", "-extfile", ext.name, "-out", "server.pem")
run("verify", "-CAfile", "ca.pem", "-purpose", "sslserver", "-verify_hostname", args.dns, "server.pem")
run("verify", "-CAfile", "ca.pem", "-verify_ip", str(args.ip), "server.pem")
