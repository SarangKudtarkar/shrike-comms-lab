#!/usr/bin/env python3
"""Talk to the board through shrike_gw.py over TCP (Ethernet path demo).
   shrike_tcp_client.py [--host H] [--port P] ping [text] | version | temp"""
import argparse
import socket
import sys
import time

import shrike_proto as sp


def transact(host, port, cmd, payload=b"", timeout=1.0):
    parser = sp.Parser()
    with socket.create_connection((host, port), timeout=timeout) as s:
        s.sendall(sp.encode(cmd, payload))
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            s.settimeout(max(0.01, deadline - time.monotonic()))
            try:
                data = s.recv(256)
            except socket.timeout:
                break
            for b in data:
                msg = parser.feed(b)
                if msg and msg[0] == (cmd | sp.RESP_FLAG):
                    return msg[1]
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=5055)
    ap.add_argument("command", choices=["ping", "version", "temp"])
    ap.add_argument("text", nargs="?", default="ping")
    a = ap.parse_args()

    if a.command == "ping":
        r = transact(a.host, a.port, sp.CMD_PING, a.text.encode())
    elif a.command == "version":
        r = transact(a.host, a.port, sp.CMD_VERSION)
    else:
        r = transact(a.host, a.port, sp.CMD_TEMP)

    if r is None:
        print(f"FAIL {a.command} timeout")
        return 3
    if r[0] != 0:
        print(f"FAIL {a.command} status={r[0]}")
        return 2
    if a.command == "ping":
        print("OK ping data=" + r[1:].hex())
    elif a.command == "version":
        print("OK version text=" + r[1:].decode(errors="replace"))
    else:
        c = int.from_bytes(r[1:3], "big", signed=True)
        print(f"OK temp centi={c} temp_c={c / 100:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
