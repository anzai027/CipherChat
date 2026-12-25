"""按仓库外的地址和根证书核对线上服务。"""
import ipaddress
import json
import socket
import ssl
import sys
from pathlib import Path


def check(folder):
    site = json.loads((folder / "azure.local.json").read_text(encoding="utf-8-sig"))
    host = str(ipaddress.IPv4Address(site["Address"]))
    if site["Port"] != 18443:
        raise ValueError("Unexpected port")
    context = ssl.create_default_context(cafile=str(folder / "ca.pem"))
    context.minimum_version = ssl.TLSVersion.TLSv1_3
    leaf = ssl.PEM_cert_to_DER_cert((folder / "server.pem").read_text(encoding="ascii"))
    with socket.create_connection((host, site["Port"]), timeout=8) as connection:
        with context.wrap_socket(connection, server_hostname=host) as session:
            if session.getpeercert(True) != leaf:
                raise ValueError("Unexpected server certificate")
            print(session.version(), "verified peer, expected certificate, expires", session.getpeercert()["notAfter"])


if __name__ == "__main__":
    try:
        check(Path(sys.argv[1]))
    except (OSError, ValueError, KeyError, IndexError) as error:
        sys.exit(f"TLS check failed ({type(error).__name__})")
