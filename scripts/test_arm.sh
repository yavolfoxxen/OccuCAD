#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Runs the core tests for the headset processor on a PC, in the emulator (package qemu-user-static).
# Each test is a different process, and some run at the same time. First run scripts/build_core.sh arm64.
# Usage: scripts/test_arm.sh [number of processes]
R=$(cd "$(dirname "$0")/../.." && pwd); O=$R/build/test-arm; mkdir -p "$O"; rm -f "$O"/*
cp "$R/build/core-arm64/core_tests" "$O/core_tests"; export O   # A new build cannot change this copy.
one() { local f="$O/${1// /_}.log" c=0; qemu-aarch64-static "$O/core_tests" "$1" > "$f" 2>&1 < /dev/null || c=$?
  echo "exit $c: $1: $(grep -a 'checks,' "$f" | tail -1)" | tee -a "$O/all.log"; }
export -f one
qemu-aarch64-static "$O/core_tests" --list > "$O/names"
# The slowest test is first. Thus the others can run beside it.
{ grep -x formats "$O/names"; grep -vx formats "$O/names"; } | xargs -d '\n' -P "${1:-$(nproc)}" -I{} bash -c 'one "$1"' _ {}
awk -F'[: ]+' -v n="$(wc -l < "$O/names")" '{++t; for (i = 2; i <= NF; ++i) if ($i == "checks,") c += $(i - 1)} !/^exit 0:.* 0 failures$/ {print "FAILURE " $0; ++bad} END {print t " of " n " tests, " c " checks, " bad + 0 " tests with a failure"; exit bad > 0 || t != n || n == 0}' "$O/all.log"
