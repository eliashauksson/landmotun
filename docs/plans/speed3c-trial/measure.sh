#!/usr/bin/env bash
# The app's waits at N x N cells of 100 m, before speed step 3c and with it, each program's turn
# after the other's: opening and saving the world at 160 kyr, three times each, and the frames of
# a run with its pictures (--frame-times, a new map of today's default). Results go to $RESULTS.
# Needs a card for the frames. Test run without one: N=256 WORLD=<a world of that size> FRAMES=no
set -euo pipefail
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
n=${N:-4096}
before=1598077   # main before 3c
world=${WORLD:-out/s65/laptop-$n/k160.lmsnap}
out=$PWD/out/speed3c/laptop-$n
results=${RESULTS:-$out/results}
mkdir -p "$out/saved" "$results"
[ -e "$world" ] || { echo "measure: $world is missing, so no times" | tee "$results/io.txt"; exit 1; }
heavy=() timing=() beside=()
if [ -x ~/.claude/tools/heavy.sh ]; then
    heavy=(~/.claude/tools/heavy.sh)
    timing=(~/.claude/tools/heavy.sh --timing)
fi
sed -E "s/^width_m = [0-9.]+/width_m = $((n * 100)).0/; s/^(nx|ny) = [0-9]+/\1 = $n/" \
    configs/default.toml > "$out/map.toml"

# The program from before, from its own checkout, with the libraries that are here already.
old=$out/before
if [ ! -x "$old/build/release/bin/landmotun" ]; then
    rm -rf "$old"
    mkdir -p "$old"
    git archive "$before" | tar -x -C "$old"
    here=()
    for source in build/release/_deps/*-src; do
        name=$(basename "$source" -src)
        here+=("-DFETCHCONTENT_SOURCE_DIR_${name^^}=$PWD/$source")
    done
    (cd "$old" && cmake --preset release "${here[@]}" && "${heavy[@]}" cmake --build --preset release) \
        > "$out/before.log" 2>&1 || { tail -20 "$out/before.log"; exit 1; }
fi

io() {  # CHECKOUT PROGRAM
    (cd "$1" && c++ -O3 -DLM_HUGE_PAGES=1 -std=c++20 -ffp-contract=off -Isrc \
        "$OLDPWD/docs/plans/speed3c-trial/io.cpp" src/core/huge_pages.cpp \
        build/release/src/{session,detail,io,sim,core}/*.a build/release/src/io/*.a \
        build/release/third_party/stb/*.a -lpthread -o "$2")
}
io "$old" "$out/io-before"
io . "$out/io-after"
for turn in 1 2 3; do
    for which in before after; do
        echo "$which, turn $turn: $("${timing[@]}" "$out/io-$which" "$world" "$out/map.toml" "$out/saved" 1 | tail -1)"
    done
done | tee "$results/io.txt"

[ "${FRAMES:-yes}" = yes ] || exit 0
for which in before after; do
    app=build/release/bin/landmotun
    [ "$which" = after ] || app=$old/$app
    "${timing[@]}" python3 tools/python/run_beside.py "$app" --config "$out/map.toml" --frame-times \
        > "$results/frames-$which.txt" 2>&1
    echo "== $which"
    sed -n '/^a run, until/,$p' "$results/frames-$which.txt"
done | tee "$results/runs.txt"
