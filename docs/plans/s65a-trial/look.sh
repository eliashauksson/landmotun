#!/usr/bin/env bash
# The worlds of S65a's look, in out/s65a/look/, with the program of this branch:
#   1-sea-lowest   the default map at 480 kyr, before the sea rises (about 30 s)
#   2-hollow       seed 6, 102.4 km, at 480 kyr (about 3 minutes)
# A world is made again when the program's code or its config has changed.
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
look=out/s65a/look
mkdir -p "$look"
make_world() { # make_world <name> <sed script on the default config>
    local base=$look/$1
    sed "$2" configs/default.toml > "$base.toml"
    { cat "$base.toml"; git rev-parse HEAD:src HEAD:apps/lmcli; } > "$base.new"
    if [ ! -e "$base.lmsnap" ] || ! cmp -s "$base.new" "$base.made-of"; then
        build/release/bin/lmcli run "$base.toml" --years 480000 --save "$base.part.lmsnap" > "$base.log"
        mv "$base.part.lmsnap" "$base.lmsnap"
    fi
    mv "$base.new" "$base.made-of"
    echo "$base.lmsnap"
}
make_world 1-sea-lowest ''
make_world 2-hollow 's/^width_m = [^ ]*/width_m = 102400.0/; s/^n\([xy]\) = [^ ]*/n\1 = 1024/; s/^seed = [^ ]*/seed = 6/'
