#!/bin/bash
# Stop the emulated Kobo and release its mounts.
ROOT=${KOBO:-/opt/kobo}/root
# Only this project's emulators: /opt/kobo, /opt/kobo4, /opt/kobo518, /opt/tolino518...
OURS='/opt/(kobo|tolino)[0-9]*/root'
emulated() { # the emulated processes whose / is one of ours
  local p; for p in $(pgrep -f '^/usr/libexec/qemu-binfmt/arm-binfmt-P '); do
    [[ "$(readlink "/proc/$p/root")" =~ ^$OURS$ ]] && echo "$p"; done; }
pkill -f "unshare --pid .*--fork --kill-child.* $OURS " 2>/dev/null
pkill -f "x11vnc .*-rawfb map:$OURS/" 2>/dev/null
pkill -f "touch/touch-bridge.py .*$OURS/" 2>/dev/null
V="vncviewer .*localhost::${KOBO_VNC_PORT:-5900}"
pkill -f "$V" 2>/dev/null; sleep 1; pkill -9 -f "$V" 2>/dev/null  # viewers can hang and ignore SIGTERM
kill $(emulated) 2>/dev/null
sleep 2
kill -9 $(emulated) 2>/dev/null
for m in mnt/onboard mnt run tmp dev/shm dev/pts dev sys proc; do
  mountpoint -q "$ROOT/$m" && umount -l "$ROOT/$m"
done
echo "stopped; emulated processes left: $(emulated | wc -l)"
