# Model workflow

How Claude Code sessions are split between models while landmotun is on the Max plan. It adds to `CLAUDE.md` and `IMPLEMENTATION.md` ("How every session runs") and does not replace them. Their checks, review levels and approval steps still hold.

Trial: one month on Max, starting December 2026 at S45. Decide before the plan renews (see "Trial and decision").

## Roles

| Work | Model | Effort | Session |
|---|---|---|---|
| Planning a step (approach, files, risks, tests, "done when") | Fable | `high` | Plan session |
| Milestone drafts, buffer-step reviews, PLAN.md decisions | Fable | `high`, `xhigh` if the design is open | Plan session |
| Hard open problems (e.g. rivers on plains do not merge) | Fable | `xhigh` | Plan session |
| Implementing a step, tests, checks 1 to 8 of `CLAUDE.md` | Opus | `high` | Execute session |
| Docs only, README, small fixes, renames | Opus | `medium` | Execute session |
| A numeric bug that two Opus attempts did not fix | Fable | `high` | Plan session (diagnosis only) |

Never `max` effort: it overthinks and burns the limit. Effort is saved per model, so set it once:

```
/model fable   then   /effort high
/model opus    then   /effort high
```

Use `s` in the `/effort` slider for a one-session change (e.g. `medium` for a docs-only session) without changing the saved level.

## One model per session

Don't switch with `/model` in the middle of a session. The next reply rereads the whole history without the cache. The plan goes from the Fable session to the Opus session through a file instead.

**Plan session (Fable)**
1. Start: `CLAUDE_CODE_DISABLE_ADVISOR_TOOL=1 claude --model fable` (no advisor), then enter plan mode.
2. Read `STATUS.md`, the step in `IMPLEMENTATION.md`, the groups of `docs/conventions.md` the step touches, and the code it changes.
3. Discuss the plan with the user until they approve it. Before that, try the claim it depends on most with a throwaway script on real data (`CLAUDE.md`), and write the result under Approach.
4. Leave plan mode, create the branch `step/sNN-name`, write only the handoff file (below) and commit it on that branch. No code changes.
5. End the session.

**Execute session (Opus)**
1. Start fresh: `claude`. The project settings choose Opus with Fable as advisor.
2. Read `CLAUDE.md`, `STATUS.md` and the handoff file. The handoff file is the plan: follow it, and don't re-plan. Rebase the step branch first if `main` has moved since the plan.
3. Implement, run the checks in `CLAUDE.md`, report to the user.
4. If the plan proves wrong (a test can't pass as planned, a file turns out different), stop, write what was found under "Execute notes" in the handoff file, commit the work so far on the step branch, and tell the user. A short Fable plan session corrects the handoff file and says which of that work stays, and a fresh execute session continues; don't improvise a new design.
5. On approval: update `STATUS.md` and `HISTORY.md` as usual, plus the model lines below.

**Other kinds of work**
- Docs only, README, small fixes and renames need no plan session.
- A milestone draft or a `PLAN.md` decision changes documents only, so the plan session writes them itself, on a branch of their own, and commits and merges them when the user approves.
- A buffer step has both sessions. The plan session does what is done by reading (complexity, rules that exist twice, Conventions, plan drift) and sorts the Not-yet-checked entries. The checks of those entries, the refactors the user approves and the document changes go into the handoff file for the execute session.

## Handoff file

Path: `docs/plans/sNN-plan.md` (e.g. `docs/plans/s45-plan.md`). The plan session commits it on the step branch, so it merges with the step and plans stay comparable later.

```markdown
# SNN plan: <name>

Planned by: Fable, effort <level>, <date>
Approved by user: <date>

## Goal
What the step delivers, in two or three sentences. Link the step in IMPLEMENTATION.md.

## Conventions touched
Frozen definitions, rules that exist twice, config keys, snapshot version, Python second definitions.

## Approach
The design, and why. What was tried for the claim it depends on most, and the result. Alternatives considered and why they were dropped.

## Changes
File by file: what is added or changed. New functions with their signature and purpose.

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
Filled in by the execute session only: where reality differed from the plan.
```

## Advisor (Fable advising Opus)

Only in execute sessions. Opus 5.5 accepts Fable as advisor; it is consulted at decision points (before an approach, on a recurring error, before calling a step done).

- On in every execute session since 2026-12-15 (the user's choice; first planned for trial week 2). S45 to S46e were built without it.
- It is on by default: `"advisorModel": "fable"` in `.claude/settings.json` (not in git, so set it again on a new machine), which applies to every session in the project. Plan sessions switch it off, or Fable would advise Fable: `CLAUDE_CODE_DISABLE_ADVISOR_TOOL=1 claude --model fable`. The same variable before `claude` switches it off for any other session. Don't rely on `/advisor off` for that: it changes the user settings, and the project's settings come before those.
- It does not replace the plan. If its advice means a different design, the plan has proved wrong: stop and write "Execute notes", as above.
- Docs only, README, small fixes and renames can run without it: `CLAUDE_CODE_DISABLE_ADVISOR_TOOL=1 claude`.
- Each call rereads the whole session uncached at Fable rates, so keep one step per execute session.
- To read what it advised: `Ctrl+O` on the `Advising` line.

Toggling `/advisor` keeps the prompt cache, unlike `/model`.

## Usage limits

- Max: Fable may use up to half of the weekly limit, and it uses the limit faster than Opus. Everything shares one weekly pool.
- Check `/usage` after each session for the first week.
- When Fable's half runs out: plan sessions wait or run on Opus `high` (note it in the model lines), and execute sessions start with `CLAUDE_CODE_DISABLE_ADVISOR_TOOL=1 claude`. Don't buy usage credits for routine planning.
- Back on Pro: Fable bills to usage credits. Return to `opusplan` and use Fable only for milestone plans, if at all.

## Recording for comparison

Add to each step's `HISTORY.md` entry:

```
Models: plan Fable/<effort>, execute Opus/<effort>, advisor <off|fable>
Review rounds before approval: <n>
Plan changes during execute: <none | what>
Fixes needed after merge (the next buffer step fills it in): <none | step and what>
```

Baseline: S29 to S44 (opusplan). Their review rounds and later fixes can be read from `HISTORY.md`.

## Trial and decision

Before the plan renews, fill in the "Fixes needed after merge" lines that are still open, then compare S45 onward with the baseline:

- Fewer review rounds, fewer plan changes during execute, fewer fixes after merge?
- Did plans need less checking by the user?
- Did the advisor (from 2026-12-15) add anything that S45 to S46e, built without it, lacked?
- Where did `/usage` end up each week?

Clearly better: stay on Max. Slightly better: back to Pro with `opusplan`, and Fable on credits for milestone plans only. Record the decision in `PLAN.md`'s decision log.
