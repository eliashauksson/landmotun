# Model workflow

Which model and subagent does what while landmotun is on the Max plan. It adds to `CLAUDE.md` and `IMPLEMENTATION.md` ("How every session runs") and does not replace them. Their checks, review levels and approval steps still hold.

Changed 2026-12-21 (the user's choice): everything runs on Opus 5.6, and one session plans a step and has subagents build and review it. From S45 to S47c Fable planned each step in a session of its own and Opus built it in another.

## Roles

| Work | Who | Model | Effort |
|---|---|---|---|
| Planning, decisions with the user, checks 1 to 8 of `CLAUDE.md`, records, small fixes, documents | Main session | Opus 5.6 | the saved level |
| Building an approved plan, with its tests | `executor` | Opus 5.6 | `medium`, set in its file |
| Reviewing the change against the plan | `reviewer` | Opus 5.6 | `high`, set in its file |
| Vague, open-ended planning (e.g. rivers on plains do not merge); a second opinion on a major architecture decision | A session of its own | Fable, if the user agrees | the saved level |

- The two subagents are in `~/.claude/agents/` (`executor.md`, `reviewer.md`; not in git). Don't pass a model or effort when starting them.
- Claude suggests Fable only for the last row, says why, and the user decides.
- Never `max` effort: it overthinks and burns the limit.
- Effort is saved per model: `/model opus`, then `/effort <level>`. Use `s` in the `/effort` slider for a one-session change without changing the saved level.
- One model per session. Don't switch with `/model` in the middle of one: the next reply rereads the whole history without the cache. A plan made on Fable goes to a fresh Opus session through the plan file.

## What the subagents get

**`executor`:** the path of the approved plan and the name of the branch. It has not seen the conversation and can't ask the user anything, so whatever was agreed and matters is in the plan. While it works, the main session doesn't edit the same files, and the stop hook waits. Its "done" is not taken on trust: the checks run the tests again.

**`reviewer`:** the paths of the plan and of the full diff, new files included, and nothing else: not the conversation, and not what Claude thinks of the change.

```bash
mkdir -p out/sNN
git add -N .     # new files count too; check git status for strays first
git diff --merge-base main -- . ':(exclude)docs/plans' > out/sNN/step.diff
```

It runs beside `/code-review`, which looks for bugs without knowing the plan. Both come after `/simplify`.

## Plan file

Path: `docs/plans/sNN-plan.md` (e.g. `docs/plans/s45-plan.md`). It is committed on the step branch once the user has approved it, so it merges with the step and plans stay comparable later.

```markdown
# SNN plan: <name>

Planned by: <model>, effort <level>, <date>
Estimated time: building <time>, checks <time>
Approved by user: <date>

## Goal
What the step delivers, in two or three sentences. Link the step in IMPLEMENTATION.md.

## Conventions touched
Frozen definitions, rules that exist twice, config keys, snapshot version, Python second definitions.

## Approach
The design, and why. What was tried for the claim it depends on most, and the result. Alternatives considered and why they were dropped.

## Steps
In the order they are built, each small enough to test on its own. File by file: what is added or changed. New functions with their signature and purpose.

## Numerics
Units, conservation, stability, what must stay bit-identical, what the Python check must reach.

## Tests
New tests and what each proves. Which existing tests must not change.

## Done when
The exact commands and the expected output.

## Risks
What is most likely to go wrong, and what to do if it does.

## Out of scope
What the step must not do, even if tempting.

## Execute notes
Filled in while the step is built: where reality differed from the plan. A second round of the plan goes below it, dated, with the user's approval.
```

## Advisor

Off in every session since 2026-12-19 (the user's choice). Fable advised Opus while it built from 2026-12-15 until then; S45 to S46e were built without it. To turn it on again, put `"advisorModel": "fable"` back in `.claude/settings.json` (not in git).

## Usage limits

- Max: Fable may use up to half of the weekly limit, and it uses the limit faster than Opus. Everything shares one weekly pool.
- Check `/usage` after each session for the first week.
- When Fable's half runs out: open-ended planning waits or runs on Opus (note it in the model lines). Don't buy usage credits for it.
- Back on Pro: Fable bills to usage credits. Return to `opusplan` and use Fable only for milestone plans, if at all.

## Recording for comparison

Add to each step's `HISTORY.md` entry:

```
Models: plan <model>/<effort>, executor <model>/<effort>, reviewer <model>/<effort>
Time, estimated / actual: building <e> / <a>, checks <e> / <a>
Review rounds before approval: <n>
Plan changes while building: <none | what>
Fixes needed after merge (the next buffer step fills it in): <none | step and what>
```

The main session reads its own effort with `echo $CLAUDE_EFFORT` when it writes the plan; the subagents' efforts are in their files. The estimate comes from the plan. Both let effort levels and later estimates be compared step by step.

Two baselines, both in `HISTORY.md`: S29 to S44 (opusplan), and S45 to S47c (planned on Fable, built on Opus in a second session).

## Trial and decision

The trial of the Max plan: one month, starting December 2026 at S45. Before the plan renews, fill in the "Fixes needed after merge" lines that are still open, then compare S45 to S47c, and the steps built with `executor` and `reviewer` since, with S29 to S44:

- Fewer review rounds, fewer plan changes while building, fewer fixes after merge?
- Did plans need less checking by the user?
- Does the `executor` stop when it should, and does the `reviewer` find what `/code-review` does not?
- Did the advisor (on from 2026-12-15 to 2026-12-19) add anything that S45 to S46e, built without it, lacked?
- Where did `/usage` end up each week?

Clearly better: stay on Max. Slightly better: back to Pro with `opusplan`, and Fable on credits for milestone plans only. Record the decision in `PLAN.md`'s decision log.
