#!/bin/bash
# Print Nickel's syslog (busybox syslogd ring buffer) from inside the running chroot.
R=${KOBO:-/opt/kobo}/root
pid=$(pgrep -f 'arm-binfmt-P /usr/local/Kobo/nickel' | head -1)
[ -n "$pid" ] || { echo "nickel not running"; exit 1; }
# Enter the emulator's namespaces so we see the same SysV IPC ring buffer.
nsenter -t "$pid" -p -m -i chroot "$R" /sbin/logread 2>&1 || nsenter -t "$pid" -p -m -i chroot "$R" /bin/logread 2>&1
