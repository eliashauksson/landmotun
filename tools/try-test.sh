#!/usr/bin/env bash
# Test for tools/try.sh, in a made-up repository with a made-up origin and a cmake that
# only writes a file. Takes a few seconds. Not tested: a real build, and heavy.sh.
set -uo pipefail

source_dir=$(dirname "$(readlink -f "$0")")/..
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null HOME=$root/home
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
mkdir -p "$root/bin" "$HOME"
printf '#!/bin/sh\n[ ! -e fail-build ] || exit 1\nmkdir -p build && echo built >>build/calls\n' >"$root/bin/cmake"
chmod +x "$root/bin/cmake"
export PATH=$root/bin:$PATH
failed=0

# check <name of the case> <command that has to succeed>
check() {
    local name=$1
    shift
    if "$@"; then echo "ok      $name"; else echo "FAILED  $name, try.sh said: $(cat "$root/said")"; failed=1; fi
}
try() { "$root/laptop/tools/try.sh" "$@" >"$root/said" 2>&1; }
not() { ! "$@"; }
says() { grep -qF -- "$1" "$root/said"; }
on_origin() { git -C "$root/origin.git" show "$1" 2>/dev/null; }
origin_has() { on_origin "$1" | grep -qF -- "$2"; }
origin_lacks() { git -C "$root/origin.git" rev-parse -q --verify "${1%%:*}" >/dev/null && ! git -C "$root/origin.git" cat-file -e "$1" 2>/dev/null; }
cloud() { git -C "$root/cloud" "$@"; }
cloud_commit() { cloud add -A && cloud commit -qm "$1" && cloud push -q origin HEAD; }
plan() { mkdir -p "$root/cloud/docs/plans" && cat >"$root/cloud/docs/plans/$1-plan.md"; }
tree=$root/laptop/.claude/worktrees/try

git init -q --bare -b main "$root/origin.git"
git clone -q "$root/origin.git" "$root/cloud" 2>/dev/null
cloud switch -q -c main 2>/dev/null
mkdir -p "$root/cloud/tools" "$root/cloud/.claude"
cp -r "$source_dir/.githooks" "$root/cloud/"
cp -r "$source_dir/.claude/hooks" "$root/cloud/.claude/"
cp "$source_dir/tools/try.sh" "$root/cloud/tools/"
printf 'build/\nout/\n.claude/worktrees/\ntools/.venv\npictures/\n' >"$root/cloud/.gitignore"
cloud_commit first
git clone -q "$root/origin.git" "$root/laptop"
git -C "$root/laptop" config core.hooksPath .githooks
mkdir -p "$root/laptop/out" "$root/laptop/tools/.venv"
echo old >"$root/laptop/out/world"

cloud switch -q -c step/s7-flight
plan s7 <<'P'
# S7 plan

## Steps
```bash run
echo wrong block >"$RESULTS/wrong"
```

## Hand-over
Look at the hills. The table should begin with:

```
## Ponds
```

```bash run
cat out/world
echo "table for $HOME/x" | tee "$RESULTS/table.txt"
mkdir "$RESULTS/sub" && echo deep >"$RESULTS/sub/deep.txt"
mkdir "$RESULTS/pictures" && echo hills >"$RESULTS/pictures/hills.svg"
head -c 1048577 /dev/zero >"$RESULTS/large.bin"
echo new >out/new-world
```

```bash open
echo "opened $(cat build/calls | wc -l)" >"$HOME/opened"
```
P
cloud_commit "S7 built"

# --- A step ----------------------------------------------------------------------
check "a step is found by its number" try s7
check "built, then opened by the hand-over's command" grep -qx "opened 2" "$HOME/opened"
check "the results are pushed" origin_has step/s7-flight:docs/plans/s7-results/table.txt "table for"
check "in folders too" origin_has step/s7-flight:docs/plans/s7-results/sub/deep.txt deep
check "in a folder whose name git ignores too" origin_has step/s7-flight:docs/plans/s7-results/pictures/hills.svg hills
check "the log with the older world's content" origin_has step/s7-flight:docs/plans/s7-results/run.log old
check "without the home folder" not origin_has step/s7-flight:docs/plans/s7-results/run.log "$HOME"
check "no block of another section" origin_lacks step/s7-flight:docs/plans/s7-results/wrong
check "no large file" origin_lacks step/s7-flight:docs/plans/s7-results/large.bin
check "which is named" says large.bin
check "and stays in out/" [ -e "$root/laptop/out/s7/results/large.bin" ]
check "a new world lies in the main folder's out/" [ -e "$root/laptop/out/new-world" ]
check "no link got into git" origin_lacks step/s7-flight:out
check "the main folder stays on main" [ "$(git -C "$root/laptop" symbolic-ref --short HEAD)" = main ]
check "the try folder ends on no branch" not git -C "$tree" symbolic-ref -q HEAD

