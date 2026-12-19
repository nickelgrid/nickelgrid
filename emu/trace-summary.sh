#!/bin/bash
# Summarise a QEMU_STRACE log: missing system paths Nickel looked for, and the tail.
L=${1:-/opt/kobo/strace.log}
echo "== size: $(wc -l < "$L") lines"
echo "== failed lookups under /sys /dev /proc /mnt /etc /run /var /tmp"
grep -a -oE '(openat|access|faccessat|stat64|statx|readlinkat)\(AT_FDCWD,"(/sys|/dev|/proc|/mnt|/etc|/run|/var|/tmp)[^"]*"[^=]*= -1 errno=[0-9]+' "$L" \
  | sed -E 's/^[a-z0-9]+\(AT_FDCWD,//; s/,[^=]*=/ =/' | sort | uniq -c | sort -rn | head -70
echo "== connect() targets"
grep -a -oE 'connect\([^)]*\) = -?[0-9]+.*' "$L" | sort | uniq -c | sort -rn | head -10
