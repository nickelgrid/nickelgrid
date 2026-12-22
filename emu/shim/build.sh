#!/bin/bash
# Cross-compile the fakefb preload shim and install it into the Kobo rootfs
# ($KOBO, /opt/kobo by default). Version 4's glibc is 2.11, so for that one it
# is built with NickelTC.
set -e
cd "$(dirname "$0")"
KOBO=${KOBO:-/opt/kobo}
if [ -f "$KOBO/root/lib/libc-2.11.1.so" ]; then
  P=/tc/arm-nickel-linux-gnueabihf/bin/arm-nickel-linux-gnueabihf-; MAX=11; FLAGS=-std=gnu11
else
  P=arm-linux-gnueabihf-; MAX=35
  # Ubuntu's armhf toolchain defaults to 64-bit time_t/off_t, which renames
  # open/ioctl to *64 variants; the shim must export the plain names.
  FLAGS="-U_TIME_BITS -U_FILE_OFFSET_BITS"
  command -v ${P}gcc >/dev/null || \
    DEBIAN_FRONTEND=noninteractive apt-get install -y -qq gcc-arm-linux-gnueabihf libc6-dev-armhf-cross >/dev/null
fi
${P}gcc $FLAGS -shared -fPIC -O2 -Wall -o "$KOBO/fakefb.so" fakefb.c -ldl
echo "exports: $(${P}nm -D --defined-only "$KOBO/fakefb.so" | awk '$2=="T"{print $3}' | tr '\n' ' ')"
# Refuse to install anything needing newer symbols than the device's glibc.
too_new=$(${P}objdump -T "$KOBO/fakefb.so" | grep -oE 'GLIBC_2\.[0-9]+' | sort -uV | awk -F. -v m=$MAX '$2>m')
[ -z "$too_new" ] || { echo "needs newer glibc: $too_new"; exit 1; }
install -m 755 "$KOBO/fakefb.so" "$KOBO/root/usr/local/Kobo/fakefb.so"
echo "installed fakefb.so ($(${P}objdump -T "$KOBO/fakefb.so" | grep -oE 'GLIBC_2\.[0-9]+' | sort -uV | tail -1) max)"

# Version 4 only: say where Nickel crashed (crash.c).
if [ $MAX = 11 ]; then
  ${P}gcc $FLAGS -shared -fPIC -O1 -Wall -o "$KOBO/root/usr/local/Kobo/crash.so" crash.c -ldl
  echo "installed crash.so"
fi
