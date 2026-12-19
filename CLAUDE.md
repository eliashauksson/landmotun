# Working on landmotun

Follow `IMPLEMENTATION.md`, "How every session runs". Before starting, read `STATUS.md` (Current step, Not yet checked, Known limits, Open questions) and the groups of `docs/conventions.md` the step touches. `HISTORY.md` is the full record of past steps.

## Two sessions per step

A step is planned in one session and built in another. `model-workflow.md` has the models, effort levels, plan file template, advisor and usage limits.

- **Plan session** (Fable, plan mode): also read the code the step changes and agree the plan with the user. Before it is approved, try the claim it depends on most, and is least sure of, with a throwaway script on real data (in gitignored `out/`), measured on what the user will see; the plan gives the result. Then leave plan mode, write only `docs/plans/sNN-plan.md` and commit it on the step branch. No code changes. A milestone draft or `PLAN.md` decision is the exception: write those documents, on their own branch.
- **Execute session** (Opus): also read `docs/plans/sNN-plan.md`. Follow it and don't plan again. If it proves wrong, stop, write what was found under its "Execute notes" and tell the user.
- Asked to build a numbered step that has no plan file: say so before writing code.
- Don't change the model in the middle of a session.

## Before writing code

- In the first message, name the Conventions the step touches (in an execute session, from the plan file): frozen definitions, rules that exist twice, config keys, snapshot version, Python second definitions.
- Build only what the step asks for: no options or extension points for later, and no abstraction without a second user now.
- Out-of-scope findings go into `STATUS.md` Open questions, not the code.

## Checks before the user reviews

If the step changes what the app shows, first ask the user for a look, as soon as it works and the tests that cover it pass: name what to open and what to look for. The checks and documents come after that look.

The summary lists every check with its result, "not affected" where it doesn't apply.

1. **Build and tests.** Run `echo '{}' | .claude/hooks/test-on-stop.sh` (build and `ctest`) and show the end of `build/debug/claude-stop-hook.log`. Run the step's "done when" commands and show their output. Start everything that opens the app's window (`--smoke`, `--check-shading`, `--frame-times`, screenshots) with `python3 tools/python/run_beside.py <program> ...`, so it opens on the terminal's workspace and not where the user is working.
2. **Second definitions.** `ctest` runs `check_routing.py` and `check_step.py` on `check-64` at n = 1, 2, 0.5 and with several diffusion substeps. If a change to fill, routing, drainage, erosion or diffusion isn't reached by those, also run them by hand on a config that does.
3. **Rules that exist twice** or three times, as Conventions lists (colour ramp, lighting normal, river coverage, mesh vertices, haze): change every copy and say so.
4. **Simplify.** `/simplify` only in a buffer step or when `git diff main --shortstat -- src apps shaders tools` shows over 500 changed lines (tests and documents don't count); else report it skipped. Always remove debug output, dead code, unused parameters and duplication the step added.
5. **Review.** `/code-review medium` on the step's diff, after `/simplify`'s changes are in; `high` in a buffer step or when numerics change (fill, routing, drainage, erosion, diffusion, time stepping, ledger). Fix findings that hold up. Don't read the whole diff by hand first.
6. **Size.** Name, with reasons, each function the step created or lengthened that is over 60 lines, and each non-test source file over 600 lines. List existing long functions for the next buffer step; don't refactor them now.
7. **Docs.** A new rule later steps rely on goes into `docs/conventions.md`, or a header comment it points to. For a changed rule, update all older statements (`STATUS.md`, `docs/`, comments; not `HISTORY.md`). A new config key goes into every file in `configs/`. Update the model card if a process changed.
8. **README.** Update `README.md` (Features, usage, limits, Roadmap) for every new feature or user-visible change (command, option, key, control, config section, install requirement, limit). Whenever what a picture in `docs/images/` shows changes, retake it in the same step, before the review (`docs/images/README.md`).

Then say what most deserves close reading, and what wasn't checked and why.

## Buffer steps (milestone review)

On top of what `IMPLEMENTATION.md` lists:

- **Sessions.** The plan session does the reading below (complexity, rules that exist twice, Conventions, plan) and sorts the Not-yet-checked entries. The execute session checks those entries, does the approved refactors and runs checks 1 to 8.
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
