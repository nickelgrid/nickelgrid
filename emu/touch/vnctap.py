#!/usr/bin/env python3
"""Minimal VNC client for scripted input: tap, swipe or type on the emulated Kobo.

  vnctap.py tap X Y
  vnctap.py swipe X1 Y1 X2 Y2 [steps]
  vnctap.py key KEYSYM_HEX           e.g. ff0d for Return
  vnctap.py text "hello"

Coordinates are screen pixels (1072x1448 portrait). Talks RFB 3.8 with no auth
to localhost:$KOBO_VNC_PORT (default 5900).
"""
import os
import socket
import struct
import sys
import time


def connect(port):
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    s.recv(12)                       # server version
    s.sendall(b"RFB 003.008\n")
    n = s.recv(1)[0]
    types = s.recv(n)
    if 1 not in types:
        raise SystemExit("server requires auth")
    s.sendall(b"\x01")               # security: none
    if struct.unpack(">I", s.recv(4))[0] != 0:
        raise SystemExit("security handshake failed")
    s.sendall(b"\x01")               # ClientInit: shared
    hdr = s.recv(24)
    name_len = struct.unpack(">I", hdr[20:24])[0]
    s.recv(name_len)
    return s


def pointer(s, x, y, mask):
    s.sendall(struct.pack(">BBHH", 5, mask, x, y))


def key(s, keysym, down):
    s.sendall(struct.pack(">BBxxI", 4, 1 if down else 0, keysym))


def main(argv):
    port = int(os.environ.get("KOBO_VNC_PORT", "5900"))
    s = connect(port)
    cmd = argv[1]
    if cmd == "tap":
        x, y = int(argv[2]), int(argv[3])
        pointer(s, x, y, 0)
        pointer(s, x, y, 1)
        time.sleep(0.15)
        pointer(s, x, y, 0)
    elif cmd == "swipe":
        x1, y1, x2, y2 = map(int, argv[2:6])
        steps = int(argv[6]) if len(argv) > 6 else 12
        pointer(s, x1, y1, 1)
        for i in range(1, steps + 1):
            time.sleep(0.03)
            pointer(s, x1 + (x2 - x1) * i // steps, y1 + (y2 - y1) * i // steps, 1)
        pointer(s, x2, y2, 0)
    elif cmd == "key":
        ks = int(argv[2], 16)
        key(s, ks, True)
        key(s, ks, False)
    elif cmd == "text":
        for ch in argv[2]:
            key(s, ord(ch), True)
            key(s, ord(ch), False)
    else:
        raise SystemExit(__doc__)
    time.sleep(0.3)
    s.close()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    main(sys.argv)
