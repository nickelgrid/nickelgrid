#!/usr/bin/env python3
"""Virtual Kobo touchscreen fed by VNC pointer events (runs on the WSL host).

The chroot's /dev/input/event1 is a FIFO; fakefb.so (preloaded into Nickel)
answers all evdev ioctls for it, and this bridge writes struct input_event
records in the 32-bit ARM layout (16 bytes) into it. Real evdev nodes can't be
used: qemu-user doesn't translate evdev ioctls, and the host kernel would hand
out 64-bit (24-byte) events.

Input comes from x11vnc -pipeinput lines on --fifo:
  Pointer <client> <x> <y> <mask> <hint>
Left button down = finger down, drag = move, release = lift.
Mouse wheel = a quick vertical swipe (scrolls lists, turns pages).
"""
import argparse
import os
import struct
import sys
import time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
SYN_REPORT = 0
BTN_TOUCH, BTN_TOOL_FINGER = 0x14A, 0x145
ABS_X, ABS_Y, ABS_PRESSURE = 0x00, 0x01, 0x18
ABS_MT_SLOT, ABS_MT_TOUCH_MAJOR = 0x2F, 0x30
ABS_MT_POSITION_X, ABS_MT_POSITION_Y = 0x35, 0x36
ABS_MT_TRACKING_ID, ABS_MT_PRESSURE = 0x39, 0x3A


class Touch:
    def __init__(self, dev, w, h):
        self.w, self.h = w, h
        if not os.path.exists(dev):
            os.mkfifo(dev, 0o660)
        # O_RDWR: never blocks waiting for a reader, never gets EPIPE.
        self.fd = os.open(dev, os.O_RDWR)
        self.down = False
        self.tid = 0

    def emit(self, *events):
        t = time.time()
        sec, usec = int(t) & 0x7FFFFFFF, int((t % 1) * 1e6)
        recs = [struct.pack("<iiHHi", sec, usec, ty, code, val) for ty, code, val in events]
        recs.append(struct.pack("<iiHHi", sec, usec, EV_SYN, SYN_REPORT, 0))
        os.write(self.fd, b"".join(recs))

    def pointer(self, sx, sy, pressed):
        # Screen (portrait) -> digitizer (landscape, as on the real panel):
        # Nickel maps raw (rx, ry) back with a 270-degree rotation.
        sx = max(0, min(self.w - 1, sx))
        sy = max(0, min(self.h - 1, sy))
        x, y = sy, (self.w - 1) - sx
        pos = [(EV_ABS, ABS_MT_POSITION_X, x), (EV_ABS, ABS_MT_POSITION_Y, y),
               (EV_ABS, ABS_X, x), (EV_ABS, ABS_Y, y)]
        if pressed and not self.down:
            self.tid = (self.tid + 1) % 65535
            self.emit((EV_ABS, ABS_MT_SLOT, 0), (EV_ABS, ABS_MT_TRACKING_ID, self.tid), *pos,
                      (EV_ABS, ABS_MT_PRESSURE, 128), (EV_ABS, ABS_MT_TOUCH_MAJOR, 10),
                      (EV_ABS, ABS_PRESSURE, 128),
                      (EV_KEY, BTN_TOUCH, 1), (EV_KEY, BTN_TOOL_FINGER, 1))
            self.down = True
        elif pressed:
            self.emit((EV_ABS, ABS_MT_SLOT, 0), *pos)
        elif self.down:
            self.emit((EV_ABS, ABS_MT_SLOT, 0), *pos, (EV_ABS, ABS_MT_TRACKING_ID, -1),
                      (EV_ABS, ABS_PRESSURE, 0),
                      (EV_KEY, BTN_TOUCH, 0), (EV_KEY, BTN_TOOL_FINGER, 0))
            self.down = False

    def swipe(self, x, y, dy, steps=8):
        """A quick finger swipe of dy pixels starting at (x, y)."""
        y0 = max(0, min(self.h - 1, y))
        y1 = max(0, min(self.h - 1, y0 + dy))
        for i in range(steps + 1):
            self.pointer(x, y0 + (y1 - y0) * i // steps, True)
            time.sleep(0.015)
        self.pointer(x, y1, False)


WHEEL_UP, WHEEL_DOWN = 8, 16   # VNC button masks for buttons 4 and 5
WHEEL_SWIPE = 350              # pixels per wheel notch


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--size", default="1072x1448")
    ap.add_argument("--fifo", required=True, help="x11vnc -pipeinput stream")
    ap.add_argument("--dev", required=True, help="FIFO serving as the chroot's touch device")
    ap.add_argument("--log", default=None)
    a = ap.parse_args()
    w, h = map(int, a.size.split("x"))
    log = open(a.log, "a", buffering=1) if a.log else None

    t = Touch(a.dev, w, h)
    if not os.path.exists(a.fifo):
        os.mkfifo(a.fifo)
    if log:
        log.write(f"touch-bridge: {a.dev} {w}x{h}\n")

    fd = os.open(a.fifo, os.O_RDWR)  # survives x11vnc pipe reopen
    with os.fdopen(fd, "r", buffering=1) as fifo:
        for line in fifo:
            parts = line.split()
            if len(parts) >= 5 and parts[0] == "Pointer":
                try:
                    x, y, mask = int(parts[2]), int(parts[3]), int(parts[4])
                except ValueError:
                    continue
                # Mouse wheel: swipe like a finger (wheel down = content moves
                # up), unless the left button is already holding a touch.
                if mask & (WHEEL_UP | WHEEL_DOWN) and not t.down:
                    t.swipe(x, y, WHEEL_SWIPE if mask & WHEEL_UP else -WHEEL_SWIPE)
                    continue
                t.pointer(x, y, bool(mask & 1))
                if log and "Button" in line:
                    log.write(line)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
