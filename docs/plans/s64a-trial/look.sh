#!/usr/bin/env bash
# The world of S64a's look: seed 6 on a map of 102.4 km (1024 cells a side), whose large hollow
# inland stayed a lake before this step, at 497 kyr. out/s64a/seed-6-497.lmsnap, 0.1 GB or less.
# A world that is there already is kept if its config and the program's code are the same.
# Usage: docs/plans/s64a-trial/look.sh        (from anywhere; needs a release build)
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
out=out/s64a
mkdir -p "$out"
sed -e 's/^width_m = [^ ]*/width_m = 102400.0/' -e 's/^nx = [^ ]*/nx = 1024/' \
    -e 's/^ny = [^ ]*/ny = 1024/' -e 's/^seed = [^ ]*/seed = 6/' configs/default.toml > "$out/seed-6.new.toml"
{ cat "$out/seed-6.new.toml"; git rev-parse HEAD:src HEAD:apps/lmcli; } > "$out/seed-6.new.made-of"
if ! cmp -s "$out/seed-6.new.made-of" "$out/seed-6.made-of"; then
    rm -f "$out/seed-6-497.lmsnap"
fi
mv "$out/seed-6.new.toml" "$out/seed-6.toml"
mv "$out/seed-6.new.made-of" "$out/seed-6.made-of"
if [ ! -e "$out/seed-6-497.lmsnap" ]; then
    build/release/bin/lmcli run "$out/seed-6.toml" --years 497000 --save "$out/seed-6.part.lmsnap" --routing > "$out/seed-6.txt"
    mv "$out/seed-6.part.lmsnap" "$out/seed-6-497.lmsnap"
fi
ls -lh "$out/seed-6-497.lmsnap"
