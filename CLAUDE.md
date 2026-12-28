# Working on landmotun

Before starting, read `STATUS.md` (Current step, Not yet checked, Known limits, Open questions) and the groups of `docs/conventions.md` the work touches. `HISTORY.md` has the past steps, `development-workflow.md` the reasons; read only the section that a skill sends you to.

**"What's the next step?"** needs no skill. Read `STATUS.md` (Current step, Next action) and `git log`, fetch and list the branches not merged into `main`, and say where the next step stands: to be planned, ready to build, to be tried or to be finished.

## Which way a piece of work goes

| Work | What it is | How |
|---|---|---|
| A small fix | Also a rename, a typo, or documents that you write | Directly. No plan, `executor`, `reviewer` or skill |
| Texts for readers | README, guides, research and study texts, interface text | Directly, with the skill `write-docs`. No plan, `executor` or `reviewer` |
| **A bounded change** | The behaviour changes in a known way, under about 200 lines of program code, and no frozen definition, file format, public interface, pinned result or rule that exists twice is touched | The short process below |
| A numbered step, or anything larger than a bounded change | Also when you go on with one or its plan was just approved | The skill `step` |
| A buffer step | The review that ends a milestone | The skills `buffer-step` and `step` |
| A milestone draft or a `PLAN.md` decision | No code changes | Discussed and approved like a plan, then written by you |

Load the skill before you start. If it isn't available, read `.claude/skills/step/SKILL.md`. The `executor` and `reviewer` follow their own files and start none of these skills; an `executor`'s plan is already approved.

**Bounded change.** Show a plan of at most 250 words in the terminal (goal, files, Conventions touched, tests with their expected values, done when, out of scope) and wait for approval. Build it yourself. If it changes what the program shows, the user looks first. Then `/code-review medium` and, once the documents are done, the `reviewer` with the plan and the full diff. Codex reviews it only if it touches a part reviewed at `high` ("This project"). Run checks 1, 2, 4, 7 and 8 of `.claude/skills/step/checks.md`, show the findings and ask for approval to merge. `HISTORY.md` gets one line; `STATUS.md` changes only if its Next action, limits or open questions do. If it grows past these limits, stop and plan it as a step.

**Work of every size**

- **Branch first.** Before the first edit, a plan's included, open a branch from an up-to-date `main` that passes its tests: `step/...`, `fix/...`, `docs/...`, `chore/...`, `plan/...`. Unrelated work gets its own, in a worktree if another session has unsaved work here. Delete merged branches, on GitHub too.
- If a small fix turns out bigger, stop and plan. Otherwise run the stop hook, and checks 7 and 8 of `.claude/skills/step/checks.md` if they apply.
- **Commit each working stage:** the approved plan, the `executor`'s report, the user's look, review fixes, any pause. `post-commit` pushes the branch: don't amend or rebase it, merge `main` in.
- Commit messages: a subject (what changed, or "unfinished"), short bullets, attribution lines.
- Two approvals: the plan, before any code changes, and the finished work, before the merge. The second covers records, merge (`git merge --no-ff`) and pushing `main`. Branch commits and pushes need none.

## Two places

**A step is planned, built and changed in the cloud (`CLAUDE_CODE_REMOTE` is `true`), tried by the user on the laptop with `tools/try.sh sNN`, then reviewed and merged there ("finish sNN").** The skill `step` has the details. Other work goes in either place.

- The cloud pushes the work's branch, `step/...` included, never `main`.
- One place works at a time. Fetch and merge the branch before you start.
- Worlds and `out/` never travel: the laptop makes the worlds from pushed configs and scripts.

## Every session

- **One question at a time,** in each message or AskUserQuestion call, with your recommendation.
- **Models.** Claude runs on Opus 5.6. Suggest Fable only for vague, open-ended planning or a second opinion on a major architecture decision, and let the user decide. Don't change the model in a session.
- Don't pass a model or effort when starting the `executor` or `reviewer`; their files set both.
- **Build only what is asked:** no options or extension points for later, and no abstraction without a second user now. Out-of-scope findings go into `STATUS.md` Open questions, not the code.
- **Tests come with every code change** and prove what it does: unit tests in the project's framework, or check scripts that the test run starts. Each new test is seen to fail once: break the rule it checks on purpose, run it, restore the code. The report names each rule and whether it was caught; a test that misses its broken rule is strengthened.
- **You write** plans, records, conventions, model cards, commit messages, the workflow's files, prompts, model inputs, comments, docstrings and isolated version, date or count updates. Codex writes the texts for readers.
- **Reports.** Start with the result and what it means for the user, then what they need to decide. Use plain, full sentences, explain terms and step numbers the first time, and leave side details to the records. Show a chart where figures are compared or change over time, a table for exact values.
- **Time.** Give a rough time, based on similar steps, with every plan (building and checks separately), trial and long run. Say when it takes much longer, and the actual time at the end.
- **Slow commands,** for the `executor` too: drop none. Run independent ones together, except timings, and make checking or measuring scripts finish in about a minute, unless accuracy needs longer.

## Without Codex

This overrides all Codex instructions here and in the skills. Run `codex login status` once when starting each piece of work (0 is logged in; the cloud has no Codex).

On failure skip Codex: no task files and neither script. Don't stop, ask, wait, install it or log in. Write its texts yourself, in every language; the `executor` still skips documents. Keep the other reviews. Say so in the summary.

If a script fails later (expiry, exhausted quota), do the same.

## This project

- **Build and test:** `cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure` (sanitizers)
- **Other presets:** `release` and `tsan`, built and tested in full, side by side, and again after fixes to the code
- **Stop hook's log:** `build/debug/claude-stop-hook.log`
- **Program code:** `src apps shaders tools`
- **Reviewed at `high`:** numerics: fill, routing, drainage, erosion, diffusion, time stepping, ledger
- **Second definitions:** `ctest` runs `check_routing.py` and `check_step.py` on `check-64` at n = 1, 2, 0.5 and with several diffusion substeps. If a change to fill, routing, drainage, erosion or diffusion isn't reached by those, also run them by hand on a config that does.
- **Rules that exist twice** or more: colour ramp, lighting normal, river coverage, mesh vertices, haze (Conventions has the list)
- **Config files:** every file in `configs/`
- **In a plan:** "Conventions touched" also names the snapshot version, and "Correctness" is called "Numerics".
- **Worth close reading:** numerics, units, conservation, anything surprising.
- **Interface text** is the app's and `lmcli`'s.
- **Windows:** run `--smoke`, `--check-shading` and screenshots unseen, with `python3 tools/python/run_hidden.py <program> ...`, in the cloud with `tools/cloud-window.sh <program> ...`; only `--frame-times` with `run_beside.py`, behind the user's windows, and never in the cloud.
- **Clean-up:** worlds count as output of trials, and elevation tiles as downloaded data. Keep the worlds of the last finished step, of the milestone's start and behind today's default values. Pasted screenshots go to `pictures/screenshots/`.
- **Remote:** `origin` (private), pushed.
- **Heavy jobs** (full builds, tests, studies): start in the background with `~/.claude/tools/heavy.sh <command>`; timings with `--timing` before the command, to run alone. If it waits, tell the user for what and how long.
- **The trial of the Max plan** and its baselines: `model-workflow.md`.

## As the project grows

- Prefer a test or script to a written rule.
- Put a rule in a header comment next to its code, and point to it from Conventions.
- Keep this file under 1,400 words; step- or area-specific things go into `STATUS.md` or the code.
