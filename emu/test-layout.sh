#!/bin/bash
# Select a Home layout in the emulator: test-layout.sh <style> [json]
#   style: classic, clock, focus, shelf or custom
#   json:  for custom, a file to install as home.json (default: keep the current one)
set -euo pipefail
D=/opt/kobo/onboard/.adds/nickelhomeui
CFG="$D/config"
STYLE=${1:?style}
mkdir -p "$D"
touch "$CFG"
if grep -q '^\[layout\]' "$CFG"; then
  sed -i '/^\[layout\]/,/^\[/{s/^style=.*/style='"$STYLE"'/}' "$CFG"
  grep -q '^style=' "$CFG" || sed -i '/^\[layout\]/a style='"$STYLE" "$CFG"
else
  printf '\n[layout]\nstyle=%s\n' "$STYLE" >> "$CFG"
fi
if [ -n "${2:-}" ]; then cp "$2" "$D/home.json"; echo "home.json <- $2"; fi
grep -A2 '^\[layout\]' "$CFG"
