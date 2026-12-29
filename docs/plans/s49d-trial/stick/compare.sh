#!/bin/bash
# Compares the three ways of steering of trial-app.patch: compare.sh APP taps|all
# APP is a checkout of a61b0e7 with the patch (the plan's Hand-over makes one).
here=$(cd "$(dirname "$0")" && pwd)
cd "$1" || exit 1
shift
rivers=$(grep -l 'double river_width_m' src/core/*.cpp | head -1)
program=$(mktemp) || exit 1
trap 'rm -f "$program"' EXIT
g++ -O2 -std=c++20 -Isrc -ffunction-sections -Wl,--gc-sections -o "$program" "$here/compare.cpp" \
    src/core/{flight,view2d,view3d,math}.cpp "$rivers" || exit 1
for what in "$@"; do "$program" "$what"; done
