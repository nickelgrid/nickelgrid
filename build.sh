#!/bin/bash
# Cross-compile NickelGrid for Qt 6 Kobo firmware and package Kobo.tgz.
# Run inside WSL from the project folder:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash build.sh
#
# Toolchain: Ubuntu's arm-linux-gnueabihf-g++, Qt 6.5.2 headers and moc from
# /opt/qt (aqtinstall, qtbase only), and the firmware's own Qt libraries in
# /opt/kobo/root to link against. docs/development.md says how to get them.
set -euo pipefail
cd "$(dirname "$0")"

QT=${QT:-/opt/qt/6.5.2/gcc_64}
SYSROOT=${SYSROOT:-/opt/kobo/root}
[ -x "$QT/libexec/moc" ] || { echo "missing Qt 6.5.2 at $QT (see docs/development.md)"; exit 1; }
[ -f "$SYSROOT/usr/lib/libQt6Core.so.6" ] || { echo "missing firmware rootfs at $SYSROOT (see docs/development.md)"; exit 1; }

# NickelHook, at the commit this was made with.
[ -f NickelHook/NickelHook.mk ] || { mkdir -p NickelHook && curl -fsSL \
  https://github.com/nicoverbruggen/NickelHook/archive/0611c65bdd17f1dfee5ac91b30e3fe4dd7dcc625.tar.gz |
  tar xz -C NickelHook --strip-components=1; }

# The firmware's Qt has no unversioned dev symlinks; give the linker some.
LIBS=$(mktemp -d)
trap 'rm -rf "$LIBS"' EXIT
for m in Core Gui Widgets Sql Qml; do ln -s "$SYSROOT/usr/lib/libQt6$m.so.6" "$LIBS/libQt6$m.so"; done

qtflags() { printf -- "-isystem $QT/include -isystem $QT/include/Qt%s" "$1"; }
LINK="-L$LIBS -Wl,-rpath-link,$SYSROOT/usr/lib -Wl,-rpath-link,$SYSROOT/lib"

MAKEVARS=(
  CROSS_COMPILE=arm-linux-gnueabihf-
  MOC="$QT/libexec/moc" RCC="$QT/libexec/rcc"
  # Ubuntu's armhf GCC defaults to 64-bit time_t/off_t; the firmware's Qt and
  # glibc 2.35 use the classic 32-bit ABI.
  CPPFLAGS="-U_TIME_BITS -U_FILE_OFFSET_BITS"
  QT6CORE_CFLAGS="$(qtflags Core)"       QT6CORE_LIBS="$LINK -lQt6Core"
  QT6GUI_CFLAGS="$(qtflags Gui)"         QT6GUI_LIBS="-lQt6Gui"
  QT6WIDGETS_CFLAGS="$(qtflags Widgets)" QT6WIDGETS_LIBS="-lQt6Widgets"
  QT6SQL_CFLAGS="$(qtflags Sql)"         QT6SQL_LIBS="-lQt6Sql"
  QT6QML_CFLAGS="$(qtflags Qml)"         QT6QML_LIBS="-lQt6Qml"
  VERSION="${VERSION:-dev}"
)

make clean >/dev/null
make -j"$(nproc)" "${MAKEVARS[@]}" all
make "${MAKEVARS[@]}" strip kobo

# Refuse a build that needs a newer glibc/libstdc++ than the firmware ships.
SO=src/libnickelgrid.so
max() { arm-linux-gnueabihf-objdump -T "$SO" | grep -oE "$1[0-9.]+" | sort -uV | tail -1; }
echo "needs: $(max 'GLIBC_2\.') $(max 'GLIBCXX_3\.4\.') $(max 'CXXABI_1\.3\.')"
bad=$(arm-linux-gnueabihf-objdump -T "$SO" | grep -oE 'GLIBC_2\.[0-9]+|GLIBCXX_3\.4\.[0-9]+' | sort -uV |
  awk -F'[._]' '($1=="GLIBC" && $3>35) || ($1=="GLIBCXX" && $4>29)')
[ -z "$bad" ] || { echo "too new for firmware (glibc 2.35 / GLIBCXX_3.4.29): $bad"; exit 1; }

mkdir -p dist && mv Kobo.tgz dist/Kobo.tgz
tar tzvf dist/Kobo.tgz
