#!/bin/bash
# Run stock Nickel from the Kobo rootfs under qemu-arm, drawing to a VNC server.
# Run inside WSL as root:  wsl -d Ubuntu-24.04 -u root -- bash emu/run-nickel.sh
# Then view with any VNC client at localhost:5900.
#
# The chroot gets a minimal private /dev and an empty /sys: Nickel pokes power,
# watchdog and e-ink device files, and passing the host's through crashes WSL.
set -uo pipefail

KOBO=${KOBO:-/opt/kobo}
ROOT=$KOBO/root
ONBOARD=$KOBO/onboard
# KOBO_MODEL as in make-hwcfg.sh. The panel's size is in portrait.
ROTATE=
case "${KOBO_MODEL:-clara}" in
  vision) SIZE=1264x1680 PRODUCT=monzaTolino ROTATE=:rotate=90 KOBO_SERIAL="${KOBO_SERIAL:-T428B0EMU000001}" ;;
  *)      SIZE=1072x1448 PRODUCT=spaKoboColour ;;
esac
PORT="${KOBO_VNC_PORT:-5900}"
LOG="${KOBO_LOG:-$(cd "$(dirname "$0")" && pwd)/logs/nickel.log}"
mkdir -p "$(dirname "$LOG")"

cleanup() {
  pkill -f '^/usr/libexec/qemu-binfmt/arm-binfmt-P ' 2>/dev/null
  pkill -f 'x11vnc .*-rawfb' 2>/dev/null
  pkill -f 'touch/touch-bridge.py' 2>/dev/null
  pkill -9 -f 'vncviewer .*localhost::' 2>/dev/null
  sleep 1
  for m in mnt/onboard mnt run tmp dev/shm dev/pts dev sys proc; do
    mountpoint -q "$ROOT/$m" && umount -l "$ROOT/$m"
  done
}
trap cleanup EXIT INT TERM
cleanup 2>/dev/null

mount -t tmpfs -o size=1m tmpfs "$ROOT/sys"          # fake, not the host's
# Fake hardware nodes Nickel polls. KOBO_BATTERY sets the charge (0-100).
fake() { mkdir -p "$(dirname "$ROOT/sys/$1")"; printf '%s\n' "$2" > "$ROOT/sys/$1"; }
# Software 5 looks in other places than 6.
P=devices/platform/pmic_battery.1/power_supply
for B in class/power_supply/{battery,bd71827_bat,mc13892_bat} $P/battery $P/mc13892_bat; do
  fake $B/status Discharging
  fake $B/capacity "${KOBO_BATTERY:-87}"
  fake $B/time_to_full_now 0
  fake $B/present 1
  fake $B/charging 0
  fake $B/charger_type None
done
fake devices/platform/pmic_light.1/lit 0
fake devices/system/cpu/online 0-3
fake devices/system/cpu/present 0-3
mount -t tmpfs -o mode=755 tmpfs "$ROOT/dev"
for n in null zero full random urandom tty; do
  cp -a "/dev/$n" "$ROOT/dev/$n"
