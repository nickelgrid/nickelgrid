#!/bin/bash
# Show what Nickel (pid 1 in its namespace) did just before a crash.
L=${1:-/opt/kobo/strace.log}
grep -an -- '--- SIGSEGV\|si_signo=SIGSEGV\|uncaught target signal' "$L" | head -3
n=$(grep -an -- '--- SIGSEGV\|si_signo=SIGSEGV\|uncaught target signal' "$L" | head -1 | cut -d: -f1)
[ -n "$n" ] || n=$(wc -l < "$L")
s=$(( n > 400 ? n - 400 : 1 ))
sed -n "${s},${n}p" "$L" | grep -avE 'clock_gettime|futex|mprotect|madvise|brk\(|gettid|getpid|rt_sigprocmask|sched_yield|mmap2|munmap' | tail -40 | cut -c1-230
