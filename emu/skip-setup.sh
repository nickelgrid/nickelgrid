#!/bin/bash
# Skip Nickel's first-run setup (which needs Wi-Fi and a Kobo account) by
# adding a local, offline user to KoboReader.sqlite. Nickel must be stopped.
# If the database doesn't exist yet, start the emulator once so Nickel
# creates it, stop it, then run this.
#   wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/skip-setup.sh
#   KOBO_SIDELOADED=1 ...  also turns on sideloaded mode (no store/Home tab,
#                          the library is the start page)
set -euo pipefail
ONBOARD=${KOBO:-/opt/kobo}/onboard
DB=$ONBOARD/.kobo/KoboReader.sqlite
CONF="$ONBOARD/.kobo/Kobo/Kobo eReader.conf"
command -v sqlite3 >/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y -qq sqlite3 >/dev/null
[ -f "$DB" ] || { echo "No $DB yet: start the emulator once, then stop it and rerun."; exit 1; }
if pgrep -f 'arm-binfmt-P /usr/local/Kobo/nickel' >/dev/null; then
  echo "Nickel is running; stop it first (emu/stop.sh)."; exit 1
fi

# ___DeviceID must stay NULL: Nickel 6 stores it encrypted, and a value it
# can't decrypt makes it show a "Critical Error ... Sign out" (wipe) dialog
# on every boot.
sqlite3 "$DB" <<'SQL'
INSERT OR IGNORE INTO user (UserID, UserKey, UserDisplayName, UserEmail, HasMadePurchase)
VALUES ('emu-local-user', 'emu-local-key', 'Emulator', 'emulator@localhost', 0);
UPDATE user SET ___DeviceID = NULL WHERE UserID = 'emu-local-user';
SQL
echo "users: $(sqlite3 "$DB" 'SELECT UserDisplayName FROM user;' | tr '\n' ' ')"

# Optional sideloaded mode, written into [ApplicationPreferences].
mode=false; [ "${KOBO_SIDELOADED:-0}" = 1 ] && mode=true
mkdir -p "$(dirname "$CONF")"; touch "$CONF"
python3 - "$CONF" "$mode" <<'PY'
import sys
path, val = sys.argv[1], sys.argv[2]
sec, key = "[ApplicationPreferences]", "SideloadedMode"
out, insec, done = [], False, False
for l in open(path, encoding="utf-8").read().splitlines():
    if l.startswith("["):
        if insec and not done:
            out.append(f"{key}={val}"); done = True
        insec = (l.strip() == sec)
    elif insec and l.split("=", 1)[0] == key:
        l = f"{key}={val}"; done = True
    out.append(l)
if not done:
    if not insec:
        out += ["", sec] if out else [sec]
    out.append(f"{key}={val}")
open(path, "w", encoding="utf-8").write("\n".join(out) + "\n")
PY
echo "sideloaded mode: $mode"
# Without a language, software 5 stops at its list of languages.
grep -q '^CurrentLocale=' "$CONF" || sed -i 's/^\[ApplicationPreferences\]$/&\nCurrentLocale=en/' "$CONF"
