#!/usr/bin/env bash
# How long a step takes at N x N cells of 100 m before speed step 3a and with it: two steps each,
# three times in turn, from worlds at 60 and 160 kyr; the peak memory; and that both programs
# leave the same land. Before is S65a's program, which lies with the worlds in out/ on the laptop
# (docs/out-folder.md). Results go to $RESULTS/times.txt.
# Test run: N=256 OLD=<an older lmcli> WORLDS="<a world of that size> ..." docs/plans/speed3-trial/measure.sh
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
n=${N:-4096}
old=${OLD:-out/s65a/laptop-$n/lmcli}
worlds=${WORLDS:-out/s65/laptop-$n/k60.lmsnap out/s65/laptop-$n/k160.lmsnap}
out=${OUT:-out/speed3/laptop-$n}   # must not be the folder of OLD
results=${RESULTS:-$out/results}
mkdir -p "$out" "$results"
for file in "$old" $worlds; do
    [ -e "$file" ] || { echo "measure: $file is missing, so no times" | tee "$results/times.txt"; exit 1; }
done
cp -u build/release/bin/lmcli "$out/lmcli"
timing=()
[ ! -x ~/.claude/tools/heavy.sh ] || timing=(~/.claude/tools/heavy.sh --timing)
"${timing[@]}" tools/.venv/bin/python docs/plans/speed3-trial/measure.py "$n" "$old" "$out/lmcli" "$out" $worlds |
    tee "$results/times.txt"
