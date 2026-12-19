#!/usr/bin/env python3
"""Transparent test PNGs for the image widget, written without any imaging
library: make-test-images.py <dir>

emblem.png  a black ring with soft antialiased edges, a hole in the middle and
            a half-transparent red dot: what is behind should show through
            the hole and around the ring, and the edges must not get a halo.
fade.png    a white band fading from opaque to fully transparent, left to
            right: over black it must fade smoothly to black, with no grey
            fringe (that would mean alpha was not premultiplied).
photo.jpg   is not made here; JPEGs are always opaque.
"""
import math, os, struct, sys, zlib

def png(path, w, h, pixel):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixel(x, y))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))  # 8-bit RGBA
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))

def clamp(v):
    return max(0.0, min(1.0, v))

def emblem(x, y, n=400):
    c = n / 2
    d = math.hypot(x + 0.5 - c, y + 0.5 - c)
    # The ring: inner radius 110, outer 180, 3px soft edges.
    ring = clamp((d - 107) / 3) * clamp((183 - d) / 3)
    dot = clamp((40 - d) / 3) * 0.5  # half-transparent red in the hole
    if ring > 0:
        return (0, 0, 0, round(ring * 255))
    if dot > 0:
        return (220, 30, 30, round(dot * 255))
    return (0, 0, 0, 0)

def fade(x, y, w=600, h=120):
    a = 1 - x / (w - 1)
    edge = clamp(min(y, h - 1 - y) / 4)  # soft top and bottom
    return (255, 255, 255, round(a * edge * 255))

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
png(os.path.join(out, "emblem.png"), 400, 400, emblem)
png(os.path.join(out, "fade.png"), 600, 120, fade)
print("wrote emblem.png and fade.png to", out)
