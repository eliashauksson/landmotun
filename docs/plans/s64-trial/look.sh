#!/usr/bin/env bash
# The look page of S64, out/s64/look.html: the default map (seed 1) with the default from
# before this step and with today's, at the same places and scale. A world that is there
# already is kept if its config is the same.
# Usage: docs/plans/s64-trial/look.sh        (from anywhere; needs a release build; about 3 minutes)
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
lmcli=build/release/bin/lmcli
out=out/s64/look-page
mkdir -p "$out"

world() {   # world NAME: NAME-480.lmsnap and NAME-500.lmsnap from NAME.new.toml
    if ! cmp -s "$out/$1.new.toml" "$out/$1.toml"; then
        rm -f "$out/$1"-*.lmsnap
        mv "$out/$1.new.toml" "$out/$1.toml"
    fi
    rm -f "$out/$1.new.toml"
    [ -e "$out/$1-480.lmsnap" ] || { "$lmcli" run "$out/$1.toml" --years 480000 --save "$out/$1.part.lmsnap" --routing > "$out/$1-480.txt"
        mv "$out/$1.part.lmsnap" "$out/$1-480.lmsnap"; }
    [ -e "$out/$1-500.lmsnap" ] || { "$lmcli" run "$out/$1.toml" --from "$out/$1-480.lmsnap" --years 20000 --save "$out/$1.part.lmsnap" --routing > "$out/$1-500.txt"
        mv "$out/$1.part.lmsnap" "$out/$1-500.lmsnap"; }
}
git show 2fb7f93:configs/default.toml > "$out/old.new.toml"
cp configs/default.toml "$out/new.new.toml"
world old
world new

picture() {   # picture WORLD PLACE LEVEL I0 J0 I1 J1
    "$lmcli" detail "$out/${1%-*}.toml" --from "$out/$1.lmsnap" --level "$3" --cells "$4" "$5" "$6" "$7" --out "$out/$1-$2" > /dev/null
}
for w in old-500 new-500 new-480; do
    picture "$w" map -1 0 0 511 511
    picture "$w" valley -4 112 432 176 496
    picture "$w" coast -4 200 20 264 84
done
tools/.venv/bin/python -I docs/plans/s64-trial/look.py "$out" out/s64/look.html
