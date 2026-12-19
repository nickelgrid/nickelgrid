#!/bin/bash
# Boot the emulator once per layout style and snapshot Home: logs/grid-<style>.jpg
# Usage: snap-layouts.sh style...   (restarts Nickel for each; leaves the last one running)
set -u
cd "$(dirname "$0")/.."
for s in "$@"; do
  bash emu/stop.sh >/dev/null 2>&1
  bash emu/test-layout.sh "$s" >/dev/null
  setsid nohup bash emu/run-nickel.sh >/dev/null 2>&1 &
  sleep 5
  bash emu/modlog.sh --wait 150 >/dev/null
  sleep 8
  python3 emu/touch/vnctap.py tap 290 1042 >/dev/null   # "Got it" on first boot
  sleep 6
  vncsnapshot -quiet -allowblank localhost:0 "emu/logs/grid-$s.jpg" >/dev/null 2>&1
  echo "$s: $(bash emu/modlog.sh | grep -E "layout: '$s'|skipped|unknown|not valid" | tail -3 | sed 's/.*NickelHomeUI) //')"
done
