#!/usr/bin/env bash
# Stop hook: when the code differs from the last tested version, configure and
# build the debug preset and run ctest (which includes the Python checks).
#
# - The executor subagent is still building: exit 0, the code is half-written.
# - Code unchanged since the last pass: exit 0 at once.
# - Tests fail: exit 2 with the reason as JSON on stdout, so Claude is shown the
#   failure and keeps working. Not on stderr alone: Claude Code takes "No such
#   file" there (a missing header) for a missing hook, and lets Claude stop.
# - Claude already continued once because of this hook (stop_hook_active):
#   let it stop, and warn the user if the tests still fail.
#
# Results are keyed by a fingerprint of every file the build and tests read.
# Stamps live in build/debug/, so deleting the build folder resets them.
# Running this script by hand (echo '{}' | .claude/hooks/test-on-stop.sh)
# records a pass the same way, so the hook won't repeat it.
set -uo pipefail

input=$(cat)
cd "${CLAUDE_PROJECT_DIR:-$(git rev-parse --show-toplevel)}" || exit 0

active=$(jq -r '.stop_hook_active // false' <<<"$input" 2>/dev/null)

# background_tasks lists what is still running when Claude stops.
if jq -e 'any(.background_tasks[]?; .agent_type == "executor")' <<<"$input" >/dev/null 2>&1; then
    exit 0
fi

build_dir=build/debug
log="$build_dir/claude-stop-hook.log"
pass_stamp="$build_dir/.claude-tests-passed"
fail_stamp="$build_dir/.claude-tests-failed"

# Hash of every tracked or untracked (not ignored) file the build and tests
# read. A deleted file drops out of the list, which changes the hash too.
paths=(CMakeLists.txt CMakePresets.json cmake src apps tests shaders configs third_party tools/lsan.supp tools/python)
fingerprint=$(git ls-files -co --exclude-standard -z -- "${paths[@]}" \
    | xargs -0 -r sha256sum 2>/dev/null | sha256sum | cut -d' ' -f1)

[ "$(cat "$pass_stamp" 2>/dev/null)" = "$fingerprint" ] && exit 0

if [ "$(cat "$fail_stamp" 2>/dev/null)" = "$fingerprint" ]; then
    unchanged=" (code unchanged since that run)"
else
    unchanged=""
    mkdir -p "$build_dir"
    {
        # Configure every time (about 1 s), so preset changes always apply.
        cmake --preset debug &&
            cmake --build --preset debug &&
            ctest --preset debug --output-on-failure
    } >"$log" 2>&1
    if [ $? -eq 0 ]; then
        echo "$fingerprint" >"$pass_stamp"
        rm -f "$fail_stamp"
        exit 0
    fi
    echo "$fingerprint" >"$fail_stamp"
fi

if [ "$active" = "true" ]; then
    jq -n --arg m "Stop hook: the debug build or tests fail$unchanged. Full log: $log" \
        '{systemMessage: $m}'
    exit 0
fi

{
    echo "Stop hook: the debug build or tests fail$unchanged. Fix this before stopping."
    echo "If you must stop anyway (for example, to ask the user something), say that the tests fail and why."
    echo "If the failure was not caused by the code (a killed run, a flaky test), delete $fail_stamp and run this script again: echo '{}' | .claude/hooks/test-on-stop.sh"
    echo "Full log: $log. Last 40 lines, passing tests left out:"
    grep -vE '^ +Start +[0-9]+: |Test +#[0-9]+: .*Passed' "$log" | tail -n 40
} | jq -Rs '{decision: "block", reason: .}'
exit 2
