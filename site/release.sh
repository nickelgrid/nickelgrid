#!/bin/bash
# Builds a release of NickelGrid and puts it on the website.
# Run inside WSL from the project folder:
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash site/release.sh 0.1.0
#
# It builds with that version (build.sh), copies dist/Kobo.tgz to
# site/files/Kobo.tgz and writes site/files/manifest.json, which the
# installer reads for the version, size, checksum and the Kobo software
# versions the release was tested on. Then commit site/ and publish it, for
# example with GitHub Pages serving the site/ folder.
#
# --no-build packages the dist/Kobo.tgz already there.
set -euo pipefail
cd "$(dirname "$0")/.."

# Kobo software versions this release was checked on (every feature on).
TESTED_FIRMWARE=("6.1.286258")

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
fi
[ -f dist/Kobo.tgz ] || { echo "no dist/Kobo.tgz: build first"; exit 1; }

# The package must hold only the plugin, under imageformats/ (Kobo software 6
# extracts it into /usr/local/Kobo).
contents=$(tar tzf dist/Kobo.tgz)
[ "$contents" = "imageformats/libnickelgrid.so" ] || { echo "unexpected package contents: $contents"; exit 1; }

mkdir -p site/files
cp dist/Kobo.tgz site/files/Kobo.tgz
size=$(stat -c %s site/files/Kobo.tgz)
sum=$(sha256sum site/files/Kobo.tgz | cut -d' ' -f1)
tested=$(printf '"%s", ' "${TESTED_FIRMWARE[@]}"); tested="[${tested%, }]"

cat > site/files/manifest.json <<EOF
{
  "version": "$version",
  "file": "Kobo.tgz",
  "size": $size,
  "sha256": "$sum",
  "tested_firmware": $tested,
  "released": "$(date -u +%Y-%m-%d)"
}
EOF
echo "site/files: NickelGrid $version, $size bytes, sha256 $sum"
