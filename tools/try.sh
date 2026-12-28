#!/usr/bin/env bash
# Tries a step on the user's computer that was built in the cloud ("Two places" in the
# skill step): fetches its branch, builds it, runs what the hand-over asks for, pushes
# the results and opens the program.
#
# Usage: tools/try.sh s64          the step's branch, step/s64-...
#        tools/try.sh <branch>     any other branch on GitHub
#
# THE HAND-OVER is the section "## Hand-over" of docs/plans/<step>-plan.md. If the
# branch is no step/... and has no such file, the one plan with a hand-over is taken. Two
# kinds of its code blocks are run, each with bash from the top of the checkout, stopping at the
# first command that fails. Several of one kind are run as one:
#   ```bash run     large worlds, studies, timings. What it writes to $RESULTS is
#                   pushed; its output is too, as run.log. Worlds go to out/. Heavy
#                   jobs and timings are started with heavy.sh there, as this script
#                   does so only for the build.
#   ```bash open    opens the program. Without this block: the app as it starts.
# A branch without a plan, or a plan without the section, is only built and opened.
# What has succeeded on this computer is NOT RUN AGAIN until the branch holds something new
# besides the results. Deleting out/<step>/results runs it all the same.
#
# THE FOLDER is a worktree of its own, .claude/worktrees/try, kept from one time to the
# next so that a build takes little. Its out/ and tools/.venv are the main folder's, so
# older worlds are there and new ones stay. Work that lies there uncommitted stops the
# script. Before the program opens it leaves the branch, so that a session can take it, and
# so that a program left open is in nobody's way. Commits of the step that only this
# computer has are tried and pushed too, such as results whose push failed.
#
# THE RESULTS stay in out/<step>/results/, which is emptied before each run, and are
# committed as docs/plans/<step>-results/ on the step's branch: tables, charts and logs.
# No file over 1 MB, so that no world gets into git, and in text files the home folder is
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
    [ ${#found[@]} -gt 0 ] || die "there is no branch step/$step-... on GitHub. If the cloud used another name, give that."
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
# In a plain folder git would take the main folder's checkout, and switch that.
[ "$(git rev-parse --show-toplevel)" = "$(pwd -P)" ] || die "$folder is no checkout. Look at what it holds and remove it."
[ -z "$(git status --porcelain | grep -vE '^\?\? (out|tools/\.venv)$')" ] ||
    die "$folder has work that is not committed. Look at it first: git -C $folder status"
git switch -q --detach || exit 1
trap 'git -C "$folder" switch -q --detach' EXIT   # a branch that stays open here is closed to sessions
if git show-ref -q --verify "refs/heads/$branch"; then
    git switch -q "$branch" || die "$branch is open in another folder. Close the work there first."
    git merge -q --ff-only "origin/$branch" ||
        die "$branch has commits here and others on GitHub. A session has to merge the two."
else
    git switch -q --no-track -c "$branch" "origin/$branch" || exit 1
fi
if [ -n "$(git rev-list -n 1 "origin/$branch..HEAD")" ]; then
    git push -q origin "HEAD:refs/heads/$branch" || die "commits that only this computer has could not be pushed."
fi
mkdir -p "$main/out"
[ -L out ] || [ ! -e out ] || die "$folder/out is a folder of its own. Move what it holds to $main/out and remove it."
[ -L out ] || ln -s "$main/out" out
[ -e tools/.venv ] || [ ! -d "$main/tools/.venv" ] || ln -s "$main/tools/.venv" tools/.venv
echo "try: $branch at $(git log -1 --format='%h, %s')"

# --- The hand-over -----------------------------------------------------------------
block() {   # block <name> <plan>: the hand-over's code blocks with this name, without their fences
    # A block ends at a bare fence at least as long as its first. What it holds is no heading.
    awk -v name="$1" '
        { sub(/\r$/, "") }
        match($0, /^```+/) && (!ticks || (RLENGTH >= ticks && $0 ~ /^`+[ \t]*$/)) {
            ticks = ticks ? 0 : RLENGTH
            inside = section && $0 ~ ("^```bash +" name "[ \t]*$")
            next
        }
        ticks  { if (inside) print; next }
        /^## / { section = ($0 ~ /^## Hand-over[ \t]*$/) }' "$2"
}
plan=docs/plans/$step-plan.md
if [ ! -f "$plan" ] && [[ $branch != step/* ]]; then   # what looks like a step in another name may be none
    found=()
    for file in docs/plans/*-plan.md; do
        [ -f "$file" ] && [ -n "$(block run "$file"; block open "$file")" ] && found+=("$file")
    done
    [ ${#found[@]} -le 1 ] || die "more than one plan has a hand-over: ${found[*]}"
    [ ${#found[@]} -eq 0 ] || { plan=${found[0]}; step=$(basename "$plan" -plan.md); }
fi
commands= open=
if [ ! -f "$plan" ]; then
    echo "try: there is no $plan, so nothing is run."
else
    commands=$(block run "$plan")
    [ -n "$commands" ] || echo "try: $plan asks for nothing to be run."
    open=$(block open "$plan")
fi

# --- Build, run, push, open --------------------------------------------------------
heavy=$HOME/.claude/tools/heavy.sh
if [ -x "$heavy" ]; then
    export -f build
    "$heavy" bash -c build || die "it doesn't build. Tell the cloud session."
else
    build || die "it doesn't build. Tell the cloud session."
fi

export RESULTS=$main/out/$step/results
pushed=docs/plans/$step-results
ran_before() {   # NOT RUN AGAIN: the last run is this computer's, succeeded, and is of this code
    local said tested
    said=$(head -n 1 "$pushed/run.log" 2>/dev/null) || return 1
    [ "$said" = "$(head -n 1 "$RESULTS/run.log" 2>/dev/null)" ] || return 1
    [ "$(tail -n 1 "$pushed/run.log")" = "Exit status: 0" ] || return 1
    tested=${said#On } && tested=${tested%%,*}
    git diff --quiet "$tested" HEAD -- . ":(exclude)$pushed" 2>/dev/null || return 1
    echo "try: the hand-over's commands succeeded on this code (${said,}), so they are not run again."
    echo "try: to run them all the same, delete out/$step/results."
}
status=0
if [ -n "$commands" ] && ! ran_before; then
    rm -rf "$RESULTS" && mkdir -p "$RESULTS" || exit 1
    echo "try: runs the hand-over's commands:"
    printf '%s\n' "$commands" | sed 's/^/    /'
    tested=$(git rev-parse --short HEAD)
    log=$RESULTS/run.log
    echo "On $tested, $(date '+%F %H:%M')" >"$log"
    bash -euo pipefail -c "$commands" 2>&1 | tee -a "$log"
    statuses=("${PIPESTATUS[@]}")
    status=${statuses[0]}
    [ "${statuses[1]}" -eq 0 ] || die "the log could not be written, so nothing is pushed. Is the disk full?"
    printf '\nExit status: %s\n' "$status" >>"$log"
    if [ "$(stat -c %s "$log")" -gt 1048576 ]; then   # its end says most
        mv "$log" "$RESULTS/run-full.log"
        { head -n 1 "$RESULTS/run-full.log"; echo "(only the end)"; tail -c 500000 "$RESULTS/run-full.log"; } >"$log"
    fi
    home=$(printf '%s' "$HOME" | sed 's/[][\.*^$|]/\\&/g')   # as a pattern
    rm -rf "$pushed"
    while IFS= read -r -d '' file; do
        if [ "$(stat -c %s "$RESULTS/$file")" -gt 1048576 ]; then
            echo "try: not pushed, as it is over 1 MB: out/$step/results/$file"
        else
            install -D -m 644 "$RESULTS/$file" "$pushed/$file" || exit 1
            # Text files, and the log whatever a command wrote into it.
            if [ "$file" = run.log ] || LC_ALL=C grep -qI '' "$pushed/$file"; then
                LC_ALL=C sed -i "s|$home|~|g" "$pushed/$file" || exit 1
            fi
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

git switch -q --detach || exit 1
trap - EXIT   # by the time the program is closed, another try may work here
echo "try: opens the program. Then tell the cloud session what you found."
bash -euo pipefail -c "${open:-$open_command}"
