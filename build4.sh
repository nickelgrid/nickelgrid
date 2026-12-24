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

# NickelHook, at the commit this was made with.
[ -f NickelHook/NickelHook.mk ] || { mkdir -p NickelHook && curl -fsSL \
  https://github.com/nicoverbruggen/NickelHook/archive/0611c65bdd17f1dfee5ac91b30e3fe4dd7dcc625.tar.gz |
  tar xz -C NickelHook --strip-components=1; }

# QuickJS runs the JavaScript widgets: this Qt has no engine recent enough.
export QUICKJS=${QUICKJS:-/opt/quickjs-0.18.0}
if [ ! -f "$QUICKJS/quickjs.o" ]; then
  mkdir -p "$QUICKJS"
  curl -fsSL -o "$QUICKJS/a.zip" https://github.com/quickjs-ng/quickjs/releases/download/v0.18.0/quickjs-amalgam.zip
  echo "6c05066a6b62b483e2ba0f83d7a16688c6958182b214bfd693529434cef84a9e  $QUICKJS/a.zip" | sha256sum -c --quiet
  unzip -o -q "$QUICKJS/a.zip" -d "$QUICKJS"
  "${X}gcc" -std=gnu11 -D_GNU_SOURCE -O2 -march=armv7-a -mtune=cortex-a8 -mfpu=neon -mfloat-abi=hard -mthumb \
    -fPIC -fvisibility=hidden -c "$QUICKJS/quickjs-amalgam.c" -o "$QUICKJS/quickjs.o"
fi

MAKEVARS=(
  NH_QT_MAJOR=5 CROSS_COMPILE="$X" MOC="$P/bin/moc" RCC="$P/bin/rcc"
  QT5CORE_CFLAGS="-isystem $INC -isystem $INC/QtCore" QT5CORE_LIBS="-lQt5Core"
  QT5GUI_CFLAGS="-isystem $INC/QtGui"                 QT5GUI_LIBS="-lQt5Gui"
  QT5WIDGETS_CFLAGS="-isystem $INC/QtWidgets"         QT5WIDGETS_LIBS="-lQt5Widgets"
  QT5SQL_CFLAGS="-isystem $INC/QtSql"                 QT5SQL_LIBS="-lQt5Sql"
  VERSION="${VERSION:-dev}"
)

make NH_QT_MAJOR=5 clean >/dev/null
make -k -j"$(nproc)" "${MAKEVARS[@]}" all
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
