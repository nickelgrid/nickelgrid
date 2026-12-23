#!/bin/bash
# Stop the emulated Kobo and release its mounts.
ROOT=${KOBO:-/opt/kobo}/root
pkill -f 'unshare --pid .*--fork --kill-child' 2>/dev/null
pkill -f 'x11vnc .*-rawfb' 2>/dev/null
pkill -f 'touch/touch-bridge.py' 2>/dev/null
pkill -f 'vncviewer .*localhost::' 2>/dev/null; sleep 1; pkill -9 -f 'vncviewer .*localhost::' 2>/dev/null  # viewers can hang and ignore SIGTERM
pkill -f '^/usr/libexec/qemu-binfmt/arm-binfmt-P ' 2>/dev/null
sleep 2
pkill -9 -f '^/usr/libexec/qemu-binfmt/arm-binfmt-P ' 2>/dev/null
for m in mnt/onboard mnt run tmp dev/shm dev/pts dev sys proc; do
  mountpoint -q "$ROOT/$m" && umount -l "$ROOT/$m"
done
echo "stopped; emulated processes left: $(pgrep -fc '^/usr/libexec/qemu-binfmt/arm-binfmt-P ')"