done
mkdir -p "$ROOT/dev/pts" "$ROOT/dev/shm" "$ROOT/dev/input" "$ROOT/dev/disk/by-partlabel"
# Fake hardware identity (see make-hwcfg.sh): hwcfg partition + a sparse
# mmcblk0 that also carries it at the legacy 512 KiB offset.
[ -f "$KOBO/hwcfg.img" ] || bash "$(dirname "$0")/make-hwcfg.sh" >/dev/null
cp "$KOBO/hwcfg.img" "$ROOT/dev/hwcfg"
ln -s ../../hwcfg "$ROOT/dev/disk/by-partlabel/hwcfg"
truncate -s 64M "$ROOT/dev/mmcblk0"
dd if="$KOBO/hwcfg.img" of="$ROOT/dev/mmcblk0" bs=512 skip=1 seek=1024 count=1 conv=notrunc status=none
# Serial record in sector 1: Nickel derives the model from its prefix
# (N367B = Clara Colour, N365 = Clara BW, N428 = Libra Colour).
SERIAL="${KOBO_SERIAL:-N367B0EMU000001}"
printf 'SN-%s\0' "$SERIAL" | dd of="$ROOT/dev/mmcblk0" bs=1 seek=512 conv=notrunc status=none
# Boot-loop guard: bootcount-ctl keeps a counter + checksum in mmcblk0's MBR,
# and Nickel shows a "Critical Error ... Sign out" (factory reset) dialog when
# `bootcount-ctl boot-ok` fails. A zeroed MBR fails the checksum, so reset it
# the way /etc/init.d/mount-userdata does on a healthy boot.
chroot "$ROOT" /usr/bin/bootcount-ctl reset >/dev/null
chroot "$ROOT" /usr/bin/bootcount-ctl boot-ok >/dev/null || echo "warning: bootcount-ctl boot-ok still fails" >&2
mount -t devpts -o newinstance,ptmxmode=0666 devpts "$ROOT/dev/pts"
ln -sf pts/ptmx "$ROOT/dev/ptmx"
mount -t tmpfs tmpfs "$ROOT/dev/shm"
mount -t tmpfs tmpfs "$ROOT/tmp"
mount -t tmpfs tmpfs "$ROOT/run"
# Nickel only saves covers when /mnt/onboard is on another disk than /mnt's parent.
DIRS=$(cd "$ROOT/mnt" && ls)
mount -t tmpfs -o size=1m tmpfs "$ROOT/mnt"
(cd "$ROOT/mnt" && mkdir -p onboard $DIRS)
mkdir -p "$ROOT/run/user/0"
mount --bind "$ONBOARD" "$ROOT/mnt/onboard"
cp /etc/resolv.conf "$ROOT/etc/resolv.conf" 2>/dev/null || true

