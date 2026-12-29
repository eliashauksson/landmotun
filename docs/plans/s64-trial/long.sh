#!/usr/bin/env bash
# One world of the check on to 2 Myr: a snapshot at each high sea, 7 kyr after the rise, from
# 497 to 1997 kyr, and the sea and the ground in them.
# Usage: docs/plans/s64-trial/long.sh RUN_FOLDER OUT_FOLDER [CORE]     (RUN_FOLDER has config.toml and h497)
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
run=$1 out=$2 core=${3:-0}
mkdir -p "$out"
ln -sf "$(realpath "$run")/h497.lmsnap" "$out/h497.lmsnap"
for kyr in $(seq 597 100 1997); do
    [ -e "$out/h$kyr.lmsnap" ] && continue
    taskset -c "$core" build/release/bin/lmcli run "$run/config.toml" --from "$out/h$((kyr - 100)).lmsnap" \
        --years 100000 --save "$out/part.lmsnap" --routing > "$out/h$kyr.txt"
    mv "$out/part.lmsnap" "$out/h$kyr.lmsnap"
done
files=("$out"/h497.lmsnap)
for kyr in $(seq 597 100 1997); do files+=("$out/h$kyr.lmsnap"); done
tools/.venv/bin/python -I tools/python/study_sea.py --jobs 2 --snapshots "${files[@]}" | tee "$out/table.md"
echo "largest |residual| / limit: $(sed -n 's/^ *|residual| \/ limit *//p' "$out"/h*.txt | sort -g | tail -1)"
