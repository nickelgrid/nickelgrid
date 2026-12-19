#!/bin/bash
# Cross-compile the fakefb preload shim and install it into the Kobo rootfs.
set -e
cd "$(dirname "$0")"
command -v arm-linux-gnueabihf-gcc >/dev/null || \
  DEBIAN_FRONTEND=noninteractive apt-get install -y -qq gcc-arm-linux-gnueabihf libc6-dev-armhf-cross >/dev/null
# Ubuntu's armhf toolchain defaults to 64-bit time_t/off_t, which renames
# open/ioctl to *64 variants; the shim must export the plain names.
arm-linux-gnueabihf-gcc -U_TIME_BITS -U_FILE_OFFSET_BITS -shared -fPIC -O2 -Wall \
  -o /opt/kobo/fakefb.so fakefb.c -ldl
echo "exports: $(arm-linux-gnueabihf-nm -D --defined-only /opt/kobo/fakefb.so | awk '$2=="T"{print $3}' | tr '\n' ' ')"
# The device has glibc 2.35: refuse to install anything needing newer symbols.
too_new=$(arm-linux-gnueabihf-objdump -T /opt/kobo/fakefb.so | grep -oE 'GLIBC_2\.[0-9]+' | sort -uV \
  | awk -F. '$2>35')
[ -z "$too_new" ] || { echo "needs newer glibc: $too_new"; exit 1; }
install -m 755 /opt/kobo/fakefb.so /opt/kobo/root/usr/local/Kobo/fakefb.so
echo "installed fakefb.so ($(arm-linux-gnueabihf-objdump -T /opt/kobo/fakefb.so | grep -oE 'GLIBC_2\.[0-9]+' | sort -uV | tail -1) max)"
