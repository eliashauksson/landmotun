#!/usr/bin/env bash
# Tries a step on the user's computer that was built in the cloud ("Two places" in the
# skill step): fetches its branch, builds it, runs what the hand-over asks for, pushes
# the results and opens the program.
#
# Usage: tools/try.sh s64          the step's branch, step/s64-...
#        tools/try.sh <branch>     any other branch on GitHub
#
# THE HAND-OVER is the section "## Hand-over" of docs/plans/<step>-plan.md. Of its code
# blocks two are run, each with bash from the top of the checkout, stopping at the first
# command that fails:
#   ```bash run     large worlds, studies, timings. What it writes to $RESULTS is
#                   pushed; its output is too, as run.log. Worlds go to out/. Heavy
#                   jobs and timings are started with heavy.sh there, as this script
#                   does so only for the build.
#   ```bash open    opens the program. Without this block: the app as it starts.
# A branch without a plan, or a plan without the section, is only built and opened.
#
# THE FOLDER is a worktree of its own, .claude/worktrees/try, kept from one time to the
# next so that a build takes little. Its out/ and tools/.venv are the main folder's, so
# older worlds are there and new ones stay. Work that lies there uncommitted stops the
# script. At the end it stands on no branch, so that a session can take the step's.
#
# THE RESULTS stay in out/<step>/results/, which is emptied before each run, and are
# committed as docs/plans/<step>-results/ on the step's branch: tables, charts and logs.
# No file over 1 MB, so that no world gets into git, and in run.log the home folder is
# written ~, as the repository may be public.
#
# Test: tools/try-test.sh
set -uo pipefail

# This project's values, down to the line of dashes.
build() { cmake --preset release && cmake --build --preset release; }
open_command="build/release/bin/landmotun"
# ---- From here on the same in every project ----

die() { echo "try: $*" >&2; exit 1; }

[ $# -eq 1 ] && [[ $1 != -* ]] || { sed -n '2,/^set /{/^#/s/^# \{0,1\}//p}' "$0"; exit 1; }
main=$(git -C "$(dirname "$(readlink -f "$0")")" rev-parse --path-format=absolute --git-common-dir) || exit 1
main=$(dirname "$main")
cd "$main" || exit 1
git fetch -q --prune origin || die "GitHub can't be reached."

# --- The branch ------------------------------------------------------------------
if [[ $1 =~ ^[sS][0-9]+[a-z]*$ ]]; then
    step=${1,,}
    mapfile -t found < <(git for-each-ref --format='%(refname:lstrip=3)' "refs/remotes/origin/step/$step" "refs/remotes/origin/step/$step-*")
    [ ${#found[@]} -gt 0 ] || die "there is no branch step/$step-... on GitHub."
    [ ${#found[@]} -eq 1 ] || die "more than one branch fits, name one: ${found[*]}"
    branch=${found[0]}
else
    branch=$1
    step=${branch##*/}
    [[ $branch =~ (^|[/-])([sS][0-9]+[a-z]*)(-|$) ]] && step=${BASH_REMATCH[2],,}
    git show-ref -q --verify "refs/remotes/origin/$branch" || die "there is no branch $branch on GitHub."
fi
[ "$branch" != main ] || die "main is not tried here."
[[ $branch != claude/* ]] || die "the branch guard allows no commits on claude/..., so the results could not be pushed. The work needs a branch of its own."

# --- The folder ------------------------------------------------------------------
folder=$main/.claude/worktrees/try
if [ ! -e "$folder" ]; then
    git worktree add -q --detach "$folder" "origin/$branch" || exit 1
fi
cd "$folder" || exit 1
[ -z "$(git status --porcelain | grep -vE '^\?\? (out|tools/\.venv)$')" ] ||
    die "$folder has work that is not committed. Look at it first: git -C $folder status"
git switch -q --detach || exit 1
trap 'git -C "$folder" switch -q --detach' EXIT   # a branch that stays open here is closed to sessions
if git show-ref -q --verify "refs/heads/$branch"; then
    git switch -q "$branch" || die "$branch is open in another folder. Close the work there first."
    git merge -q --ff-only "origin/$branch" ||
        die "$branch here has commits that GitHub lacks. A session has to merge the two."
else
    git switch -q --no-track -c "$branch" "origin/$branch" || exit 1
fi
mkdir -p "$main/out"
[ -e out ] || ln -s "$main/out" out
[ -e tools/.venv ] || [ ! -d "$main/tools/.venv" ] || ln -s "$main/tools/.venv" tools/.venv
echo "try: $branch at $(git log -1 --format='%h, %s')"

# --- Build, run, push, open --------------------------------------------------------
heavy=$HOME/.claude/tools/heavy.sh
if [ -x "$heavy" ]; then
    export -f build
    "$heavy" bash -c build || die "it doesn't build. Tell the cloud session."
else
    build || die "it doesn't build. Tell the cloud session."
fi

plan=docs/plans/$step-plan.md
block() {   # the code block of the hand-over with this name, without its fences
    [ -f "$plan" ] || return 0
    awk -v fence="\`\`\`bash $1" '
        code && /^```+[ \t]*$/ { if (inside) exit; code = 0; next }
        inside                 { print; next }
        code                   { next }   # a "## " in another block is no heading
        /^```/                 { code = 1; inside = section && $0 == fence }
        /^## /                 { section = ($0 == "## Hand-over") }' "$plan"
}

status=0
commands=$(block run)
[ -n "$commands" ] || echo "try: $plan asks for nothing to be run."
if [ -n "$commands" ]; then
    export RESULTS=$main/out/$step/results
    rm -rf "$RESULTS" && mkdir -p "$RESULTS" || exit 1
    echo "try: runs the hand-over's commands:"
    printf '%s\n' "$commands" | sed 's/^/    /'
    tested=$(git rev-parse --short HEAD)
    log=$RESULTS/run.log
    echo "On $tested, $(date '+%F %H:%M')" >"$log"
    bash -euo pipefail -c "$commands" 2>&1 | sed -u "s|$HOME|~|g" | tee -a "$log"
    status=${PIPESTATUS[0]}
    printf '\nExit status: %s\n' "$status" >>"$log"
    if [ "$(stat -c %s "$log")" -gt 1048576 ]; then   # its end says most
        mv "$log" "$RESULTS/run-full.log"
        { head -n 1 "$RESULTS/run-full.log"; echo "(only the end)"; tail -c 500000 "$RESULTS/run-full.log"; } >"$log"
    fi
    pushed=docs/plans/$step-results
    rm -rf "$pushed"
    while IFS= read -r -d '' file; do
        if [ "$(stat -c %s "$RESULTS/$file")" -gt 1048576 ]; then
            echo "try: not pushed, as it is over 1 MB: out/$step/results/$file"
        else
            install -D -m 644 "$RESULTS/$file" "$pushed/$file" || exit 1
        fi
    done < <(cd "$RESULTS" && find . -type f -printf '%P\0')
    git add -A -f -- "$pushed" || exit 1   # -f: git ignores folders named pictures/ or out/ here too
    if ! git commit -q -m "${step^^}: results from the user's computer, for $tested"; then
        git reset -q --hard   # or the next try would find work that is not committed
        die "the results could not be committed. They are in out/$step/results."
    fi
    git push -q origin "HEAD:refs/heads/$branch" || die "the results are committed here but not pushed."
    echo "try: pushed $pushed"
fi
[ $status -eq 0 ] || die "a command of the hand-over failed. Its output is on GitHub. Tell the cloud session."

commands=$(block open)
echo "try: opens the program. Then tell the cloud session what you found."
bash -euo pipefail -c "${commands:-$open_command}"
