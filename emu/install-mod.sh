#!/bin/bash
# Install dist/Kobo.tgz into the emulator rootfs the way firmware 6 does
# (extract into /usr/local/Kobo), and clear any copy the NickelHook failsafe
# parked there after a failed start. Run with Nickel stopped:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/install-mod.sh [--remove]
set -euo pipefail
cd "$(dirname "$0")/.."
KOBO=/opt/kobo/root/usr/local/Kobo

rm -f "$KOBO"/libnickelhomeui.so.failsafe
if [ "${1:-}" = --remove ]; then
  rm -f "$KOBO/imageformats/libnickelhomeui.so"
  echo "removed NickelHomeUI"
  exit 0
fi
tar xzf dist/Kobo.tgz -C "$KOBO"
ls -l "$KOBO/imageformats/"
