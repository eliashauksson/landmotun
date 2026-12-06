# Working on landmotun

This file is loaded every session. The session routine (start, branch, review, approval, merge, push) is in `IMPLEMENTATION.md` under "How every session runs". Follow it. This file adds the checks that routine relies on. `STATUS.md` says where things stand. Read its Current step, Not yet checked, Known limits and Open questions before starting. The Conventions are in `docs/conventions.md`, in groups by area: read the groups the step touches. `HISTORY.md` holds each step's full record.

## Before writing code

- In the first message, name the Conventions this step touches: frozen definitions, rules that exist twice, config keys, the snapshot version, the Python second definitions.
- Build only what the step asks for. Add no options, abstractions or extension points for later steps. An abstraction needs a second user now, not later.
- Anything noticed but out of scope goes into Open questions in `STATUS.md`, not into the code.

## Checks before the user reviews

Do all of these before showing the step. The summary lists each one with its result. Write "not affected" where a check doesn't apply; never leave one out.

1. **Build and tests.** Run `echo '{}' | .claude/hooks/test-on-stop.sh` (the stop hook's script: debug build plus `ctest`; it records a pass so the hook doesn't repeat it). Show the end of `build/debug/claude-stop-hook.log`. Run the step's "done when" commands and show their output.
2. **Second definitions.** `ctest` runs `check_routing.py` and `check_step.py` on `check-64` at n = 1, 2 and 0.5, and with several diffusion substeps. If the step changed the fill, routing, drainage, erosion or diffusion in a way those cases don't reach, also run them by hand on a config that does.
3. **Rules that exist twice.** If the step touched one copy of a rule Conventions lists as existing twice or three times (colour ramp, lighting normal, river coverage, mesh vertices, haze), change every copy and say so.
4. **Review.** Run `/code-review medium` on the step's diff, or `/code-review high` in a buffer step or one that changes numerics (fill, routing, drainage, erosion, diffusion, time stepping, the ledger). Fix the findings that hold up. Don't also read the whole diff by hand first.
5. **Simplify.** Run `/simplify` only in a buffer step, or when `git diff main --shortstat` shows over 500 changed lines; otherwise report it as skipped. In every step, remove any debug output, dead code, unused parameters or duplication the step added.
6. **Size.** Name every function the step created or lengthened that is now over 60 lines, and every non-test source file now over 600 lines, with a reason for each. Don't refactor existing long functions mid-step. List them for the next buffer step.
7. **Docs.** A new rule that later steps rely on goes into `docs/conventions.md`, or into a header comment that it points to. When a rule changes, search the repo for older statements of it (`STATUS.md`, `docs/`, comments) and update them all; `HISTORY.md` is a record and stays as written. A new config key goes into every file in `configs/`. Update the model card if a process changed.
8. **README.** Every new feature updates `README.md` in the same step, as does any change a user sees (command, option, key, control, config section, install requirement, limit): Features, usage, limits and Roadmap. Retake the pictures in `docs/images/` if the look they show changed. Say what changed, or "not affected".

Then say what most deserves close reading (numerics, units, conservation, anything surprising) and what wasn't checked, and why.

## Buffer steps (milestone review)

These come on top of what `IMPLEMENTATION.md` lists for the step:

- **Not yet checked.** Go through every entry in `STATUS.md`'s "Not yet checked". Check it (the user tries the app items; Claude runs the rest), or move it to Known limits with its reason, or delete it. Nothing stays on the list unexamined into the next milestone. Report what was closed and what remains.
- **Complexity.** Review the largest files and functions, duplication across files, and dead code. Propose refactors and do the ones the user approves. `STATUS.md` (Open questions) lists what was left long on purpose.
- **Rules that exist twice.** For each one, check whether a copy can go or a test can check that the copies match.
- **Conventions.** Remove entries that no longer hold and merge overlaps. Shorten an entry that a test now enforces to a pointer to that test.
- **Plan.** Check that what was built still matches the decision log in `PLAN.md`, and raise any drift.

## Not forgetting as the project grows

- If a test or script can check a rule, add the check. A written rule is the fallback.
- Put a rule next to the code it governs, as a header comment, and point to it from Conventions.
- Keep this file under about 60 lines. Anything that belongs to one step or one area goes into `STATUS.md` or the code.
