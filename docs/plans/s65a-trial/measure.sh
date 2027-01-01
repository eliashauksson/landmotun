#!/usr/bin/env bash
# How long a step takes while the sea rises, at N x N cells of 100 m, before S65a and with it:
# three times two steps each, in turn, from the same world. S65's program and its world at 160 kyr
# lie in out/s65/laptop-4096/ (docs/out-folder.md). Results go to $RESULTS/steps.txt.
# Test run: N=256 OLD=<an older lmcli> START=<a world of that size at 160 kyr> docs/plans/s65a-trial/measure.sh
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
n=${N:-4096}
old=${OLD:-out/s65/laptop-$n/lmcli}
start=${START:-out/s65/laptop-$n/k160.lmsnap}
out=out/s65a/laptop-$n
results=${RESULTS:-$out/results}
mkdir -p "$out" "$results"
for file in "$old" "$start"; do
    [ -e "$file" ] || { echo "measure: $file is missing, so no times" | tee "$results/steps.txt"; exit 1; }
done
heavy() { if [ -x ~/.claude/tools/heavy.sh ]; then ~/.claude/tools/heavy.sh "$@"; else [ "$1" != --timing ] || shift; "$@"; fi; }
cp -u build/release/bin/lmcli "$out/lmcli"
sed "s/^width_m = [0-9.]*/width_m = ${n}00.0/; s/^nx = [0-9]*/nx = $n/; s/^ny = [0-9]*/ny = $n/" \
    configs/default.toml > "$out/map.toml"
rising=$out/k184.lmsnap   # the sea at -72 m and rising
[ -e "$rising" ] || { heavy "$old" run "$out/map.toml" --from "$start" --years 24000 --save "$out/part.lmsnap" > "$out/k184.log"; mv "$out/part.lmsnap" "$rising"; }
for turn in 1 2 3; do for program in "$old" "$out/lmcli"; do
    echo "-- turn $turn, $program"
    heavy --timing bash -c 'time "$@"' _ "$program" run "$out/map.toml" --from "$rising" --years 2000 --save "$out/part.lmsnap"
done; done > "$results/steps.txt" 2>&1
rm -f "$out/part.lmsnap"   # made by this script
grep -E "^-- |^  deltas|^real" "$results/steps.txt"
