# Plan: steps built in the cloud, finished on the laptop

Planned by: Claude, 2026-12-28. Approved by user: 2026-12-28

## Goal

A step is planned, built and changed in a cloud session. The user tries it on the laptop. Review, final build and merge follow on the laptop, where Codex, the graphics card and the large worlds are.

| | Where | The user | Claude |
|---|---|---|---|
| 1 | Cloud | "do S64", approves the plan | plans, builds, runs all tests and window checks, pushes the branch |
| 2 | Laptop | `tools/try.sh s64`, tries the program | the script fetches the branch, builds `release`, makes any large worlds in `out/`, opens the program, pushes tables and logs |
| 3 | Cloud | says what to change | changes it, tests, pushes; back to 2 until the user is happy |
| 4 | Laptop | a Claude session: "finish S64" | the three reviews, fixes, documents with Codex, frame times, the final clean build in all presets |
| 5 | Laptop | approves | merges and pushes `main` |

- Large worlds never travel: the cloud pushes configs and scripts, the laptop makes the worlds.
- One side works at a time, and each pulls the branch before it starts. A hand-over section in the step's plan file says what to run, what to look at and what is open.
- If a review finding changes what the user tried, they try it again before approving.
- Small fixes, bounded changes and documents can be done entirely in either place, the merge included (the user, 2026-12-28).

## Steps

1. A cloud environment "Landmotun" with a setup script: system libraries, Python packages, git hooks, and `executor`, `reviewer`, `heavy.sh` and the global rules from the workflow's repository. Not a file of this repository, so not in the diff.
2. `tools/try.sh` for stage 2, with the test `tools/try-test.sh`. It works in a folder of its own.
3. `tools/cloud-window.sh`, which runs `--smoke` and `--check-shading` without a graphics card.
4. The rules: `CLAUDE.md` (under 1,400 words, by cutting only what is said elsewhere), the skills `step` and `buffer-step`, `checks.md`, `development-workflow.md`, the decision log in `PLAN.md`. Cloud sessions may push `step/...` branches, but never merge a step.

No program code, config key or file format changes.

## Tests

`tools/try-test.sh`: a made-up repository and origin. Each rule of `try.sh` is broken on purpose and has to be caught.

## Done when

- The scripts' tests pass, `--check-shading` and `--smoke` pass through `tools/cloud-window.sh`, and the `reviewer` has checked the change.
- A new cloud session in "Landmotun" passes the stop hook and can start the `executor`, with nothing installed by hand.
- S49d has gone through all five stages. Only then are the rules offered to the workflow's repository.

## Risks

- Pushing `step/...` from the cloud is untested. If it is refused, the cloud uses the name of the branch it was given, if that is not `claude/...`, where the guard allows no commits.
- `try.sh` has not run on the user's desktop. Its first real run is S49d's.

## Out of scope

A laptop part that starts by itself, moving worlds through a storage service, changes to the workflow's repository.

## Execute notes

- The user had renamed the environment that the session ran in to "Landmotun", so it got the setup script and no new one was made.
- `try.sh` refuses a `claude/...` branch, as the branch guard allows no commit of the results there. It says so when a plan asks for nothing to be run, pushes only the end of a log over 1 MB, and cleans up when the results can't be committed.
- The plan said both that small work can be done entirely in the cloud and that the cloud never pushes `main`. The user decided for the first.
- Merged before S49d's trial, as `tools/try.sh` has to be on the laptop's `main` for it.
- Reviewed again on the laptop after the merge, with Codex. `try.sh` now leaves the branch before the program opens, runs every `run` and `open` block of the hand-over, finds the plan when the branch doesn't name its step, writes the home folder `~` in all text results, and refuses a try folder that is no checkout.
