#!/bin/bash
# Build a writable Kobo software 4 rootfs under /opt/kobo4, next to the
# version 6 one in /opt/kobo, and get the Qt 5 toolchain (NickelTC).
# Run inside WSL as root:  wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/setup4.sh [firmware.zip]
#
# Without a zip it downloads 4.46.23852 for the Clara Colour from Kobo.
set -euo pipefail
cd "$(dirname "$0")"
URL=https://ereaderfiles.kobo.com/firmwares/kobo12/Oct2026/kobo-update-4.46.23852.zip
KOBO=${KOBO:-/opt/kobo4}
ROOT=$KOBO/root
ONBOARD=$KOBO/onboard
TC=/opt/nickeltc

export DEBIAN_FRONTEND=noninteractive
apt-get install -y -qq qemu-user-static binfmt-support unzip curl sqlite3 x11vnc vncsnapshot dosfstools >/dev/null || true

# The toolchain: the layers of ghcr.io/pgaskin/nickeltc:1.0, no Docker needed.
if [ ! -x "$TC/root/tc/arm-nickel-linux-gnueabihf/bin/arm-nickel-linux-gnueabihf-g++" ]; then
  mkdir -p "$TC/dl" "$TC/root"
  token=$(curl -fsS "https://ghcr.io/token?scope=repository:pgaskin/nickeltc:pull" | sed 's/.*"token":"\([^"]*\)".*/\1/')
  for d in bb79b6b2107fea8e8a47133a660b78e3a546998fcf0427be39ac9a0af4a97e90 \
           48bc78334e84b5a0e952109d83249e113acd5695d55cc40d356872ba725558d2 \
           862464e9e2622637c11fb49c036a98e99998c1328b130422a1dea6d4b45c9e21; do
    [ -f "$TC/dl/$d.tgz" ] || curl -fsSL -H "Authorization: Bearer $token" -o "$TC/dl/$d.tgz" "https://ghcr.io/v2/pgaskin/nickeltc/blobs/sha256:$d"
    echo "$d  $TC/dl/$d.tgz" | sha256sum -c --quiet
    tar xzf "$TC/dl/$d.tgz" -C "$TC/root" --exclude='dev/*'
  done
fi
[ -e /tc ] || ln -s "$TC/root/tc" /tc   # its pkg-config files expect it there

mkdir -p "$KOBO/dl" "$KOBO/fw"
ZIP="${1:-$KOBO/dl/fw.zip}"
[ -f "$ZIP" ] || curl -fL -o "$ZIP" "$URL"
echo "Firmware: $ZIP"
unzip -o -q "$ZIP" KoboRoot.tgz -d "$KOBO/fw"
rm -rf "$ROOT"; mkdir -p "$ROOT"
tar xzf "$KOBO/fw/KoboRoot.tgz" -C "$ROOT"

# An update doesn't carry what never changes: the libraries' soname links,
# the user list, the folders rcS makes and the message bus settings (Nickel's
# book parser is started through the session bus).
# (By hand: the host's ldconfig skips ARM libraries.)
for d in lib usr/lib; do
  for f in "$ROOT/$d"/lib*.so* "$ROOT/$d"/ld-*.so; do
    [ -f "$f" ] && [ ! -L "$f" ] || continue
    so=$(/tc/arm-nickel-linux-gnueabihf/bin/arm-nickel-linux-gnueabihf-readelf -d "$f" 2>/dev/null | sed -n 's/.*soname: \[\(.*\)\].*/\1/p')
    [ -z "$so" ] || [ -e "$ROOT/$d/$so" ] || ln -sf "$(basename "$f")" "$ROOT/$d/$so"
  done
done
cp "$ROOT/etc/passwd_update" "$ROOT/etc/passwd" 2>/dev/null || touch "$ROOT/etc/passwd" # not in older ones
grep -q '^root:' "$ROOT/etc/passwd" || echo 'root::0:0:root:/:/bin/sh' >> "$ROOT/etc/passwd"
printf 'root:x:0:\nmessagebus:x:30:\n' > "$ROOT/etc/group"
echo 'hosts: files dns' > "$ROOT/etc/nsswitch.conf"
mkdir -p "$ROOT"/{proc,dev,root,tmp,sys,run,mnt/sd,mnt/onboard,mnt/user} "$ROOT"/var/{db,lib/dbus,log,run/dbus,lock}
chmod 1777 "$ROOT/tmp"
for bus in system session; do
  [ $bus = system ] && listen=unix:path=/var/run/dbus/system_bus_socket || listen=unix:tmpdir=/tmp
  cat > "$ROOT/etc/dbus-1/$bus.conf" <<C
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>$bus</type>
  <listen>$listen</listen>
  <standard_session_servicedirs/>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
    <allow user="*"/>
  </policy>
</busconfig>
C
done
mv "$ROOT/etc/ld.so.preload" "$ROOT/etc/ld.so.preload.off" 2>/dev/null || true # needs a real /proc/cpuinfo
mkdir -p "$ROOT/usr/bin"; cp /usr/bin/qemu-arm-static "$ROOT/usr/bin/"

KOBO=$KOBO bash shim/build.sh
mkdir -p "$ONBOARD/.kobo" "$ONBOARD/.adds"
echo "Rootfs ready in $ROOT, user storage in $ONBOARD"
