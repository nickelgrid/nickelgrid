#!/bin/bash
# Opens a scaled-down, clickable window on the running emulator (TigerVNC
# through WSLg). Usage: emu/window.sh [scale], e.g. 1/2 or 0.6 (default 2/3).
# A second x11vnc serves the scaled view on port 5901 and maps clicks back to
# full-size coordinates; port 5900 stays full size for the test scripts.
KOBO=${KOBO:-/opt/kobo}; ROOT=$KOBO/root; SIZE=1072x1448; VPORT=5901
LOGS="$(cd "$(dirname "$0")" && pwd)/logs"
SCALE="${1:-2/3}"
pkill -f "x11vnc .*-rfbport $VPORT" 2>/dev/null; pkill -9 -f "vncviewer .*localhost::$VPORT" 2>/dev/null; sleep 1
x11vnc -quiet -localhost -forever -shared -nopw -rfbport "$VPORT" \
  -desktop "Kobo Clara Colour" -scale "$SCALE" \
  -rawfb "map:$ROOT/tmp/fb0.raw@${SIZE}x32:0000ff/00ff00/ff0000" -noxdamage \
  -pipeinput "reopen:cat > $KOBO/touch.fifo" \
  > "$LOGS/x11vnc-window.log" 2>&1 &
sleep 2
DISPLAY="${DISPLAY:-:0}" setsid vncviewer -Shared=1 -AcceptClipboard=0 -SendClipboard=0 \
  "localhost::$VPORT" > "$LOGS/vncviewer.log" 2>&1 < /dev/null &
echo "window open at scale $SCALE (close it or Ctrl+C here to stop)"
wait
