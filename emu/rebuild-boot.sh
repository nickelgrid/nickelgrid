#!/bin/bash
# Dev loop: build, stop the emulator, install the mod. Then start
# emu/run-nickel.sh (in the background) and wait with emu/modlog.sh --wait.
set -euo pipefail
cd "$(dirname "$0")/.."
sed -i 's/\r$//' build.sh emu/*.sh emu/*.py src/*.cc
bash build.sh 2>&1 | tail -2
bash emu/stop.sh >/dev/null 2>&1 || true
bash emu/install-mod.sh >/dev/null
echo "installed; start emu/run-nickel.sh"
