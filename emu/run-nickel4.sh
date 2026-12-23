#!/bin/bash
# Run Kobo software 4's Nickel (from setup4.sh) under qemu-arm, the way
# run-nickel.sh runs version 6: same fake screen, touch and hardware.
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/run-nickel4.sh
# VNC on localhost:5900. Only one of the two can run at a time. The other
# scripts here work on version 4 with KOBO=/opt/kobo4 set.
set -uo pipefail
cd "$(dirname "$0")"

export KOBO=${KOBO:-/opt/kobo4}
ROOT=$KOBO/root
ONBOARD=$KOBO/onboard
SIZE=1072x1448
PORT="${KOBO_VNC_PORT:-5900}"
LOG="${KOBO_LOG:-$PWD/logs/nickel4.log}"
mkdir -p "$(dirname "$LOG")"

trap 'bash stop.sh >/dev/null 2>&1' EXIT INT TERM
KOBO=/opt/kobo bash stop.sh >/dev/null 2>&1
bash stop.sh >/dev/null 2>&1

# Books live on their own FAT partition, as on a Kobo. Nickel saves no covers
# when /mnt/onboard is on the same disk as /.
if ! mountpoint -q "$ONBOARD"; then
  if [ ! -f "$KOBO/onboard.img" ]; then
    (set -e
     rm -rf "$KOBO/onboard.new" && truncate -s 1G "$KOBO/onboard.new"
     mkfs.vfat -F 32 -n KOBOeReader "$KOBO/onboard.new" >/dev/null
     mkdir -p "$KOBO/onboard.mnt" && mount -o loop,utf8 "$KOBO/onboard.new" "$KOBO/onboard.mnt"
     cp -r "$ONBOARD/." "$KOBO/onboard.mnt/"
     umount "$KOBO/onboard.mnt" && rmdir "$KOBO/onboard.mnt"
     mv "$KOBO/onboard.new" "$KOBO/onboard.img") || { echo "couldn't make the books partition (dosfstools installed?)"; exit 1; }
  fi
  mkdir -p "$ONBOARD" && mount -o loop,utf8 "$KOBO/onboard.img" "$ONBOARD" || exit 1
fi

mount -t tmpfs -o size=1m tmpfs "$ROOT/sys"
fake() { mkdir -p "$(dirname "$ROOT/sys/$1")"; printf '%s\n' "$2" > "$ROOT/sys/$1"; }
for B in class/power_supply/battery class/power_supply/bd71827_bat; do
  fake $B/status Discharging
  fake $B/charging 0
  fake $B/capacity "${KOBO_BATTERY:-87}"
  fake $B/present 1
  fake $B/charger_type None
done
fake devices/system/cpu/online 0-3
fake devices/system/cpu/present 0-3

mount -t tmpfs -o mode=755 tmpfs "$ROOT/dev"
for n in null zero full random urandom tty; do cp -a "/dev/$n" "$ROOT/dev/$n"; done
mkdir -p "$ROOT/dev/pts" "$ROOT/dev/shm" "$ROOT/dev/input"
# The hardware block, where rcS and Nickel look for it on this board.
[ -f /opt/kobo/hwcfg.img ] || bash make-hwcfg.sh >/dev/null
cp /opt/kobo/hwcfg.img "$ROOT/dev/mmcblk0p6"
truncate -s 64M "$ROOT/dev/mmcblk0"
printf 'SN-%s\0' "${KOBO_SERIAL:-N367B0EMU000001}" | dd of="$ROOT/dev/mmcblk0" bs=1 seek=512 conv=notrunc status=none
mount -t devpts -o newinstance,ptmxmode=0666 devpts "$ROOT/dev/pts"
ln -sf pts/ptmx "$ROOT/dev/ptmx"
mount -t tmpfs tmpfs "$ROOT/dev/shm"
mount -t tmpfs tmpfs "$ROOT/tmp"
mount --bind "$ONBOARD" "$ROOT/mnt/onboard"
mkfifo "$ROOT/tmp/nickel-hardware-status"
cp /etc/resolv.conf "$ROOT/etc/resolv.conf" 2>/dev/null || true

FB="$ROOT/tmp/fb0.raw"
truncate -s $((1072 * 1448 * 4)) "$FB"
ln -sf /tmp/fb0.raw "$ROOT/dev/fb0"
TFIFO=$KOBO/touch.fifo
[ -p "$TFIFO" ] || { rm -f "$TFIFO"; mkfifo "$TFIFO"; }
mkfifo -m 660 "$ROOT/dev/input/event1"
mkfifo -m 660 "$ROOT/dev/input/event0"
python3 touch/touch-bridge.py --size "$SIZE" --fifo "$TFIFO" --dev "$ROOT/dev/input/event1" --log logs/touch.log &
x11vnc -quiet -localhost -forever -shared -nopw -rfbport "$PORT" \
  -rawfb "map:$FB@${SIZE}x32:${KOBO_MASKS:-0000ff/00ff00/ff0000}" -noxdamage \
  -pipeinput "reopen:cat > $TFIFO" > logs/x11vnc.log 2>&1 &

cat > "$ROOT/tmp/start.sh" <<'S'
export PRODUCT=spaColour PLATFORM=mt8113t-ntx INTERFACE=wlan0 WIFI_MODULE=wlan_drv_gen4m WIFI=MT8113T BATTERY=1500mA
export NICKEL_HOME=/mnt/onboard/.kobo LD_LIBRARY_PATH=/usr/local/Kobo LANG=en_US.UTF-8
syslogd -C500 -S # the size Nickel restarts it with
rm -f /var/run/dbus/*
dbus-uuidgen > /var/lib/dbus/machine-id
dbus-daemon --system --fork
export DBUS_SESSION_BUS_ADDRESS=$(dbus-daemon --session --print-address --fork)
export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS=/dev/input/event1 # a Kobo finds it through /sys
export LD_PRELOAD="/usr/local/Kobo/fakefb.so /usr/local/Kobo/crash.so"
exec /usr/local/Kobo/nickel -platform kobo ${KOBO_NICKEL_ARGS:-}
S
echo "Nickel 4 starting; VNC on localhost:$PORT. Log: $LOG"
ulimit -c 0
unshare --pid --ipc --fork --kill-child --mount --mount-proc="$ROOT/proc" \
setpriv --bounding-set -sys_boot,-sys_module,-sys_time,-sys_rawio,-sys_admin \
chroot "$ROOT" /usr/bin/env -i HOME=/ PATH=/sbin:/bin:/usr/sbin:/usr/bin:/usr/lib \
  ${KOBO_STDOUT:+KOBO_DEBUG_STDOUT=1} ${KOBO_STRACE:+QEMU_STRACE=1} ${KOBO_FBDEBUG:+FAKEFB_DEBUG=1} \
  /bin/sh /tmp/start.sh 2>&1 | tee "$LOG"
