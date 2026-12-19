#!/bin/bash
# Runs a sequence of steps against the running emulator, e.g.
#   emu/tapseq.sh "tap 469 72" "wait 5" "snap ed-1" "drag 100 200 300 400"
# hold X Y presses about 1.2 seconds without moving.
# snap writes logs/<name>.jpg.
cd "$(dirname "$0")"
for step in "$@"; do
  set -- $step
  case "$1" in
    tap)  python3 touch/vnctap.py tap "$2" "$3"; sleep 4 ;;
    drag) python3 touch/vnctap.py swipe "$2" "$3" "$4" "$5" 20; sleep 4 ;;
    hold) python3 touch/vnctap.py swipe "$2" "$3" "$2" "$3" 40; sleep 4 ;;
    wait) sleep "$2" ;;
    snap) vncsnapshot -quiet -allowblank localhost:0 "logs/$2.jpg" >/dev/null 2>&1; echo "logs/$2.jpg" ;;
  esac
done
