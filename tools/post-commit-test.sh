#!/usr/bin/env bash
# Test for .githooks/post-commit, in a made-up repository with a made-up origin on
# this computer. Takes a few seconds. Not tested: the limit of 30 s on a push that
# hangs, and a login that would ask for a password.
set -uo pipefail

source_dir=$(dirname "$(readlink -f "$0")")/..
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
failed=0

# check <name of the case> <command that has to succeed>
check() {
    local name=$1
    shift
    if "$@"; then echo "ok      $name"; else echo "FAILED  $name, git said: $(cat "$root/message")"; failed=1; fi
}
commit() { git commit --allow-empty -m "$@" >"$root/message" 2>&1; }
on_origin() { git -C "$root/origin.git" rev-parse -q --verify "refs/heads/$1"; }   # its commit there
pushed() { [ "$(on_origin "$1")" = "$(git rev-parse HEAD)" ]; }
says() { grep -q "$1" "$root/message"; }
not() { ! "$@"; }
exists() { git show-ref -q --verify "refs/heads/$1"; }

git init -q --bare -b main "$root/origin.git"
git init -q -b main "$root/repo" && cd "$root/repo" || exit 1
git remote add origin "$root/origin.git"
mkdir .githooks
cp "$source_dir/.githooks/post-commit" .githooks/
git add -A && git commit -qm first && git push -q origin main
git config core.hooksPath .githooks

# --- What is pushed --------------------------------------------------------------
git switch -q --no-track -c step/s1 origin/main
commit one
check "a commit on a branch is pushed" pushed step/s1
check "and nothing is said about it" not says "Not pushed"
commit two
check "the next one too" pushed step/s1
git worktree add -q --no-track -b fix/tree "$root/tree" origin/main
cd "$root/tree" && commit three
check "in a worktree: its own branch" pushed fix/tree
cd "$root/repo" || exit 1

# --- What is not -----------------------------------------------------------------
git switch -q main
before=$(on_origin main)
commit four
check "main is not pushed" [ "$(on_origin main)" = "$before" ]
git reset -q --hard origin/main
git switch -q --detach
branches=$(git ls-remote --heads origin)
commit five
check "a detached checkout pushes nothing" [ "$(git ls-remote --heads origin)" = "$branches" ]
check "and says nothing" not says "Not pushed"

# --- Deleting --------------------------------------------------------------------
git switch -q --detach origin/main
git branch -d step/s1 >"$root/message" 2>&1
check "git refuses to delete a pushed branch that is not merged" exists step/s1

# --- When the push fails ---------------------------------------------------------
git switch -q step/s1
git remote set-url origin "$root/gone.git"
commit six
check "without a connection the commit stays" [ "$(git log -1 --format=%s)" = six ]   # git's own doing
check "and the user is told which branch" says "^Not pushed: the commit on step/s1 "
check "with git's reason" says "gone.git"
git remote set-url origin "$root/origin.git"
echo big >big.bin && git add big.bin
commit seven
check "the next commit pushes both" pushed step/s1
before=$(on_origin step/s1)
git rm -q big.bin
commit eight --amend
check "an amended commit doesn't replace the pushed one" [ "$(on_origin step/s1)" = "$before" ]
check "and the user is told" says "^Not pushed"
advice=$(sed -n 's/.*the version here with: //p' "$root/message")
eval "$advice" >/dev/null 2>&1
commit nine
check "after the advice in the message the next commit is pushed" pushed step/s1
check "without what the amend took out" [ -z "$(git ls-tree HEAD big.bin)" ]
check "and with the version pushed before still in the history" git merge-base --is-ancestor "$before" "$(on_origin step/s1)"

[ $failed -eq 0 ] && echo "All cases as expected." || echo "Some cases FAILED."
exit $failed
