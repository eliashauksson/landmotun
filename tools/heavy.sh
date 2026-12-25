#!/usr/bin/env bash
# One heavy job at a time on this computer: waits until no other is running, in
# whichever session or worktree, then runs the command.
#
# Usage: tools/heavy.sh [--now] <command> [argument...]
#   tools/heavy.sh cmake --build --preset release
#   tools/heavy.sh bash -c 'cmake --build --preset release && ctest --preset release'
#
# It waits as long as it takes. What it waits for, and about how long, goes to
# stderr at once and again when another job is in the way; how long it waited, when
# the command starts. --now doesn't wait: if another job runs, it prints the same
# to stdout, runs nothing and exits 75.
# Exit status: the command's, or 75 as above, or 1 if there is no place to take.
# Never 2 for that: it makes the stop hook block.
#
# THE PLACE is a lock on a file in the git folder, which all worktrees share. The
# system lets go of it when this script ends, however it ends, so a crash or a
# computer that stops leaves nothing to clean up. The file says in three lines
# which job has the place, when it began (empty while it waits itself) and its
# usual time in seconds (empty if not known).
#
# THE USUAL TIME of a command is the median of its last five runs in any worktree
# that succeeded and took 5 seconds or more. They are kept in the git folder too,
# as "<seconds> <command>". A job started without this script has none.
#
# A JOB STARTED WITHOUT THIS SCRIPT holds no lock and waits for nobody, but is
# waited for: whoever has the place first looks for its process (outside_job).
# Twice, as no process is there for a moment between a build and its tests.
#
# A JOB INSIDE A JOB runs at once: LM_HEAVY_JOB=1 says that the place is taken.
#
# Tests: tools/heavy-test.sh
set -uo pipefail

now=
[ "${1:-}" = "--now" ] && { now=yes; shift; }
[ $# -gt 0 ] || { echo "Usage: tools/heavy.sh [--now] <command> [argument...]" >&2; exit 2; }
[ "${LM_HEAVY_JOB:-}" = 1 ] && exec "$@"

# The first word has to be python itself: the command line of a heavy.sh that
# waits with a study names python and the study too, and is no running job.
study='^[^ ]*python[0-9.]*( -[^ ]+)* [^ ]*(study_[a-z_]+|speed_compare|compare_real_land)\.py'
outside_job() {
    local pids pid name folder
    pids=$(pgrep -f "$study" || pgrep -x 'cmake|ctest|ninja' || pgrep -x 'lmcli|lm_tests') || return
    pid=${pids%%$'\n'*}
    name=$(cat "/proc/$pid/comm" 2>/dev/null)
    [[ $(tr '\0' ' ' 2>/dev/null <"/proc/$pid/cmdline") =~ $study ]] && name=${BASH_REMATCH[2]}.py
    folder=$(readlink "/proc/$pid/cwd")
    # Neither its number nor its arguments: a study starts one lmcli after another.
    echo "${name:-a job} (in ${folder%%/build/*}, started without heavy.sh)"
}

minutes() { echo "$((($1 + 59) / 60)) min"; }

usual_s() {
    JOB=$job awk '{ s = $1; sub(/^[^ ]+ /, ""); if ($0 == ENVIRON["JOB"]) print s }' "$times" 2>/dev/null \
        | tail -n 5 | sort -n | awk '{ s[NR] = $1 } END { if (NR) print s[int((NR + 1) / 2)] }'
}

estimate() {   # estimate <when it began> <usual seconds>
    local left
    if [ -z "$2" ]; then
        echo "no earlier run to estimate from"
    elif [ -z "$1" ]; then
        echo "then takes about $(minutes "$2")"
    else
        left=$(($1 + $2 - $(date +%s)))
        [ $left -gt 0 ] && echo "about $(minutes $left) left" || echo "already longer than its usual $(minutes "$2")"
    fi
}

told=
wait_for() {   # wait_for <job> <estimate>: a second, or not at all with --now
    [ -z "$now" ] || { echo "${1:-a job that just began}: $2"; exit 75; }
    if [ -n "$1" ] && [ "$1" != "$told" ]; then
        echo "heavy.sh, $(date +%H:%M): waiting for: $1: $2" >&2
        told=$1
    fi
    sleep 1
}

job=${*//$'\n'/ }
no_place() {
    echo "heavy.sh: can't use the lock in the git folder, did not run: $job" >&2
    exit 1
}
git_dir=$(git -C "$(dirname "$(readlink -f "$0")")" rev-parse --path-format=absolute --git-common-dir) || no_place
place=$git_dir/claude-heavy-job
times=$git_dir/claude-heavy-times
exec 8<>"$place" || no_place

name_job() { printf '%s\n' "${job:0:200} (in $PWD, $1)" "$2" "$(usual_s)" >"$place"; }

while flock -n 8; status=$?; [ $status -ne 0 ]; do
    [ $status -eq 1 ] || no_place
    { read -r holder; read -r began; read -r usual; } <"$place"
    wait_for "$holder" "$(estimate "$began" "$usual")"
done
name_job "since $(date +%H:%M)" "$(date +%s)"   # before the looks, which take a moment
while other=$(outside_job || { sleep 0.2; outside_job; }); [ -n "$other" ]; do
    name_job "itself waiting for: $other" ""
    wait_for "$other" "no estimate"
done
[ -z "$told" ] || name_job "since $(date +%H:%M)" "$(date +%s)"
[ -z "$told" ] || echo "heavy.sh, $(date +%H:%M): starts after waiting $((SECONDS / 60)) min $((SECONDS % 60)) s" >&2

# 8: a program that the job leaves running must not keep the place.
began=$SECONDS
LM_HEAVY_JOB=1 "$@" 8>&-
status=$?
took=$((SECONDS - began))
if [ $status -eq 0 ] && [ $took -ge 5 ]; then
    recent=$(tail -n 199 "$times" 2>/dev/null)
    printf '%s\n' ${recent:+"$recent"} "$took $job" >"$times"
fi
: >"$place"   # or a job that just began would be taken for this one
exit $status
