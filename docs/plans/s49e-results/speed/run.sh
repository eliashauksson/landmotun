#!/usr/bin/env bash
# The flights' frame times on the laptop, with and without the skip (NEARBY,
# src/core/view3d.hpp) and without rivers. From the root of a clean worktree of this
# branch: docs/plans/s49e-results/speed/run.sh
# Applies switches.patch for the build and takes it back at the end. Writes beside itself.
set -uo pipefail
here=docs/plans/s49e-results/speed
git diff --quiet || { echo "the worktree has changes" >&2; exit 1; }
git apply "$here/switches.patch" || exit 1
trap 'git apply -R '"$here/switches.patch" EXIT
cmake --preset release > /dev/null && cmake --build --preset release || exit 1
times() {  # name, cells, switch
    env LM_FLIGHT_ONLY=1 "$3"=1 python3 tools/python/run_beside.py build/release/bin/landmotun \
        --config "$PWD/docs/plans/s49d-trial/flight-$2.toml" --frame-times > "$here/$1-$2.txt" 2>&1
    echo "exit $? for $1, $2" | tee -a "$here/$1-$2.txt"
}
times skip 4096 LM_NONE
times no-skip 4096 LM_NO_SKIP
times skip-again 4096 LM_NONE
times no-rivers 4096 LM_NO_RIVERS
times skip 1024 LM_NONE
