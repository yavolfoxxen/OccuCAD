#!/bin/bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Builds the core for a PC and runs all PC tests at the same time.
# Usage: scripts/test_all.sh    The full output is in ../build/test/.
REPO=$(cd "$(dirname "$0")/.." && pwd); R=$(dirname "$REPO"); O=$R/build/test; G=${GODOT:-$R/tools/godot/godot}; B=$R/build/core-host
mkdir -p "$O"; rm -f "$O"/*; cd "$REPO" || exit 1
python3 scripts/check_docs.py || touch "$O/failed"
[ -f "$B/build.ninja" ] || cmake -G Ninja -S . -B "$B" -DOCCT_DIR="$R/build/occt-host-install" > "$O/cmake.log" || exit 1
ninja -C "$B" vrcad core_tests core_fuzz core_parts mesh_tests > "$O/build.log" 2>&1 || { grep -E 'error' "$O/build.log"; exit 1; }
cloud/build.sh host > "$O/cloud_build.log" 2>&1 || { echo "FAILURE cloud/build.sh"; tail -5 "$O/cloud_build.log"; touch "$O/failed"; }
sculpt/build.sh host > "$O/clay_build.log" 2>&1 || { echo "FAILURE sculpt/build.sh"; tail -5 "$O/clay_build.log"; touch "$O/failed"; }
timeout 300 "$G" --headless --path app --import > "$O/import.log" 2>&1
run() { local n=$1 c=0; shift; timeout 300 "$@" > "$O/$n.log" 2>&1 || c=$?
  if [ $c != 0 ] || grep -q 'SCRIPT ERROR' "$O/$n.log"; then echo "FAILURE $n (exit code $c)"; grep -E 'FAIL|SCRIPT ERROR|faults' "$O/$n.log" | head -10; touch "$O/failed"
  else echo "OK $n: $(grep -E 'checks|faults' "$O/$n.log" | tail -1)"; fi; }
run core_tests "$B/core_tests" &
run cloud_tests "$R/build/cloud-host/cloud_tests" &
run mesh_tests "$(find "$B" -name mesh_tests -type f | head -1)" 300 "$RANDOM" &
run clay_tests "$R/build/clay-host/clay_tests" &
S=$((RANDOM + 1)); for i in 0 1; do run "fuzz_$((S + 100 * i))" "$B/core_fuzz" $((S + 100 * i)) 14 & done
run "parts_$S" "$B/core_parts" "$S" 4 30 &
wait
# The tests that simulate the hands, the controllers or the voice do not run (decision of the project owner, 2027-01-01).
for t in app/tests/cad_node_test.gd app/tests/part_test.gd app/tests/sketch_tools_test.gd app/tests/start_test.gd app/cloud/test/cloud_node_test.gd app/sculpt/test/clay_keep_test.gd app/sculpt/test/clay_hollow_test.gd app/sculpt/test/clay_mask_test.gd; do run "$(basename "$t" .gd)" "$G" --headless --path app -s "res://${t#app/}" & done
wait
[ ! -e "$O/failed" ]
