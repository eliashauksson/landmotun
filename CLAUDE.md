# Working on landmotun

Read `STATUS.md` first. Look up the rest when the work touches it: the groups of `docs/conventions.md`, the step in `IMPLEMENTATION.md`, `docs/known-limits.md`, `docs/open-questions.md`. `HISTORY.md` is the archive.

## What the user decides

1. **What to build,** and choices of taste or direction. For a step: a short plan, approved before any code.
2. **How it looks,** for anything visible. Claude can't judge a window for them.
3. **The merge into `main`,** always. Approval covers the records, `git merge --no-ff`, the push of `main` and the clean-up.

Claude decides the rest and says what it chose. Ask one question at a time, with a recommendation.

## Two sizes of work

- **Direct:** fixes, documents, and behaviour changes that are clear from what was asked. No plan. If program behaviour changes: tests, then `/code-review medium`.
- **A step:** a numbered step, or anything that touches numerics, a frozen definition, a file format, a public interface or a pinned result, or that leaves a real design choice open. Use the skill `step`, also for the speed step and the review that end a milestone. If direct work turns out to be this, stop and plan.

## Codex

OpenAI's Codex **reviews every step at the end** and **writes the texts for readers**: README, guides, research, studies, texts around pictures, interface text (skill `write-docs`). Claude writes plans, records, conventions, model cards and comments.

It runs only on the laptop (`codex login status`). A step's finish waits for the laptop. If Codex fails there or its limit is used up, go on without it: `/code-review high` takes the review's place, Claude writes the texts, and the summary says so. Never work around its fence.

## Always

- **Branch first,** from an up-to-date `main`: `step/`, `fix/`, `docs/`, `chore/` or `plan/`. A hook refuses edits on `main` and `claude/...`. Another session's unsaved work: use a worktree. Commit each working stage; a hook pushes it, so never amend or rebase, merge `main` in.
- **Every code change has tests.** Expected values come from a formula, a second definition or real data, never from the new code's own output. See each new test run and fail once with its rule broken in the least visible way (two inputs swapped, one sign, one part), with inputs that all differ and the default's other processes on.
- **Build only what is asked.** Other findings go into `docs/open-questions.md`.
- **Report the result first,** in plain sentences, then what the user has to decide and what was not checked. Give a rough time with a plan or a long run.
- Never delete worlds, downloaded data or unmerged work that can't be made again without asking.

## This project

- **Build and test:** `echo '{}' | .claude/hooks/test-on-stop.sh` (preset `debug`, sanitizers; log in `build/debug/claude-stop-hook.log`). It runs by itself when Claude stops, and skips code that has passed. By hand: `cmake --preset X && cmake --build --preset X && ctest --preset X --output-on-failure`, X also `release` or `tsan`.
- **Second definitions:** `ctest` runs `check_routing.py` and `check_step.py` on small cases. If a change to fill, routing, drainage, erosion or diffusion isn't reached by them, run them by hand on a config that does.
- **Rules that exist twice** (colour ramp, lighting normal, river coverage, mesh vertices, haze): change every copy. Conventions has the list.
- **A new config key** goes into every file in `configs/`.
- **Windows:** open them unseen, with `python3 tools/python/run_hidden.py <program> ...`, in the cloud `tools/cloud-window.sh <program> ...`. `--frame-times` only on the laptop, with `run_beside.py`.
- **Laptop:** start full builds, studies and timings with `~/.claude/tools/heavy.sh` (timings with `--timing`), so that sessions don't spoil each other's timings.
- **`out/`** holds trials and worlds, isn't in git and never travels: scripts do. `docs/out-folder.md` says what is there.
