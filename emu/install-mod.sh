#!/bin/bash
# Install the built package into the emulator rootfs the way Kobo's software
# does (version 6 extracts dist/Kobo.tgz into /usr/local/Kobo; version 4, with
# KOBO=/opt/kobo4, extracts dist/KoboRoot.tgz into /), and clear any copy the
# NickelHook failsafe parked there after a failed start. Run with Nickel stopped:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/install-mod.sh [--remove]
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=${KOBO:-/opt/kobo}/root
DIR=$ROOT/usr/local/Kobo

rm -f "$DIR"/libnickelgrid.so.failsafe
if [ "${1:-}" = --remove ]; then
  rm -f "$DIR/imageformats/libnickelgrid.so"
  echo "removed NickelGrid"
  exit 0
fi
case "$ROOT" in
  */kobo4*/root) tar xzf dist/KoboRoot.tgz -C "$ROOT" ;;
  *)            tar xzf dist/Kobo.tgz -C "$DIR" ;;
esac
ls -l "$DIR/imageformats/"
