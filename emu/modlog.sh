#!/bin/bash
# Print NickelHook / NickelHomeUI lines from the running emulator's syslog.
# --wait N: poll up to N seconds until the home tree has been dumped (or the
# plugin failed), then print.
cd "$(dirname "$0")"
filter() { bash logread.sh 2>/dev/null | grep -E 'NickelHomeUI|NickelHook'; }
if [ "${1:-}" = --wait ]; then
  end=$(( $(date +%s) + ${2:-120} ))
  while [ "$(date +%s)" -lt "$end" ]; do
    filter | grep -qE 'wrote .*home-tree|compatibility failure|fatal|uninstall' && break
    sleep 3
  done
fi
filter | cut -c1-240
