# The trial of the Max plan

What is special to landmotun's use of models: the trial of the Max plan, its baselines, and the advisor. How a step runs, who does what, the plan file and the record of each step are in `CLAUDE.md`, `.claude/skills/` and `development-workflow.md` (until 2026-12-25 they were here).

## Advisor

Off in every session since 2026-12-19 (the user's choice). Fable advised Opus while it built from 2026-12-15 until then; S45 to S46e were built without it. To turn it on again, put `"advisorModel": "fable"` back in `.claude/settings.json` (in git since 2026-12-25).

## Usage limits

- Max: Fable may use up to half of the weekly limit, and it uses the limit faster than Opus. Claude models share one weekly pool. Codex usage counts against the ChatGPT plan and leaves Claude's limit untouched.
- Check `/usage` after each session for the first week.
- When Fable's half runs out: open-ended planning waits or runs on Opus (note it in the model lines). Don't buy usage credits for it.
- Back on Pro: Fable bills to usage credits. Return to `opusplan` and use Fable only for milestone plans, if at all.

## Baselines

Both are in `HISTORY.md`: S29 to S44 (opusplan), and S45 to S47c (planned on Fable, built on Opus in a second session). Since S52 one Opus session plans a step and has subagents build and review it. S57 was done under the rules of 2026-12-24, by which Codex writes everything people read; it reached its usage limit twice, so Claude wrote the plan and the records.

## Trial and decision

The trial of the Max plan: one month, starting December 2026 at S45. Before the plan renews, fill in the "Fixes needed after merge" lines that are still open, then compare S45 to S47c, and the steps built with `executor` and `reviewer` since, with S29 to S44:

- Fewer review rounds, fewer plan changes while building, fewer fixes after merge?
- Did plans need less checking by the user?
- Does the `executor` stop when it should, and does the `reviewer` find what `/code-review` does not?
- Does Codex catch real bugs both other reviews miss? Do its texts need few corrections? Drop its review if it adds nothing over several steps.
- Did the advisor (on from 2026-12-15 to 2026-12-19) add anything that S45 to S46e, built without it, lacked?
- Where did `/usage` end up each week?

Clearly better: stay on Max. Slightly better: back to Pro with `opusplan`, and Fable on credits for milestone plans only. Record the decision in `PLAN.md`'s decision log.
