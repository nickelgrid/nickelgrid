#!/bin/bash
# Take VNC snapshots at the given seconds after this script starts.
# A blank screen compresses to ~55 KB; anything else means something was drawn.
D=$(cd "$(dirname "$0")" && pwd)/logs
start=$(date +%s)
for t in "$@"; do
  while [ $(( $(date +%s) - start )) -lt "$t" ]; do sleep 0.5; done
  vncsnapshot -quiet -allowblank localhost:0 "$D/snap-$t.jpg" >/dev/null 2>&1
  echo "t+$t: $(stat -c %s "$D/snap-$t.jpg" 2>/dev/null) bytes"
done
