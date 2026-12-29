#!/bin/bash
# S49d trial: the throwaway app with the middle model, in a world of 512 x 512 cells (S57, 500 kyr).
# Another world: fly.sh FILE.lmsnap
here=$(cd "$(dirname "$0")" && pwd)
LM_TRIAL_WORLD=${1:-~/Documents/landmotun/out/s57/look/new.lmsnap} exec "$here/app/build/release/bin/landmotun"
