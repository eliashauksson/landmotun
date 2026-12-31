#!/usr/bin/env bash
# S65's measurements on the laptop, called by the hand-over. Results go to $RESULTS, the
# large world (about 3 GB) to out/s65/. What is there already is not made again.
#   1. S47a: braided reaches on S64a's worlds, at high sea and at the lowest sea
#   2. a world of 4096 x 4096 cells of 100 m to 60 and 160 kyr (the sea at -90 m and
#      falling both times), and how long a step takes there, three times two steps
#   3. the app on a new map of that size: pictures a second, and its peak memory
#   4. the window checks on the real card
# Test run with few cells: N=256 docs/plans/s65-trial/measure.sh
set -euo pipefail
cd "$(dirname "$0")/../../.."
n=${N:-4096}
out=out/s65/laptop-$n
results=${RESULTS:-$out/results}
mkdir -p "$out" "$results"
failed=0   # a measurement that fails doesn't stop the others, but the script ends with 1
py=tools/.venv/bin/python
heavy() { if [ -x ~/.claude/tools/heavy.sh ]; then ~/.claude/tools/heavy.sh "$@"; else [ "$1" != --timing ] || shift; "$@"; fi; }
cp -u build/release/bin/lmcli "$out/lmcli"
sed "s/^width_m = [0-9.]*/width_m = ${n}00.0/; s/^nx = [0-9]*/nx = $n/; s/^ny = [0-9]*/ny = $n/" \
    configs/default.toml > "$out/map.toml"

echo "== 1. Braided reaches"
worlds=()
# t48 and t50 are the runs at 480 kyr (the lowest sea) and 500 kyr (high sea).
for w in out/s64a/runs/*/t50.lmsnap out/s64a/runs/*/t48.lmsnap out/s64a/default-500.lmsnap out/s64a/default-480.lmsnap; do
    if [ -e "$w" ]; then worlds+=("$w"); else echo "not there: $w" | tee -a "$results/braid.txt"; fi
done
if [ ${#worlds[@]} -gt 0 ]; then
    $py docs/plans/s65-trial/braid_reaches.py "${worlds[@]}" | tee -a "$results/braid.txt"
fi

echo "== 2. Steps at $n x $n cells"
[ -e "$out/k60.lmsnap" ] || { heavy "$out/lmcli" run "$out/map.toml" --years 60000 --save "$out/part.lmsnap" > "$out/k60.log"; mv "$out/part.lmsnap" "$out/k60.lmsnap"; }
[ -e "$out/k160.lmsnap" ] || { heavy "$out/lmcli" run "$out/map.toml" --from "$out/k60.lmsnap" --years 100000 --save "$out/part.lmsnap" > "$out/k160.log"; mv "$out/part.lmsnap" "$out/k160.lmsnap"; }
for turn in 1 2 3; do for k in 60 160; do
    echo "-- turn $turn, two steps from $k kyr"
    heavy --timing "$out/lmcli" run "$out/map.toml" --from "$out/k$k.lmsnap" --years 2000 --save "$out/part.lmsnap"
done; done > "$results/steps.txt" 2>&1
rm -f "$out/part.lmsnap"   # made by this script

echo "== 3. The app at $n x $n cells"
$py -c '
import resource, subprocess, sys
code = subprocess.run(sys.argv[1:]).returncode
print("peak memory of the largest process, GiB:", round(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss / 2**20, 2))
sys.exit(code)' $( [ -x ~/.claude/tools/heavy.sh ] && echo ~/.claude/tools/heavy.sh --timing ) \
    python3 tools/python/run_beside.py build/release/bin/landmotun --config "$out/map.toml" --frame-times \
    > "$results/app.txt" 2>&1 || { echo "the app's measurement failed, see app.txt"; failed=1; }
tail -n 12 "$results/app.txt"

echo "== 4. Window checks on the graphics card"
for check in --smoke --check-shading; do
    python3 tools/python/run_hidden.py build/release/bin/landmotun $check > "$results/check$check.txt" 2>&1 \
        && echo "$check: OK" || { echo "$check: FAILED"; tail -n 3 "$results/check$check.txt"; failed=1; }
done
exit $failed
