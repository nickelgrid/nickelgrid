#!/usr/bin/env python3
"""Fill a folder with distinct test pictures for the wallpaper browser.

Usage: python3 make-test-pictures.py DIR
Writes DIR/Pictures/{dunes,checks,stripes,dawn}.png and DIR/Pictures/Trips/{coast,hills}.png.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from importlib import import_module
png = import_module("make-test-wallpaper").png

W, H = 536, 724  # half the panel; the wallpaper is scaled to fill


def dunes(x, y):
    v = 120 + 60 * math.sin(x / 40 + 3 * math.sin(y / 90))
    return (int(v + 60), int(v + 30), int(v - 20))


def checks(x, y):
    on = (x // 67 + y // 67) % 2
    return (40, 40, 40) if on else (225, 225, 225)


def stripes(x, y):
    on = ((x + y) // 30) % 2
    return (60, 90, 150) if on else (200, 215, 235)


def dawn(x, y):
    t = y / H
    return (int(250 - 90 * t), int(170 - 60 * t), int(120 + 80 * t))


def coast(x, y):
    sea = y > H * 0.55 + 20 * math.sin(x / 50)
    return (40, 110, 160) if sea else (235, 220, 180)


def hills(x, y):
    hill = y > H * 0.5 + 80 * math.sin(x / 120) + 30 * math.sin(x / 35)
    return (70, 130, 70) if hill else (190, 215, 240)


def main():
    base = os.path.join(sys.argv[1], "Pictures")
    trips = os.path.join(base, "Trips")
    os.makedirs(trips, exist_ok=True)
    for name, f in (("dunes", dunes), ("checks", checks), ("stripes", stripes), ("dawn", dawn)):
        png(os.path.join(base, name + ".png"), W, H, f)
    for name, f in (("coast", coast), ("hills", hills)):
        png(os.path.join(trips, name + ".png"), W, H, f)
    print("wrote", base)


if __name__ == "__main__":
    main()