# Display: by default Nickel uses its own "kobo" platform plugin (the only one
# it actually paints through) with fakefb.so standing in for /dev/fb0; x11vnc
# serves that raw framebuffer. KOBO_DISPLAY=qtvnc uses Qt's VNC plugin instead.
if [ "${KOBO_DISPLAY:-fb}" = fb ]; then
  [ -f "$ROOT/usr/local/Kobo/fakefb.so" ] || bash "$(dirname "$0")/shim/build.sh"
  QPA=kobo
  PRELOAD=/usr/local/Kobo/fakefb.so
  FB="$ROOT/tmp/fb0.raw"
  W=${SIZE%x*}; H=${SIZE#*x}
  truncate -s $((W * H * 4)) "$FB"
  ln -sf /tmp/fb0.raw "$ROOT/dev/fb0"   # libkobo checks access()/exists() first

  # Touch: /dev/input/event1 is a FIFO fed by touch-bridge.py (fakefb.so fakes
  # its evdev ioctls); x11vnc pipes VNC pointer events to the bridge.
  TFIFO=$KOBO/touch.fifo
  [ -p "$TFIFO" ] || { rm -f "$TFIFO"; mkfifo "$TFIFO"; }
  mkfifo -m 660 "$ROOT/dev/input/event1"
  ln -sf event1 "$ROOT/dev/input/touchscreen"
  python3 "$(dirname "$0")/touch/touch-bridge.py" --size "$SIZE" \
    --fifo "$TFIFO" --dev "$ROOT/dev/input/event1" --log "$(dirname "$LOG")/touch.log" &
  TOUCH=/dev/input/event1

  # Nickel's kobo plugin writes R,G,B,X bytes whatever fakefb.so advertises,
  # so red is the low byte (a PNG's pure red lands in byte 0).
  x11vnc -quiet -localhost -forever -shared -nopw -rfbport "$PORT" \
    -rawfb "map:$FB@${SIZE}x32:0000ff/00ff00/ff0000" -noxdamage \
    -pipeinput "reopen:cat > $TFIFO" \
    > "$(dirname "$LOG")/x11vnc.log" 2>&1 &

  # KOBO_WINDOW=1: open a window you can click in (TigerVNC through WSLg).
  # The panel is taller than most screens, so a second, scaled x11vnc serves
  # it on PORT+1; x11vnc maps clicks back to full-size coordinates before
  # piping them to the touch bridge. KOBO_WINDOW_SCALE sets the size (2/3).
  if [ "${KOBO_WINDOW:-0}" = 1 ]; then
    VPORT=$((PORT + 1))
    x11vnc -quiet -localhost -forever -shared -nopw -rfbport "$VPORT" \
      -desktop "Kobo Clara Colour" -scale "${KOBO_WINDOW_SCALE:-2/3}" \
      -rawfb "map:$FB@${SIZE}x32:0000ff/00ff00/ff0000" -noxdamage \
      -pipeinput "reopen:cat > $TFIFO" \
      > "$(dirname "$LOG")/x11vnc-window.log" 2>&1 &
    ( sleep 2
      DISPLAY="${DISPLAY:-:0}" vncviewer -Shared=1 -AcceptClipboard=0 -SendClipboard=0 \
        "localhost::$VPORT" > "$(dirname "$LOG")/vncviewer.log" 2>&1 ) &
  fi
else
  QPA="vnc:size=$SIZE:port=$PORT"
  PRELOAD=
fi

echo "Nickel starting; VNC on localhost:$PORT ($SIZE). Log: $LOG"
# Own PID namespace + no CAP_SYS_BOOT: qemu-user forwards reboot(2) to the real
# WSL kernel, and Nickel reboots when it can't find its hardware.
# It also needs its own /proc there, or qemu can't fake /proc/self/auxv and
# OpenCV aborts thinking the CPU lacks NEON.
ulimit -c 0
# Plain debug messages are off because Nickel can hang on them: it forks to run a
# program, the copy logs a line first, and if another thread was logging at that
# moment the copy waits forever, and Nickel for it. Rare on a Kobo, common here.
unshare --pid --fork --kill-child --mount --mount-proc="$ROOT/proc" \
setpriv --bounding-set -sys_boot,-sys_module,-sys_time,-sys_rawio,-sys_admin \
chroot "$ROOT" /usr/bin/env -i \
  HOME=/ PATH=/usr/local/Kobo:/usr/bin:/bin:/usr/sbin:/sbin \
  LANG=en_US.UTF-8 XDG_RUNTIME_DIR=/run/user/0 \
  LD_LIBRARY_PATH=/usr/local/Kobo \
  NICKEL_HOME=/mnt/onboard/.kobo \
  PRODUCT=$PRODUCT PLATFORM=mt8113t-ntx CPU_CORES=4 \
  INTERFACE=wlan0 WIFI_MODULE=wlan_drv_gen4m WIFI=MT8113T \
  FAKEFB_SIZE=$SIZE QT_QPA_PLATFORM="$QPA" ${PRELOAD:+LD_PRELOAD=$PRELOAD} \
  ${TOUCH:+QT_QPA_GENERIC_PLUGINS=evdevtouch:$TOUCH QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS=$TOUCH$ROTATE} \
  QT_IM_MODULE=qtvirtualkeyboard \
  QT_QUICK_BACKEND=software QSG_RENDER_LOOP=basic \
  QT_USE_SYSTEM_LINE_METRICS=1 QT_DISABLE_TAB_CONTROL=1 \
  QTWEBENGINE_CHROMIUM_FLAGS="${KOBO_CHROMIUM:---no-sandbox --single-process --disable-gpu}" \
  QT_LOGGING_RULES="${QT_LOGGING_RULES:-default.debug=false}" \
  ${KOBO_STRACE:+QEMU_STRACE=1} \
  /bin/sh -c 'export DBUS_SESSION_BUS_ADDRESS=$(dbus-daemon --session --print-address --fork); exec /usr/local/Kobo/nickel "$@"' nickel "$@" \
  2>&1 | tee "$LOG"
