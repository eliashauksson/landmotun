#!/usr/bin/env bash
# Runs a program that opens windows in a cloud session, which has no screen and no
# graphics card: on a made-up screen of its own, drawn by the processor. On a computer
# with a desktop use tools/python/run_hidden.py, which draws on the real card.
#
# Usage: tools/cloud-window.sh build/release/bin/landmotun --smoke
#
# Mesa's software renderer says that it has OpenGL 4.5, and the app asks for 4.6: it
# has what the app needs, so it is told to say 4.6. The app itself has to be allowed to
# draw without a card (--allow-software-renderer), which this script adds. Times mean
# nothing here. The output and the exit status are the program's.
#
# Needs xvfb and libgl1-mesa-dri.
set -uo pipefail

[ $# -gt 0 ] || { sed -n '2,/^set /{/^#/s/^# \{0,1\}//p}' "$0"; exit 125; }
command -v xvfb-run >/dev/null || { echo "cloud-window: xvfb-run is not installed" >&2; exit 125; }
program=$1
shift
XDG_RUNTIME_DIR=$(mktemp -d) || exit 125
export XDG_RUNTIME_DIR
trap 'rm -rf "$XDG_RUNTIME_DIR"' EXIT
export MESA_GL_VERSION_OVERRIDE=4.6 MESA_GLSL_VERSION_OVERRIDE=460
xvfb-run -a -s "-screen 0 1920x1200x24" "$program" --allow-software-renderer "$@"
