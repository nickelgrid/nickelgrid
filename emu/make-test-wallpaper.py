#!/usr/bin/env python3
"""Write a 1072x1448 test wallpaper PNG (standard library only).

A diagonal grey gradient with concentric rings, so scaling, cropping and
opacity are easy to judge on screen.
Usage: python3 make-test-wallpaper.py OUT.png [WIDTH HEIGHT]
"""
import math
import struct
import sys
import zlib


def png(path, w, h, pixel):
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # filter: none
        for x in range(w):
            rows.extend(pixel(x, y))

    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(rows), 6)))
        f.write(chunk(b"IEND", b""))


def main():
    out = sys.argv[1]
    w, h = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (1072, 1448)
    cx, cy = w / 2, h / 2

    def pixel(x, y):
        g = 90 + 140 * (x + y) / (w + h)              # gradient, dark top-left
        ring = math.sin(math.hypot(x - cx, y - cy) / 18)
        v = int(max(0, min(255, g + (45 if ring > 0.6 else 0))))
        return (v, v, min(255, v + 25))               # slight blue tint for colour panels

    png(out, w, h, pixel)


if __name__ == "__main__":
    main()
