"""只接受 otool 实际列出的系统动态库。"""
from pathlib import Path
import sys


def check(report):
    lines = report.splitlines()
    if len(lines) < 2 or not lines[0].endswith("/CipherChat:"):
        raise ValueError("Missing executable header")
    for row in lines[1:]:
        path, sep, _ = row.strip().partition(" (compatibility version ")
        if not sep or not path.startswith(("/System/Library/", "/usr/lib/")) or ".." in path.split("/"):
            raise ValueError("Unexpected dependency: "+path)
    return len(lines)-1


if __name__ == "__main__":
    print("PASS system dynamic libraries:", check(Path(sys.argv[1]).read_text()))
