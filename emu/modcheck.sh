#!/bin/bash
# After a boot: confirm the plugin is back in imageformats (failsafe disarmed),
# summarize the dumped tree and take a VNC snapshot of the screen.
cd "$(dirname "$0")"
K=${KOBO:-/opt/kobo}/root/usr/local/Kobo
echo "== plugin: $(ls $K/imageformats/libnickelgrid.so 2>&1)"
echo "== parked: $(ls $K/libnickelgrid.so.failsafe 2>&1)"
T=${KOBO:-/opt/kobo}/onboard/.adds/nickelgrid/home-tree.txt
echo "== $T: $(wc -l < "$T") widgets; visible top levels:"
grep -v '\[hidden\]' "$T" | awk 'length($0) - length(ltrimmed=$0) >= 0' | sed -n '1,40p'
vncsnapshot -quiet -allowblank localhost:0 logs/mod-home.jpg >/dev/null 2>&1 && echo "== snapshot logs/mod-home.jpg"
