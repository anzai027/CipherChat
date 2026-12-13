"""Exercise two locally built Signal bridges without writing snapshots."""
import ctypes as c
import json
import sys
import uuid
from contextlib import ExitStack
from pathlib import Path


class Buffer(c.Structure):
    _fields_ = [("data", c.c_void_p), ("size", c.c_size_t)]


def device(stack, lib):
    handle = c.c_void_p()
    if lib.cc_create(0, c.byref(handle)):
        raise RuntimeError("create")
    stack.callback(lib.cc_destroy, handle)

    def call(op, data=b""):
        result = Buffer()
        status = lib.cc_call(handle, op, data, c.c_size_t(len(data)), c.byref(result))
        if status:
            raise RuntimeError((op, status))
        try:
            return c.string_at(result.data, result.size) if result.size else b""
        finally:
            lib.cc_release(c.byref(result))
    return call


def check(old, new):
    if old._handle == new._handle or not __debug__:
        raise RuntimeError("two distinct builds and assertions required")
    with ExitStack() as stack:
        alice, bob = device(stack, old), device(stack, old)
        endpoints = [dict(account=str(uuid.uuid4()), device=i) for i in (1, 2)]
        alice(9, json.dumps(endpoints).encode())
        bob(9, json.dumps(endpoints[::-1]).encode())
        alice(3, bob(1))
        bob(3, alice(1))
        alice(4, bob(11))
        assert bob(6, alice(5, b"one")) == b"one"
        assert alice(6, bob(5, b"two")) == b"two"
        before = bob(7)
        assert "retired" not in json.loads(before)
        upgraded = device(stack, new)
        upgraded(8, before)
        assert upgraded(1) == bob(1) and upgraded(10) == alice(10)
        assert upgraded(6, alice(5, b"three")) == b"three"
        assert alice(6, upgraded(5, b"four")) == b"four"
        assert upgraded(17, alice_scan(stack, new, alice)) == b""
        broken = device(stack, new)
        try:
            broken(8, before[:-12])
        except RuntimeError:
            print("PASS legacy migration, identity, fingerprint, session, QR, corrupt input")
        else:
            raise RuntimeError("truncated snapshot accepted")


def alice_scan(stack, new, alice):
    peer = device(stack, new)
    peer(8, alice(7))
    return peer(16)


if __name__ == "__main__":
    check(*(c.CDLL(str(Path(name).resolve())) for name in sys.argv[1:]))
