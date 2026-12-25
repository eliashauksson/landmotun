#!/usr/bin/env bash
# Tests for tools/heavy.sh and for how .claude/hooks/test-on-stop.sh waits, in a
# made-up repository with two worktrees and a made-up cmake and ctest.
# The groups run side by side, about 25 seconds in all, mostly asleep. Needs
# bwrap: each group sees only its own processes, so neither a real build nor
# another group is waited for.
set -uo pipefail

here=$(dirname "$(readlink -f "$0")")
groups=(place outside now estimate hook)
if [ $# -eq 0 ]; then
    results=$(mktemp -d)
    trap 'rm -rf "$results"' EXIT
    for group in "${groups[@]}"; do
        { bwrap --dev-bind / / --proc /proc --unshare-pid --die-with-parent -- "$here/heavy-test.sh" "$group" \
            >"$results/$group" 2>&1 && touch "$results/$group.passed"; } &
    done
    wait
    failed=0
    for group in "${groups[@]}"; do
        echo "--- $group"
        cat "$results/$group"
        [ -e "$results/$group.passed" ] || failed=1
    done
    [ $failed -eq 0 ] && echo "All passed." || echo "FAILED"
    exit $failed
fi

unset LM_HEAVY_JOB   # this test may run inside a heavy job
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
failed=0
check() {   # check <what> <command...>
    local what=$1
    shift
    if "$@"; then echo "ok    $what"; else echo "FAIL  $what"; failed=1; fi
}
has() { grep -qF -- "$2" "$1"; }
export calls=$root/calls   # what ran, a line each
start() { : >"$calls"; started=$(date +%s%N); }
order() { [ "$(tr '\n' ' ' <"$calls")" = "${1:+$1 }" ]; }
took_ms() { echo $((($(date +%s%N) - started) / 1000000)); }
say() { echo "echo $1 >>$calls; sleep ${2:-0}; echo $1-end >>$calls"; }

one=$root/one two=$root/two
mkdir -p "$one/tools" "$one/.claude/hooks" "$one/src" "$root/bin"
cp "$here/heavy.sh" "$one/tools/"
cp "$here/../.claude/hooks/test-on-stop.sh" "$one/.claude/hooks/"
echo build >"$one/.gitignore"
echo code >"$one/src/code.txt"
git -C "$one" init -q -b main
git -C "$one" add -A
git -C "$one" -c user.name=t -c user.email=t@example.com commit -qm start
git -C "$one" worktree add -q "$two"

test_place() {
    start
    "$one/tools/heavy.sh" bash -c "$(say a 1.5)" &
    sleep 0.4
    "$two/tools/heavy.sh" bash -c "$(say b)" 2>"$root/err"
    wait
    check "a second job, in another worktree, starts after the first has ended" order "a a-end b b-end"
    check "it says which job it waits for" has "$root/err" "waiting for: bash -c echo a"
    check "and where that runs" has "$root/err" "(in $PWD, since "
    check "and, in the end, how long it waited" has "$root/err" "starts after waiting 0 min "

    # Two wait at once, so one of them sees the other take the place.
    "$one/tools/heavy.sh" bash -c 'sleep 1.2; : first' &
    sleep 0.3
    "$one/tools/heavy.sh" bash -c 'sleep 2.5; : left' 2>"$root/left" &
    "$one/tools/heavy.sh" bash -c 'sleep 2.5; : right' 2>"$root/right" &
    wait
    check "it says so again when another job takes the place" \
        [ "$(cat "$root/left" "$root/right" | grep -c 'waiting for: .*: \(left\|right\) (in')" = 1 ]
    check "but only then" [ "$(cat "$root/left" "$root/right" | grep -c 'waiting for: ')" = 3 ]

    "$one/tools/heavy.sh" bash -c 'echo out; exit 7' >"$root/out" 2>"$root/err"
    check "the exit status is the command's" [ $? -eq 7 ]
    check "nothing but the command writes to stdout" [ "$(cat "$root/out")" = out ]
    check "a job that need not wait says nothing" [ ! -s "$root/err" ]

    start
    timeout 3 "$one/tools/heavy.sh" "$one/tools/heavy.sh" bash -c "$(say inner)"
    check "a job inside a job doesn't wait for itself" order "inner inner-end"

    "$one/tools/heavy.sh" sleep 60 &
    sleep 0.4
    kill -9 $!
    wait 2>/dev/null
    start
    timeout 3 "$one/tools/heavy.sh" bash -c "$(say next)"
    check "a killed job frees its place, also with its command still running" order "next next-end"

    start
    "$one/tools/heavy.sh" bash -c 'sleep 60 & disown'
    timeout 3 "$one/tools/heavy.sh" bash -c "$(say next)"
    check "a program that a job leaves running doesn't keep the place" order "next next-end"
}

test_outside() {
    local name script i
    for name in cmake ctest ninja lmcli lm_tests; do
        cp "$(command -v sleep)" "$root/bin/$name"
        start
        "$root/bin/$name" 1.5 &
        sleep 0.2
        "$one/tools/heavy.sh" true 2>"$root/err"
        check "a $name started without heavy.sh is waited for" [ "$(took_ms)" -ge 1400 ]
        check "and named" has "$root/err" "waiting for: $name (in $PWD, started without heavy.sh): no estimate"
        wait
    done

    echo 'import time; time.sleep(1.5)' | tee "$root/study_x.py" "$root/compare_real_land.py" >"$root/speed_compare.py"
    for script in study_x speed_compare compare_real_land; do
        start
        python3 -I "$root/$script.py" &
        sleep 0.2
        "$one/tools/heavy.sh" true 2>"$root/err"
        check "a $script.py started without heavy.sh is waited for" [ "$(took_ms)" -ge 1400 ]
        check "and named" has "$root/err" "waiting for: $script.py (in "
        wait
    done

    start
    "$one/tools/heavy.sh" sleep 1 &
    sleep 0.3
    timeout 7 "$one/tools/heavy.sh" python3 -I "$root/study_x.py" 2>/dev/null &
    timeout 7 "$two/tools/heavy.sh" python3 -I "$root/study_x.py" 2>/dev/null &
    wait
    check "studies that wait are not taken for running ones" [ "$(took_ms)" -lt 6500 ]

    # A pgrep that finds nothing in its first look, as between a build and its tests.
    printf '#!/bin/sh\necho >>"%s"\n[ $(wc -l <"%s") -le 3 ] && exit 1\nexec %s "$@"\n' \
        "$root/looks" "$root/looks" "$(command -v pgrep)" >"$root/bin/pgrep"
    chmod +x "$root/bin/pgrep"
    start
    "$root/bin/ctest" 1.5 &
    sleep 0.2
    PATH=$root/bin:$PATH "$one/tools/heavy.sh" true 2>/dev/null
    check "a job that is between two programs is waited for" [ "$(took_ms)" -ge 1400 ]
    wait
}

test_now() {
    start
    "$one/tools/heavy.sh" bash -c 'sleep 60; : holder' &
    sleep 0.3
    "$two/tools/heavy.sh" --now bash -c "$(say late)" >"$root/out"
    check "--now ends with status 75 if another job runs" [ $? -eq 75 ]
    check "at once" [ "$(took_ms)" -lt 900 ]
    check "without running the command" order ""
    check "and prints that job" has "$root/out" ": holder (in $PWD, since "
    kill -9 $!
    wait 2>/dev/null

    cp "$(command -v sleep)" "$root/bin/ctest"
    "$root/bin/ctest" 1.5 &
    sleep 0.2
    timeout 5 "$one/tools/heavy.sh" --now true >"$root/out"
    check "also if that was started without heavy.sh" [ $? -eq 75 ]
    check "and prints that one" has "$root/out" "ctest (in $PWD, started without heavy.sh)"
    wait
    "$one/tools/heavy.sh" --now bash -c 'echo out; exit 7' >"$root/out"
    check "if none runs, --now runs the command" [ $? -eq 7 -a "$(cat "$root/out")" = out ]
    "$one/tools/heavy.sh" --now 2>/dev/null
    check "no command is refused" [ $? -eq 2 ]

    check "a job that has ended is not in the file any more" [ ! -s "$one/.git/claude-heavy-job" ]
    flock "$one/.git/claude-heavy-job" sleep 1 &
    sleep 0.2
    "$one/tools/heavy.sh" --now true >"$root/out"
    check "a job that has not written its name yet is called that" has "$root/out" "a job that just began: "
    wait

    # A study starts one lmcli after another: that is still one thing to wait for.
    cp "$(command -v sleep)" "$root/bin/lmcli"
    (for i in 0.51 0.52 0.53 0.54; do "$root/bin/lmcli" $i; done) &
    sleep 0.2
    "$one/tools/heavy.sh" true 2>"$root/err"
    check "the same program again is not told again" [ "$(grep -c 'waiting for' "$root/err")" = 1 ]
    wait
}

# holder <command> <usual seconds...>: runs it as a job with these earlier times
# and prints what --now says about it.
holder() {
    local s
    for s in "${@:2}"; do echo "$s bash -c $1"; done >"$one/.git/claude-heavy-times"
    "$one/tools/heavy.sh" bash -c "$1" &
    sleep "${wait_s:-0.3}"
    "$two/tools/heavy.sh" --now true
    wait
}

test_estimate() {
    local times=$one/.git/claude-heavy-times
    check "without an earlier run it says so" [ "$(holder 'sleep 1; : new' | sed 's/.*): //')" = "no earlier run to estimate from" ]
    # All seven: 120 s. The last five: 240 s.
    check "the estimate is the median of the last five runs, less the time gone" \
        [ "$(holder 'sleep 1; : known' 1 1 600 60 1200 240 120 | sed 's/.*): //')" = "about 4 min left" ]
    check "time gone counts" [ "$(wait_s=2.5 holder 'sleep 3; : gone' 61 | sed 's/.*): //')" = "about 1 min left" ]
    check "a job over its time says so" \
        [ "$(wait_s=2.2 holder 'sleep 3; : slow' 1 | sed 's/.*): //')" = "already longer than its usual 1 min" ]

    cp "$(command -v sleep)" "$root/bin/lmcli"
    echo "240 true" >"$times"
    "$root/bin/lmcli" 2 &
    sleep 0.2
    "$one/tools/heavy.sh" true 2>/dev/null &
    sleep 0.4
    "$two/tools/heavy.sh" --now true >"$root/out"
    check "who waits behind a waiting job learns what holds both up" \
        has "$root/out" "true (in $PWD, itself waiting for: lmcli (in $PWD, started without heavy.sh))"
    check "and how long that job takes then" has "$root/out" ": then takes about 4 min"
    wait
    "$root/bin/lmcli" 1 &
    sleep 0.2
    "$one/tools/heavy.sh" bash -c 'sleep 2.5; : after' 2>/dev/null &
    sleep 2.6
    "$two/tools/heavy.sh" --now true >"$root/out"
    check "once it has begun, it says since when" has "$root/out" ": after (in $PWD, since "
    wait

    rm "$times"
    "$one/tools/heavy.sh" bash -c $'sleep 5.1\n: long'
    "$two/tools/heavy.sh" sleep 1
    "$one/tools/heavy.sh" bash -c 'sleep 5.1; exit 1'
    check "only runs of 5 s or more that succeed are kept, in one line each" \
        [ "$(sed 's/^[56] //' "$times")" = "bash -c sleep 5.1 : long" ]
}

hook() { echo "$2" | "$1/.claude/hooks/test-on-stop.sh" "${@:3}" >"$root/out" 2>"$root/err"; }

test_hook() {
    local by_hand='{}' automatic='{"hook_event_name": "Stop"}'
    local again='{"hook_event_name": "Stop", "stop_hook_active": true}' ran="cmake --preset cmake --build ctest"
    printf '#!/bin/sh\necho "cmake $1" >>"$calls"\n' >"$root/bin/cmake"
    printf '#!/bin/sh\necho ctest >>"$calls"\nsleep ${ctest_s:-0}\nexit ${ctest_status:-0}\n' >"$root/bin/ctest"
    chmod +x "$root/bin/"*
    PATH=$root/bin:$PATH

    start
    echo "240 bash -c sleep 5; : study" >"$one/.git/claude-heavy-times"
    "$two/tools/heavy.sh" bash -c 'sleep 5; : study' &
    sleep 0.3
    hook "$one" "$automatic"
    check "behind another job, the automatic run hands back to Claude" [ $? -eq 2 ]
    check "at once" [ "$(took_ms)" -lt 1500 ]
    check "without testing" order ""
    jq -r 'select(.decision == "block") | .reason' "$root/out" >"$root/reason"
    check "it says what the tests wait for" has "$root/reason" ": study (in $PWD, since "
    check "and about how long" has "$root/reason" "about 4 min left"
    check "and asks Claude to tell the user" has "$root/reason" "tell the user"
    check "and to start the tests of this checkout" has "$root/reason" "echo '{}' | $one/.claude/hooks/test-on-stop.sh"
    hook "$one" "$again"
    check "the second time Claude may stop" [ $? -eq 0 ]
    check "and the user is told" [ "$(jq -r .systemMessage "$root/out" | grep -c 'not run yet.*: study (in')" = 1 ]
    (echo "$by_hand" | "$one/.claude/hooks/test-on-stop.sh" >/dev/null 2>"$root/hand") &
    sleep 0.4
    hook "$one" "$automatic"
    check "once a run by hand waits here, the automatic one says nothing" [ $? -eq 0 -a ! -s "$root/out" ]
    echo other >"$two/src/code.txt"
    hook "$two" "$automatic"
    check "in another worktree it still does" [ $? -eq 2 ]
    git -C "$two" checkout -q -- src
    wait
    check "a run by hand waits as long as it takes, then tests" [ "$(took_ms)" -ge 4900 ]
    check "once" order "$ran"
    check "and says what it waits for" has "$root/hand" ": study (in"

    "$one/tools/heavy.sh" sleep 2 &
    sleep 0.3
    start
    hook "$two" "$automatic"
    check "code that has passed is not waited for" [ $? -eq 0 -a "$(took_ms)" -lt 1000 ]
    check "nor tested again" order ""
    wait

    echo changed | tee "$one/src/code.txt" >"$two/src/code.txt"
    start
    "$one/tools/heavy.sh" sleep 1 &
    sleep 0.3
    hook "$one" "$by_hand" &
    hook "$two" "$by_hand"
    wait
    check "two worktrees that wait with the same code test it once" order "$ran"

    echo slow >"$one/src/code.txt"
    (echo "$by_hand" | ctest_s=1.5 "$one/.claude/hooks/test-on-stop.sh" >/dev/null 2>&1) &
    sleep 1
    hook "$one" "$automatic"
    check "while a run by hand tests here, the automatic one says nothing" [ $? -eq 0 -a ! -s "$root/out" ]
    wait

    echo broken >"$one/src/code.txt"
    start
    ctest_status=8 hook "$one" "$automatic"
    check "failing tests block with status 2" [ $? -eq 2 ]
    check "and the reason on stdout" has "$root/out" '"decision": "block"'
    "$one/tools/heavy.sh" sleep 2 &
    sleep 0.3
    start
    hook "$one" "$automatic"
    check "code that is known to fail is not waited for" [ $? -eq 2 -a "$(took_ms)" -lt 1000 ]
    wait
    start
    hook "$one" "$by_hand" --always
    check "--always tests it again" order "$ran"

    rm "$one/.git/claude-heavy-job"
    mkdir "$one/.git/claude-heavy-job"   # can't be opened as a file
    echo new >"$one/src/code.txt"
    start
    hook "$one" "$automatic"
    check "without a place to take, the hook warns and doesn't block" [ $? -eq 1 ]
    check "says why" has "$root/err" "can't use the lock"
    check "and doesn't test" order ""
}

"test_$1"
exit $failed
