#!/bin/bash
cd "$(dirname "$0")"
python3 touch/vnctap.py tap 935 1392; sleep 12
vncsnapshot -quiet -allowblank localhost:0 logs/wheel-before.jpg >/dev/null 2>&1
printf 'Pointer 9 536 900 16 ButtonPress-5\nPointer 9 536 900 0 ButtonRelease-5\n' > /opt/kobo/touch.fifo
sleep 12
vncsnapshot -quiet -allowblank localhost:0 logs/wheel-after.jpg >/dev/null 2>&1
cmp -s logs/wheel-before.jpg logs/wheel-after.jpg && echo "screen unchanged" || echo "screen changed"
