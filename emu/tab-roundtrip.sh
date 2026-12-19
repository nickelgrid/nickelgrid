#!/bin/bash
# With Nickel running on Home: snapshot Home, switch to My Books, snapshot,
# switch back, snapshot. Writes logs/rt-{1-home,2-books,3-home}.jpg.
# Screens settle slowly under emulation, hence the long pauses.
cd "$(dirname "$0")"
tap() { python3 touch/vnctap.py tap "$1" "$2" >/dev/null; }
snap() { sleep "${2:-8}"; vncsnapshot -quiet -allowblank localhost:0 "logs/rt-$1.jpg" >/dev/null 2>&1; echo "logs/rt-$1.jpg"; }
tap 290 1042            # dismiss the first-run "Got it" tip if it is up
snap 1-home 6
tap 402 1400; snap 2-books 12
tap 134 1400; snap 3-home 12
