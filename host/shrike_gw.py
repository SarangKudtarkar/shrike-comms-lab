#!/usr/bin/env python3
"""TCP gateway: exposes the board's serial link on an Ethernet/TCP port.

Any number of TCP clients can connect; bytes from a client go to the serial
port, bytes from the serial port go to all clients. The protocol is unchanged,
so the same frames work over USB, a pty or the network.
"""
import argparse
import os
import selectors
import socket
import sys
import tty


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--serial", default="/dev/ttyACM0")
    ap.add_argument("--bind", default="127.0.0.1")
    ap.add_argument("--listen-port", type=int, default=5055)
    args = ap.parse_args()

    fd = os.open(args.serial, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    tty.setraw(fd)

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((args.bind, args.listen_port))
    srv.listen(4)
    srv.setblocking(False)

    sel = selectors.DefaultSelector()
    sel.register(fd, selectors.EVENT_READ, "serial")
    sel.register(srv, selectors.EVENT_READ, "accept")
    clients = []
    print(f"gateway: {args.serial} <-> tcp://{args.bind}:{args.listen_port}", flush=True)

    try:
        while True:
            for key, _ in sel.select():
                kind = key.data
                if kind == "accept":
                    conn, addr = srv.accept()
                    conn.setblocking(False)
                    sel.register(conn, selectors.EVENT_READ, "client")
                    clients.append(conn)
                elif kind == "serial":
                    try:
                        data = os.read(fd, 256)
                    except BlockingIOError:
                        continue
                    for c in list(clients):
                        try:
                            c.sendall(data)
                        except OSError:
                            sel.unregister(c)
                            clients.remove(c)
                            c.close()
                else:
                    c = key.fileobj
                    try:
                        data = c.recv(256)
                    except BlockingIOError:
                        continue
                    except OSError:
                        data = b""
                    if not data:
                        sel.unregister(c)
                        clients.remove(c)
                        c.close()
                    else:
                        os.write(fd, data)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
