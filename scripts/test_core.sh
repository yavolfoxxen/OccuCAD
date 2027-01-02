#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Runs the core tests on a PC. Each group is a different process, and some groups run at the same time. First run scripts/build_core.sh host.
# Usage: scripts/test_core.sh [folder for the output] [number of processes]
R=$(cd "$(dirname "$0")/../.." && pwd); O=${1:-$R/build/test-core}; T=$R/build/core-host/core_tests; export O T
mkdir -p "$O"; rm -f "$O"/group_*.log; "$T" --list > "$O/groups.txt" || exit 1
group() { local f="$O/group_${1// /_}.log" c=0; timeout 600 "$T" "$1" > "$f" 2>&1 < /dev/null || c=$?
  [ $c = 0 ] || { echo "FAILURE core_tests, group $1 (exit code $c)"; grep -a FAIL "$f" | head -5; echo "exit code $c" >> "$f"; }; }; export -f group
xargs -d '\n' -P "${2:-$(nproc)}" -I{} bash -c 'group "$1"' _ {} < "$O/groups.txt"
cat "$O"/group_*.log | awk -v n="$(wc -l < "$O/groups.txt")" '/^[0-9]+ checks, [0-9]+ failures$/ {++t; c += $1; f += $3} /^exit code / {++bad} END {print "Core tests: " t " of " n " groups, " c " checks, " f " failures"; exit bad > 0 || f > 0 || t != n || n == 0}'
