# Working on landmotun

Follow `IMPLEMENTATION.md`, "How every session runs". Before starting, read `STATUS.md` (Current step, Not yet checked, Known limits, Open questions) and the groups of `docs/conventions.md` the step touches. `HISTORY.md` is the full record of past steps.

## How a step runs

One Opus session plans a step, has the `executor` subagent build it and the `reviewer` subagent review it. `model-workflow.md` has the models, the plan file template, the reviewer's diff command and usage limits. These rules are for the main session: if you are the `executor`, your plan is already approved, so build it and don't plan again, hand it on or commit.

- **Plan.** Anything that is not a small fix gets a written plan first; wait for the user's approval before changing code. Read the code the step changes, and put open choices to the user one at a time. Before approval, try the claim the plan depends on most, and is least sure of, with a throwaway script on real data (in gitignored `out/`), measured on what the user will see; the plan gives the result. Once approved, commit it as `docs/plans/sNN-plan.md` on the step branch. It must stand on its own: the subagents have not seen the conversation.
- **Build.** Hand the approved plan to the `executor`. If it stops because the plan doesn't fit, write what was found under the plan's "Execute notes", tell the user and get the changed plan approved. Don't improvise a new design.
- **Review.** Give the `reviewer` only the plan and the full diff, new files included. Show the user its findings.
- Don't pass a model or effort when starting the two; their files set both.
- **Small fixes and documents:** do them directly, on a branch, without this process. Milestone drafts and `PLAN.md` decisions are approved first, then written by the main session.
- Everything runs on Opus 5.6. Suggest Fable only for vague, open-ended planning or a second opinion on a major architecture decision. Don't change the model in the middle of a session.
- **Heavy jobs,** for the `executor` too: one at a time where possible, never more than two. `ctest` already uses all 8 cores, and the laptop has stopped under load.
- **Approval of a finished step** covers its records, commit, merge and push to `origin`. Don't ask again for each.
- **Clean-up, automatic after every step.** Once a step is approved and before its commit, go through `out/` and the top folder, decide what can go and delete it without asking (the user's choice, 2026-12-24). **Delete:** trials' worlds, worlds a later step replaced, copies of the source and worktrees whose work is merged. **Keep:** the worlds of the last finished step, of the milestone's start and behind today's default values; what a document, a script in use or a coming step names; and always scripts, tables, logs, look pages, patches, elevation tiles and source texts. First check that the figures are in a study or plan, that no other session or program uses the files, and that the worktree has no unsaved work. Ask only about what can't be made again. Move pasted screenshots to `pictures/screenshots/`. List what went in `out/deleted/<date>.txt`, say in `STATUS.md` what is left and where, and give the user the sizes before and after.
- **Reports.** Start with the result and what it means for the user, then what they need to decide. Use plain, full sentences, explain a term or step number the first time, and leave out side details that change nothing for them; those go into the records. Where figures are compared or change over time, show a chart, and keep a table for exact values.
- **Time.** Give a rough time with every plan (building and checks separately) and when starting a trial or long run. Base it on how long similar steps took. Say so when it turns out much longer, and give the actual time at the end.

## Before writing code

- In the first message, name the Conventions the step touches, and list them in the plan: frozen definitions, rules that exist twice, config keys, snapshot version, Python second definitions.
- Build only what the step asks for: no options or extension points for later, and no abstraction without a second user now.
- Out-of-scope findings go into `STATUS.md` Open questions, not the code.

## Checks before the user reviews

If the step changes what the app shows, first ask the user for a look, as soon as it works and the tests that cover it pass: name what to open and what to look for. The checks and documents come after that look.

**The look page.** When the user has to judge pictures or choose between versions, make one local page, `out/sNN/look.html`, and give the command that opens it. It has the question at the top, before and after of the same place at the same scale, the spots to look at marked and zoomed in, and the key figures as a small chart. Make it polished and easy to read. The user answers in the terminal. What pictures can't show (movement, controls) is still looked at in the app.

In the summary, checks that passed or don't apply share one line; one that failed, was skipped or surprised gets its own explanation. `HISTORY.md` gets every check with its result.

1. **Build and tests.** Run `echo '{}' | .claude/hooks/test-on-stop.sh` (build and `ctest`) and show the end of `build/debug/claude-stop-hook.log`. Run the step's "done when" commands and show their output. Start everything that opens the app's window (`--smoke`, `--check-shading`, `--frame-times`, screenshots) with `python3 tools/python/run_beside.py <program> ...`, so it opens on the terminal's workspace and not where the user is working.
2. **Second definitions.** `ctest` runs `check_routing.py` and `check_step.py` on `check-64` at n = 1, 2, 0.5 and with several diffusion substeps. If a change to fill, routing, drainage, erosion or diffusion isn't reached by those, also run them by hand on a config that does.
3. **Rules that exist twice** or three times, as Conventions lists (colour ramp, lighting normal, river coverage, mesh vertices, haze): change every copy and say so.
4. **Simplify.** `/simplify` only in a buffer step or when `git diff main --shortstat -- src apps shaders tools` shows over 500 changed lines (tests and documents don't count); else report it skipped. Always remove debug output, dead code, unused parameters and duplication the step added.
5. **Review.** After `/simplify`'s changes are in: the `reviewer` on the plan and the full diff, and `/code-review medium` on the step's diff; `high` in a buffer step or when numerics change (fill, routing, drainage, erosion, diffusion, time stepping, ledger). Show the findings and fix those that hold up. Don't read the whole diff by hand first.
6. **Size.** Name, with reasons, each function the step created or lengthened that is over 60 lines, and each non-test source file over 600 lines. List existing long functions for the next buffer step; don't refactor them now.
7. **Docs.** A new rule later steps rely on goes into `docs/conventions.md`, or a header comment it points to. For a changed rule, update all older statements (`STATUS.md`, `docs/`, comments; not `HISTORY.md`). A new config key goes into every file in `configs/`. Update the model card if a process changed.
8. **README.** Update `README.md` (Features, usage, limits, Roadmap) for every new feature or user-visible change (command, option, key, control, config section, install requirement, limit). Whenever what a picture in `docs/images/` shows changes, retake it in the same step, before the review (`docs/images/README.md`).

Then say what most deserves close reading, and what wasn't checked and why.

## Buffer steps (milestone review)

On top of what `IMPLEMENTATION.md` lists:

- **Order.** The plan comes from the reading below (complexity, rules that exist twice, Conventions, plan) and sorts the Not-yet-checked entries. After approval the `executor` does the refactors; the main session checks the entries and runs checks 1 to 8.
- **Not yet checked.** Check every entry (the user tries app items, Claude the rest), move it to Known limits with a reason, or delete it. None carries over unexamined. Report what closed and what remains.
- **Complexity.** Review the largest files and functions, duplication and dead code; propose refactors and do those the user approves. Open questions lists what was left long on purpose.
- **Rules that exist twice.** Can a copy go, or a test check that they match?
- **Conventions.** Remove stale entries, merge overlaps, shorten test-enforced ones to a pointer to the test.
- **Plan.** Compare what was built with `PLAN.md`'s decision log and raise drift.
- **Later fixes.** Fill in "Fixes needed after merge" in `HISTORY.md` for every step since the last buffer step, from `git log` and the later entries: none, or which step fixed what.

## As the project grows

- Prefer a test or script to a written rule.
- Put a rule in a header comment next to its code, and point to it from Conventions.
- Keep this file under about 60 lines; step- or area-specific things go into `STATUS.md` or the code.
