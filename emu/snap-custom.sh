#!/bin/bash
# Boot once per custom layout file and snapshot Home: logs/<name>.jpg
# Usage: snap-custom.sh emu/layouts/a.json ...   (leaves the last one running)
set -u
cd "$(dirname "$0")/.."
for f in "$@"; do
  n=$(basename "$f" .json)
  bash emu/stop.sh >/dev/null 2>&1
  bash emu/test-layout.sh custom "$f" >/dev/null
  setsid nohup bash emu/run-nickel.sh >/dev/null 2>&1 &
  sleep 5
  bash emu/modlog.sh --wait 150 >/dev/null
  sleep 8
  # No taps: on a custom grid any spot may be a widget that opens a book.
  sleep 6
  vncsnapshot -quiet -allowblank localhost:0 "emu/logs/$n.jpg" >/dev/null 2>&1
  echo "$n: $(bash emu/modlog.sh | grep -E "layout: |skipped|unknown" | tail -1 | sed 's/.*NickelHomeUI) //')"
done
