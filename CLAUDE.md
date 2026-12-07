# Working on landmotun

Follow `IMPLEMENTATION.md`, "How every session runs". Before starting, read `STATUS.md` (Current step, Not yet checked, Known limits, Open questions) and the groups of `docs/conventions.md` the step touches. `HISTORY.md` is the full record of past steps.

## Before writing code

- In the first message, name the Conventions the step touches: frozen definitions, rules that exist twice, config keys, snapshot version, Python second definitions.
- Build only what the step asks for: no options or extension points for later, and no abstraction without a second user now.
- Out-of-scope findings go into `STATUS.md` Open questions, not the code.

## Checks before the user reviews

The summary lists every check with its result, "not affected" where it doesn't apply.

1. **Build and tests.** Run `echo '{}' | .claude/hooks/test-on-stop.sh` (build and `ctest`) and show the end of `build/debug/claude-stop-hook.log`. Run the step's "done when" commands and show their output.
2. **Second definitions.** `ctest` runs `check_routing.py` and `check_step.py` on `check-64` at n = 1, 2, 0.5 and with several diffusion substeps. If a change to fill, routing, drainage, erosion or diffusion isn't reached by those, also run them by hand on a config that does.
3. **Rules that exist twice** or three times, as Conventions lists (colour ramp, lighting normal, river coverage, mesh vertices, haze): change every copy and say so.
4. **Review.** `/code-review medium` on the step's diff; `high` in a buffer step or when numerics change (fill, routing, drainage, erosion, diffusion, time stepping, ledger). Fix findings that hold up. Don't read the whole diff by hand first.
5. **Simplify.** `/simplify` only in a buffer step or when `git diff main --shortstat` shows over 500 changed lines; else report it skipped. Always remove debug output, dead code, unused parameters and duplication the step added.
6. **Size.** Name, with reasons, each function the step created or lengthened that is over 60 lines, and each non-test source file over 600 lines. List existing long functions for the next buffer step; don't refactor them now.
7. **Docs.** A new rule later steps rely on goes into `docs/conventions.md`, or a header comment it points to. For a changed rule, update all older statements (`STATUS.md`, `docs/`, comments; not `HISTORY.md`). A new config key goes into every file in `configs/`. Update the model card if a process changed.
8. **README.** Update `README.md` (Features, usage, limits, Roadmap) for every new feature or user-visible change (command, option, key, control, config section, install requirement, limit). Retake `docs/images/` if the look changed.

Then say what most deserves close reading, and what wasn't checked and why.

## Buffer steps (milestone review)

On top of what `IMPLEMENTATION.md` lists:

- **Not yet checked.** Check every entry (the user tries app items, Claude the rest), move it to Known limits with a reason, or delete it. None carries over unexamined. Report what closed and what remains.
- **Complexity.** Review the largest files and functions, duplication and dead code; propose refactors and do those the user approves. Open questions lists what was left long on purpose.
- **Rules that exist twice.** Can a copy go, or a test check that they match?
- **Conventions.** Remove stale entries, merge overlaps, shorten test-enforced ones to a pointer to the test.
- **Plan.** Compare what was built with `PLAN.md`'s decision log and raise drift.

## As the project grows

- Prefer a test or script to a written rule.
- Put a rule in a header comment next to its code, and point to it from Conventions.
- Keep this file under about 60 lines; step- or area-specific things go into `STATUS.md` or the code.
