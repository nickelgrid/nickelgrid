#!/bin/bash
# Show context around Nickel's first power-management calls in the trace.
L=${1:-/opt/kobo/strace.log}
n=$(grep -an '/sys/power' "$L" | head -1 | cut -d: -f1)
echo "first /sys/power at line $n"
sed -n "$((n-60)),$((n+25))p" "$L" | grep -avE 'clock_gettime|futex|mprotect|madvise|brk\(|mmap|munmap' | cut -c1-220
echo "== distinct /sys and /dev paths touched (any result)"
grep -aoE '"(/sys|/dev)/[^"]*"' "$L" | sort | uniq -c | sort -rn | head -40
