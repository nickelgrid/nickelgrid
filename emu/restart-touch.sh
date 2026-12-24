#!/bin/bash
# Restart only the touch bridge (after editing touch-bridge.py) while Nickel runs.
D=$(cd "$(dirname "$0")" && pwd)
[ "${KOBO_MODEL:-clara}" = vision ] && SIZE=1264x1680 || SIZE=1072x1448
pkill -f "touch/touch-bridge.py .*${KOBO:-/opt/kobo}/"; sleep 0.5
setsid nohup python3 "$D/touch/touch-bridge.py" --size "$SIZE" \
  --fifo ${KOBO:-/opt/kobo}/touch.fifo --dev ${KOBO:-/opt/kobo}/root/dev/input/event1 \
  --log "$D/logs/touch.log" >/dev/null 2>&1 < /dev/null &
sleep 0.5; pgrep -f 'touch/touch-bridge.py' >/dev/null && echo "touch bridge restarted"
