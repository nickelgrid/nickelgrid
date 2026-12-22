#!/bin/bash
# Put the generated sample EPUBs in the emulator's user storage. Nickel
# imports them on its next boot. Run with Nickel stopped.
set -euo pipefail
cd "$(dirname "$0")"
python3 make-sample-books.py ${KOBO:-/opt/kobo}/onboard/Books
