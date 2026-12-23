#!/bin/bash
# Builds a release of NickelGrid and puts it on the website.
# Run inside WSL from the project folder:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash release.sh 0.1.0
#
# It builds with that version for Kobo software 6 and 5.18 (build.sh, Kobo.tgz)
# and 4.23 or later (build4.sh, KoboRoot.tgz), copies both to files/ in the website's checkout and
# writes files/manifest.json there, which the installer reads for the version
# and each package's size, checksum, tested software and range (from, below). The website is the
# nickelgrid/nickelgrid.github.io repo, checked out next to this one (or set
# SITE_DIR); commit and push it there to publish. The widget packs are copied
# there too (release-widgets.py).
#
# --no-build packages what is already in dist/.
set -euo pipefail
cd "$(dirname "$0")"
SITE_DIR="${SITE_DIR:-../nickelgrid.github.io}"
[ -d "$SITE_DIR" ] || { echo "no website checkout at $SITE_DIR (set SITE_DIR)"; exit 1; }

# Kobo software versions this release was checked on (every feature on).
TESTED='"6.1.286258"'
# In the emulator only: Kobo and Tolino 5.18, and 4.40 and 4.46.
EMULATOR_56='"5.18.270971", "5.18.264769"'
EMULATOR_4='"4.40.23081", "4.46.23852"'

build=1
version=""
for a in "$@"; do
  case "$a" in
    --no-build) build=0 ;;
    -*) echo "unknown option $a"; exit 1 ;;
    *) version="$a" ;;
  esac
done
[ -n "$version" ] || version=$(git describe --tags --always --dirty 2>/dev/null || echo dev)
[[ "$version" =~ ^[A-Za-z0-9._+-]+$ ]] || { echo "bad version '$version'"; exit 1; }

if [ "$build" = 1 ]; then
  VERSION="$version" bash build.sh
  VERSION="$version" bash build4.sh
fi

# A package must hold only the plugin. Version 6 extracts its package into
# /usr/local/Kobo, version 4 into /.
mkdir -p "$SITE_DIR"/files
publish() { # file, the plugin's path in it
  [ -f "dist/$1" ] || { echo "no dist/$1: build first"; exit 1; }
  local contents; contents=$(tar tzf "dist/$1" | grep -v '/$' | sed 's#^\./##')
  [ "$contents" = "$2" ] || { echo "unexpected contents of $1: $contents"; exit 1; }
  cp "dist/$1" "$SITE_DIR/files/$1"
}
publish Kobo.tgz imageformats/libnickelgrid.so
publish KoboRoot.tgz usr/local/Kobo/imageformats/libnickelgrid.so
size() { stat -c %s "$SITE_DIR/files/$1"; }
sum() { sha256sum "$SITE_DIR/files/$1" | cut -d' ' -f1; }

cat > "$SITE_DIR"/files/manifest.json <<EOF
{
  "version": "$version",
  "released": "$(date -u +%Y-%m-%d)",
  "packages": [
    {
      "from": "5.18.0",
      "below": "7.0.0",
      "file": "Kobo.tgz",
      "size": $(size Kobo.tgz),
      "sha256": "$(sum Kobo.tgz)",
      "tested_firmware": [$TESTED],
      "emulator_firmware": [$EMULATOR_56]
    },
    {
      "from": "4.23.0",
      "below": "5.0.0",
      "file": "KoboRoot.tgz",
      "size": $(size KoboRoot.tgz),
      "sha256": "$(sum KoboRoot.tgz)",
      "tested_firmware": [],
      "emulator_firmware": [$EMULATOR_4]
    }
  ]
}
EOF
python3 release-widgets.py "$SITE_DIR"
echo "$SITE_DIR/files: NickelGrid $version"
(cd "$SITE_DIR/files" && sha256sum Kobo.tgz KoboRoot.tgz)
