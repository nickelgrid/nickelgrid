#!/bin/bash
# Put a generated test wallpaper and a config in the emulator's
# .adds/nickelhomeui. Optional arguments override the config:
#   bash emu/test-wallpaper.sh [mode] [opacity] [tabbar true|false]
set -euo pipefail
cd "$(dirname "$0")"
D=/opt/kobo/onboard/.adds/nickelhomeui
mkdir -p "$D"
[ -f "$D/wallpaper.png" ] || python3 make-test-wallpaper.py "$D/wallpaper.png"
cat > "$D/config" <<CFG
[wallpaper]
file=wallpaper.png
mode=${1:-fill}
opacity=${2:-100}
tabbar=${3:-false}

[layout]
style=${LAYOUT:-classic}

[debug]
dump_tree=true
rescan_books=${RESCAN:-false}
CFG
ls -l "$D"
