#!/bin/bash
# Build a fake Netronix "HW CONFIG" block describing a Clara Colour (spa, CFA).
# Values are educated guesses: hwdetect maps PCB E60T00 + mt8113t to "spa".
# Output: $KOBO/hwcfg.img (served to the chroot as /dev/disk/by-partlabel/hwcfg)
set -e
KOBO=${KOBO:-/opt/kobo}
# KOBO_MODEL: clara (Clara Colour), or vision (Tolino Vision Color: PCB E70T00
# is "monza", and Customer 0x21 is what makes it a Tolino).
case "${KOBO_MODEL:-clara}" in
  clara)  PCB=E60T00 PANEL='6" Bottom EPD' RES=1448x1072 CUSTOMER= ;;
  vision) PCB=E70T00 PANEL='7" Bottom EPD' RES=1680x1264 CUSTOMER=0x21 ;;
  *) echo "unknown KOBO_MODEL $KOBO_MODEL"; exit 1 ;;
esac
R=$KOBO/root
OUT=${1:-$KOBO/hwcfg.img}
mkdir -p "$R/var/hwprobe"
mountpoint -q "$R/proc" || { mount -t proc proc "$R/proc"; UMP=1; }
f=$R/var/hwprobe/cfg.bin
{ printf 'HW CONFIG '; printf 'v3.8\0'; printf '\x4d'; head -c 77 /dev/zero; } > "$f"
truncate -s 512 "$f"

set_s() { chroot "$R" /usr/bin/ntx_hwconfig -f /var/hwprobe/cfg.bin "$1" "$2" >/dev/null || echo "WARN: $1=$2 rejected"; }

set_s PCB $PCB
set_s CPU mt8113t
set_s KeyPad NO_Key
set_s Wifi MT8113T
set_s BT MT8113T
set_s TouchCtrl GTXX_NO_PEN
set_s TouchType C-Type
set_s DisplayCtrl "MT8113T+JD9930"
set_s DisplayPanel "$PANEL"
set_s DisplayResolution $RES
set_s RamSize 512MB
set_s IFlash eMMC
set_s ExternalMem No
set_s RootFsType Ext4
set_s Battery 1500mA
set_s MicroP No
set_s UIStyle "Customer UI"
set_s EPD_CFA_REV Gen4
[ -z "$CUSTOMER" ] || chroot "$R" /usr/bin/ntx_hwconfig -f /var/hwprobe/cfg.bin Customer -d $CUSTOMER >/dev/null
# EPD_Flags is a bitfield ntx_hwconfig won't set from the CLI: write it raw.
# Field N lives at byte 16+N; bit 3 = CFA (colour filter, i.e. Kaleido).
printf '\x08' | dd of="$f" bs=1 seek=$((16+64)) conv=notrunc status=none

# On the device the block sits in sector 1 of the hwcfg partition
# (hwdetect and `ntx_hwconfig -S 1` both read it there). Pad to 1 MiB.
rm -f "$OUT"; truncate -s 1M "$OUT"
dd if="$f" of="$OUT" bs=512 seek=1 count=1 conv=notrunc status=none
echo "== ntx_hwconfig view"
chroot "$R" /usr/bin/ntx_hwconfig /var/hwprobe/cfg.bin | grep -E 'PCB=|CPU=|Display|EPD_|Wifi|Touch'
echo "== hwdetect view (as the device sees the partition)"
D=$R/var/hwprobe/dev; rm -rf "$D"; mkdir -p "$D/disk/by-partlabel"
cp "$OUT" "$D/hwcfg"; ln -s ../../hwcfg "$D/disk/by-partlabel/hwcfg"
if ! mountpoint -q "$R/dev"; then
  mount --bind "$D" "$R/dev"
  chroot "$R" /usr/bin/hwdetect vars
  chroot "$R" /usr/bin/hwdetect is-colour; echo "is-colour rc=$?"
  chroot "$R" /usr/bin/ntx_hwconfig -S 1 -p /dev/disk/by-partlabel/hwcfg CPU
  umount "$R/dev"
fi
[ -n "${UMP:-}" ] && umount "$R/proc"
