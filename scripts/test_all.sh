#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the core for a PC and runs all PC tests at the same time.
# Usage: scripts/test_all.sh    The full output is in ../build/test/.
REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); O=$R/build/test; G=${GODOT:-$R/tools/godot/godot}; B=$R/build/core-host
mkdir -p "$O"; rm -f "$O"/*; cd "$REPO" || exit 1
python3 scripts/check_docs.py || touch "$O/failed"
[ -f "$B/build.ninja" ] || cmake -G Ninja -S . -B "$B" -DOCCT_DIR="$R/build/occt-host-install" > "$O/cmake.log" || exit 1
ninja -C "$B" vrcad core_tests core_fuzz core_parts core_mix core_change sketch_fuzz mesh_tests > "$O/build.log" 2>&1 || { grep -E 'error' "$O/build.log"; exit 1; }
cloud/build.sh host > "$O/cloud_build.log" 2>&1 || { echo "FAILURE cloud/build.sh"; tail -5 "$O/cloud_build.log"; touch "$O/failed"; }
sculpt/build.sh host > "$O/clay_build.log" 2>&1 || { echo "FAILURE sculpt/build.sh"; tail -5 "$O/clay_build.log"; touch "$O/failed"; }
photo/build.sh host > "$O/photo_build.log" 2>&1 || { echo "FAILURE photo/build.sh"; tail -5 "$O/photo_build.log"; touch "$O/failed"; }
strength/build.sh host > "$O/strength_build.log" 2>&1 || { echo "FAILURE strength/build.sh"; tail -5 "$O/strength_build.log"; touch "$O/failed"; }
net/build.sh host > "$O/net_build.log" 2>&1 || { echo "FAILURE net/build.sh"; tail -5 "$O/net_build.log"; touch "$O/failed"; }
timeout 300 "$G" --headless --path app --import > "$O/import.log" 2>&1
run() { local n=$1 c=0; shift; timeout "${LIMIT:-300}" "$@" > "$O/$n.log" 2>&1 || c=$?
  if [ $c != 0 ] || grep -q 'SCRIPT ERROR' "$O/$n.log"; then echo "FAILURE $n (exit code $c)"; grep -E 'FAIL|SCRIPT ERROR|faults' "$O/$n.log" | head -10; touch "$O/failed"
  else echo "OK $n: $(grep -E 'checks|faults' "$O/$n.log" | tail -1)"; fi; }
run cloud_tests "$R/build/cloud-host/cloud_tests" &
run mesh_tests "$(find "$B" -name mesh_tests -type f | head -1)" 300 "$RANDOM" &
run clay_tests "$R/build/clay-host/clay_tests" &
run photo_tests "$R/build/photo-host/photo_tests" &
run strength_tests "$R/build/strength-host/strength_tests" &
run net_tests "$R/build/net-host/net_tests" &
S=$((RANDOM + 1)); for i in 0 1; do run "fuzz_$((S + 100 * i))" "$B/core_fuzz" $((S + 100 * i)) 14 & done
run "sketches_$S" "$B/sketch_fuzz" "$S" 30 &
run "parts_$S" "$B/core_parts" "$S" 4 30 &
run "mix_$S" "$B/core_mix" "$S" 8 &
run "change_$S" "$B/core_change" "$S" 20 &
wait
# The groups of the core tests run at the same time. Each one has its own folder, because they write files.
"$B/core_tests" --list > "$O/groups.txt"
group() { D=$(mktemp -d); cd "$D"; timeout 600 "$1" "$2" > log 2>&1 || { echo "FAILURE core_tests, group $2 (exit code $?)"; grep FAIL log | head -5; touch "$3/failed"; }; cd /; rm -rf "$D"; }; export -f group
tr '\n' '\0' < "$O/groups.txt" | xargs -0 -P "$(nproc)" -I{} bash -c 'group "$@"' _ "$B/core_tests" {} "$O"
echo "Core tests: $(wc -l < "$O/groups.txt") groups"
# The tests that simulate the hands, the controllers or the voice do not run (decision of the project owner, 2027-01-01).
# The app tests run at the same time. Each one has its own folder for user://, because they write the same automatic file.
rm -rf "$O/user"
for t in $(cat scripts/direct_tests.txt); do XDG_DATA_HOME=$(mkdir -p "$O/user/$(basename "$t")"; cd "$O/user/$(basename "$t")"; pwd) run "$(basename "$t")" "$G" --headless --path app -s "res://$t.gd" & done
wait
[ ! -e "$O/failed" ]