# --- Again, after the cloud went on -------------------------------------------------
cloud pull -q --ff-only origin step/s7-flight
echo changed >"$root/cloud/code"
plan s7 <<'P'
## Hand-over
```bash run
echo second >"$RESULTS/second.txt"
false
echo never >"$RESULTS/never.txt"
```
```bash open
echo no >"$HOME/not-opened"
```
P
cloud_commit "S7 changed"
check "an unknown name" not try S7-
check "is said to be unknown" says "no branch"
check "a failing command ends the script" not try S7
check "in the newest version" [ -e "$tree/code" ]
check "its results are pushed all the same" origin_has step/s7-flight:docs/plans/s7-results/second.txt second
check "with its status" origin_has step/s7-flight:docs/plans/s7-results/run.log "Exit status: 1"
check "nothing after it is run" origin_lacks step/s7-flight:docs/plans/s7-results/never.txt
check "the results of the time before are gone" origin_lacks step/s7-flight:docs/plans/s7-results/table.txt
check "and nothing is opened" [ ! -e "$HOME/not-opened" ]

# --- What it refuses -----------------------------------------------------------------
echo mine >"$tree/code"
check "work that is not committed stops it" not try s7
check "with that reason" says "not committed"
check "and is kept" grep -qx mine "$tree/code"
git -C "$tree" checkout -q code
cloud pull -q --ff-only origin step/s7-flight
cloud push -q origin HEAD:refs/heads/step/s7-other
check "two branches for one step" not try s7
check "are both named" says "step/s7-flight step/s7-other"
cloud push -q origin :step/s7-other
touch "$root/cloud/fail-build"
cloud_commit "S7 broken"
check "a failing build stops it" not try s7
check "and says so" says "doesn't build"
cloud rm -q fail-build && cloud_commit "S7 repaired"
git -C "$root/laptop" switch -q step/s7-flight
check "a branch that is open elsewhere" not try s7
check "is named" says "open in another folder"
git -C "$root/laptop" commit -q --allow-empty -m own >/dev/null 2>&1
git -C "$root/laptop" switch -q main
echo more >"$root/cloud/more" && cloud_commit "S7 goes on"
check "commits on both sides are left to a session" not try s7
check "and it says so" says "GitHub lacks"
check "which can then take the branch" not git -C "$tree" symbolic-ref -q HEAD
check "main is refused" not try main
check "by name" says "main is not tried"

# --- The hand-over under another branch name, and its log --------------------------------
cloud switch -q --no-track -c work-s8-abc origin/main
plan s8 <<'P'
## Hand-over
```bash run
head -c 1500000 /dev/zero | tr '\0' 'x' | fold -w 99
printf "no newline at the end"
```
```bash open
echo s8 >"$HOME/opened"
```
P
cloud_commit "S8 built"
check "the step's number is found in any name" try work-s8-abc
check "a log without a last newline is no failure" grep -qx s8 "$HOME/opened"
check "the end of a long log is pushed" origin_has work-s8-abc:docs/plans/s8-results/run.log "no newline at the end"
check "but not all of it" origin_lacks work-s8-abc:docs/plans/s8-results/run-full.log

cloud push -q origin HEAD:refs/heads/claude/s8-abc
rm "$HOME/opened"
check "a branch that takes no commits is refused" not try claude/s8-abc
check "with that reason" says "branch guard"
printf '#!/bin/sh\nexit 1\n' >"$root/refuse" && chmod +x "$root/refuse"
mkdir "$root/hooks" && mv "$root/refuse" "$root/hooks/pre-commit"
git -C "$root/laptop" config core.hooksPath "$root/hooks"
check "results that can't be committed" not try work-s8-abc
check "are named" says "out/s8/results"
rm "$root/hooks/pre-commit"
before=$(git -C "$root/origin.git" rev-parse work-s8-abc)
check "and don't block the next try" try work-s8-abc
check "which pushes without the hook that pushes" [ "$(git -C "$root/origin.git" rev-parse work-s8-abc)" != "$before" ]
git -C "$root/laptop" config core.hooksPath .githooks

# --- A branch without a plan --------------------------------------------------------
cloud switch -q --no-track -c other origin/main
mkdir -p "$root/cloud/build/release/bin"
printf '#!/bin/sh\necho app >"$HOME/app"\n' >"$root/cloud/build/release/bin/landmotun"
chmod +x "$root/cloud/build/release/bin/landmotun"
cloud add -f build/release/bin/landmotun && cloud commit -qm app && cloud push -q origin HEAD
before=$(git -C "$root/origin.git" rev-parse other)
check "any branch by its name" try other
check "says that nothing is run" says "asks for nothing"
check "opens the app" [ -e "$HOME/app" ]
check "and pushes nothing" [ "$(git -C "$root/origin.git" rev-parse other)" = "$before" ]

[ $failed -eq 0 ] && echo "All cases pass."
exit $failed
