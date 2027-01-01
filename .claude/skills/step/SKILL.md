---
name: step
description: Runs a numbered step (S12) or another large change, from plan to merge, and the speed step and buffer step that end a milestone. Use when the user says "do S12" or "finish S12", asks to plan, build or go on with a step, or approves a step's plan. Not for small fixes, clear changes or documents.
---

# How a step runs

## Plan

1. Open `step/sNN-name`. Read the step, the conventions it touches and the code.
2. Try the claim the plan depends on most on real data, in `out/sNN/`. If it fails, tell the user before planning further.
3. Write `docs/plans/sNN-plan.md`, about a page:
   - **Goal**, and what the user will see
   - **Choices for the user**, each with a recommendation
   - **Approach**, with what the trial showed, and the conventions, formats or pinned results that change
   - **Tests**, with where each expected value comes from
   - **Done when**: commands and expected output
   - **Out of scope**
4. Show it and wait for approval. Commit it before that only with "**Draft, not approved.**" as its first line.

## Build

Build it yourself, with the tests, and commit each working stage. Settle details yourself and note under "## Execute notes" where you left the plan. Go back to the user only if the goal, one of their choices or the design no longer holds.

## Two places

A step is planned and built in the cloud (`CLAUDE_CODE_REMOTE` is `true`), then tried and finished on the laptop, which has the graphics card, Codex and the large worlds. It can also run on the laptop from start to end.

1. **Cloud:** when the tests pass, write **the hand-over**, the plan's section "## Hand-over": what to look at, what is open. `tools/try.sh` runs its code blocks that start with ` ```bash run ` (worlds, studies, timings; small results go to `$RESULTS`, worlds to `out/sNN/`) and ` ```bash open ` (the program at the right place).
2. **Laptop:** the user runs `tools/try.sh sNN` and looks. The results are pushed to `docs/plans/sNN-results/`.
3. **Cloud:** fetch the branch, make the changes they ask for, renew the hand-over, until they are satisfied.
4. **Laptop, "finish sNN":** the section below.

## Finish

1. Merge `main` in. Read your own diff once: remove dead code, debug output and doubles.
2. Interface text, if any, comes from Codex now (`write-docs`), as it is code.
3. **Two reviews**, side by side, with the code left alone meanwhile:
   - **Codex:** `tools/codex-review.sh sNN docs/plans/sNN-plan.md`
   - **The `reviewer` subagent**, with the paths of the plan and of the diff (`git diff --merge-base main -- . ':(exclude)docs/plans' > out/sNN/step.diff`), and nothing else.

   Meanwhile Codex writes the documents, and you take new pictures for the README if something visible changed (`docs/images/README.md`).
4. Check each finding against the code. Fix what holds up and belongs to the step; put the rest into `docs/open-questions.md`. No second round, unless a fix changes the numerics: then the `reviewer` sees that fix.
5. Update conventions, model cards and older statements that no longer hold. Run `python3 tools/python/check_docs.py`.
6. Commit, then test that commit from a clean checkout, which also finds files that were never added: `git worktree add --detach out/sNN/clean HEAD`, and there `echo '{}' | .claude/hooks/test-on-stop.sh --always` and the presets `release` and `tsan`. Remove the worktree.
7. **Summary for the user:** what changed, the findings that mattered, what deserves close reading (file and line), what wasn't checked. Then ask for the merge. If a fix changed what they had tried, they look again first.

## Merge

After approval: the records, then the merge (`git merge --no-ff`, "Merge sNN: ..."), the push, and `git branch -d` here and on GitHub. Never `-D`.

- `HISTORY.md`, at the end, about ten lines: what was built, what the user decided, the figures that matter, what the reviews found, what wasn't checked.
- `STATUS.md`: rewritten, not added to. What a later step must know goes into conventions, a header comment or `docs/step-notes.md`.
- `PLAN.md`'s decision log, if the user decided something that changes the plan.
- `out/`: delete trial output that a script can make again. Keep scripts, tables, downloads, and the worlds that `docs/out-folder.md` names; update that file.

## Speed step

Every milestone has one, after its last feature and right before the buffer step, which then reviews the faster code too. It makes the program faster in depth and adds no features. Plan it like any step; `docs/plans/speed3-plan.md` is the example.

- **Measure first,** before the plan: a profile of everything the user waits for, not only what the milestone added. That is a simulation step at 4096² and 2048² from evolved worlds, a new map, opening and saving, a new picture in the app, and drawing (`--frame-times`). Compare with the figures of the last speed step, and name what the milestone made slower.
- **The plan** ranks what could be cut: time saved (measured or estimated), whether the land changes, and the cost. It sets a target for each part that is worth it, with the trial that shows it can be reached. If nothing is worth it, show the user the figures and propose to skip the rest.
- **The land stays the same bit for bit,** shown with `speed_compare.py bits`. A gain that changes it is a choice for the user and a part of its own, merged only if it is at least as exact as before.
- **Done when** the old and the new program, timed in turn on the laptop on mains, meet the targets, or the summary says by how much they miss and why. Peak memory is measured too.
- What was tried without gain goes into `docs/open-questions.md`, so that nobody tries it again.

## Buffer step

It ends a milestone and adds no features. Plan it like any step. It has:

- every entry of "Not yet checked": check it, let the user try it, or make it a known limit with a reason
- `/simplify` over what the milestone built, long functions, and copies of rules that can go; results stay bit for bit
- one reading of `docs/open-questions.md`, `docs/known-limits.md`, `docs/step-notes.md`, conventions and `PLAN.md`'s decisions: remove what no longer holds
- what the reviews found since the last one, and which test would have caught it
- `/code-review high` beside the two reviews, then the tag, and a draft of the next milestone.
