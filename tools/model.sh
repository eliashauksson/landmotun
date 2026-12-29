#!/usr/bin/env bash
# Makes a 3D model from its script (models/make.py): the file that the app loads, a sheet of
# pictures and a .blend. Runs Blender without a window, so also in the cloud.
#
# Usage: tools/model.sh plane
#
# The first run installs Blender's Python package into models/.venv (models/requirements.txt:
# Python 3.13, a download of about 450 MB). LM_MODEL_PYTHON names another Python that has it.
set -euo pipefail

[ $# -eq 1 ] && [[ $1 != -* ]] || { sed -n '2,/^set /{/^#/s/^# \{0,1\}//p}' "$0"; exit 1; }
cd "$(dirname "$(readlink -f "$0")")/.."
[ -f "models/$1.py" ] || { echo "model: there is no models/$1.py" >&2; exit 1; }
python=${LM_MODEL_PYTHON:-models/.venv/bin/python}
if [ -z "${LM_MODEL_PYTHON:-}" ] && ! cmp -s models/requirements.txt models/.venv/installed.txt; then
    command -v python3.13 >/dev/null || { echo "model: Blender's package needs python3.13" >&2; exit 1; }
    python3.13 -m venv models/.venv
    "$python" -m pip install -q -r models/requirements.txt
    cp models/requirements.txt models/.venv/installed.txt
fi
# Blender talks a lot; what it says matters only if it fails.
log=$(mktemp)
trap 'rm -f "$log"' EXIT
"$python" models/make.py "$1" >"$log" 2>&1 || { cat "$log" >&2; exit 1; }
grep -E "^(models|out)/" "$log"
