#!/bin/bash
# Show emulated Kobo processes and what files Nickel holds open.
ps -eo pid,pcpu,etime,args --sort=-pcpu | grep '[a]rm-binfmt' | cut -c1-160
pid=$(pgrep -f 'arm-binfmt-P /usr/local/Kobo/nickel' | head -1)
[ -n "$pid" ] || { echo "nickel not running"; exit 0; }
echo "== nickel pid $pid, threads: $(ls /proc/$pid/task | wc -l)"
ls -l /proc/$pid/fd 2>/dev/null | awk '{print $NF}' | grep -vE '^(pipe|anon_inode|socket)' | sort | uniq -c | sort -rn | head -25
echo "== onboard"; find ${KOBO:-/opt/kobo}/onboard -maxdepth 2 | head -20
