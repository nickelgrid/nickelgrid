#!/bin/bash
# Cross-compile NickelGrid for Kobo software 4 (Qt 5) and package KoboRoot.tgz.
# Run inside WSL from the project folder:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash build4.sh
#
# Toolchain: NickelTC in /tc (docs/development.md), and QuickJS, downloaded here.
set -euo pipefail
cd "$(dirname "$0")"

P=/tc/arm-nickel-linux-gnueabihf
X=$P/bin/arm-nickel-linux-gnueabihf-
INC=$P/arm-nickel-linux-gnueabihf/sysroot/usr/include
[ -x "${X}g++" ] || { echo "missing NickelTC in /tc (see docs/development.md)"; exit 1; }

source ./dependencies.sh

MAKEVARS=(
  NH_QT_MAJOR=5 CROSS_COMPILE="$X" MOC="$P/bin/moc" RCC="$P/bin/rcc"
  QT5CORE_CFLAGS="-isystem $INC -isystem $INC/QtCore" QT5CORE_LIBS="-lQt5Core"
  QT5GUI_CFLAGS="-isystem $INC/QtGui"                 QT5GUI_LIBS="-lQt5Gui"
  QT5WIDGETS_CFLAGS="-isystem $INC/QtWidgets"         QT5WIDGETS_LIBS="-lQt5Widgets"
  QT5SQL_CFLAGS="-isystem $INC/QtSql"                 QT5SQL_LIBS="-lQt5Sql"
  VERSION="${VERSION:-dev}"
)

make NH_QT_MAJOR=5 clean >/dev/null
make -k -j"${JOBS:-$(nproc)}" "${MAKEVARS[@]}" all
[ ! -d /opt/kobo4 ] || cp src/libnickelgrid.so /opt/kobo4/libnickelgrid.debug.so # with symbols, for the emulator
make "${MAKEVARS[@]}" strip koboroot

# Refuse a build that needs newer symbols than it does today: version 4 has
# GLIBC_2.18 and GLIBCXX_3.4.20 at 4.46, whatever its files are called.
SO=src/libnickelgrid.so
bad=$("${X}objdump" -T "$SO" | grep -oE 'GLIBC_2\.[0-9]+|GLIBCXX_3\.4\.[0-9]+' | sort -uV |
  awk -F'[._]' '($1=="GLIBC" && $3>12) || ($1=="GLIBCXX" && $4>14)')
[ -z "$bad" ] || { echo "newer than allowed (GLIBC_2.12 / GLIBCXX_3.4.14): $bad"; exit 1; }

mkdir -p dist && mv KoboRoot.tgz dist/KoboRoot.tgz
tar tzvf dist/KoboRoot.tgz
