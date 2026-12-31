#!/usr/bin/env bash
# Puts the worlds of S65's sitting into one folder, out/s65/look/, under names that say what
# they are. They are links: nothing is copied or changed.
set -euo pipefail
cd "$(dirname "$0")/../../.."
look=out/s65/look
mkdir -p "$look"
top=$(readlink -f out)
link() { # link <name> <world>...: the first of the worlds that is there
    local name=$1 w; shift
    for w in "$@"; do
        [ -e "$w" ] && { ln -sfn "$top/${w#out/}" "$look/$name.lmsnap"; return; }
    done
    echo "look: no world for $name, looked for: $*"
}
link 1-sea-lowest out/s64a/default-480.lmsnap
link 2-sinking-plain out/s64a/runs/*/h497.lmsnap
link 3-filled-hollow out/s64a/seed-6-497.lmsnap
link 4-largest out/s65/laptop-4096/k160.lmsnap
echo "look: on the page Worlds, open $look/"
