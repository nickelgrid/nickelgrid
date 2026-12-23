#!/bin/bash
# Build a writable Kobo rootfs under /opt/kobo (or $KOBO) from the firmware zip in the project folder.
# Run inside WSL as root:  wsl -d Ubuntu-24.04 -u root -- bash emu/setup.sh
set -euo pipefail

PROJECT="$(cd "$(dirname "$0")/.." && pwd)"
ZIP="${1:-$(ls "$PROJECT"/*update*.zip | head -1)}"
KOBO=${KOBO:-/opt/kobo}
FW=$KOBO/fw
ROOT=$KOBO/root
ONBOARD=$KOBO/onboard

export DEBIAN_FRONTEND=noninteractive
apt-get install -y -qq qemu-user-static binfmt-support unzip zstd tigervnc-viewer >/dev/null || true

mkdir -p "$FW"
echo "Firmware: $ZIP"
cd "$FW"
unzip -o -q "$ZIP"
tar xf update.tar
zstd -dc sha2-256sums | sha256sum -c --quiet
zstd -d -f -q rootfs.img -o rootfs.raw

# Writable copy of the rootfs (the image itself stays pristine).
umount -R "$ROOT" 2>/dev/null || true
mkdir -p "$KOBO/ro" "$ROOT"
mountpoint -q "$KOBO/ro" || mount -o loop,ro rootfs.raw "$KOBO/ro"
rm -rf "$ROOT"; mkdir -p "$ROOT"
cp -a "$KOBO/ro/." "$ROOT/"
umount "$KOBO/ro"

cp /usr/bin/qemu-arm-static "$ROOT/usr/bin/"

# Fake user partition (/mnt/onboard on the device).
mkdir -p "$ONBOARD/.kobo" "$ONBOARD/.adds"
echo "Rootfs ready in $ROOT, user storage in $ONBOARD"
