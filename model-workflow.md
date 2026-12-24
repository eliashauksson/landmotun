# Model workflow

Which model and subagent does what while landmotun is on the Max plan. It adds to `CLAUDE.md` and `IMPLEMENTATION.md` ("How every session runs") and does not replace them. Their checks, review levels and approval steps still hold. The owner keeps the general workflow outside this project. The outdated copy in `docs/development-workflow.md` was removed.

Changed 2026-12-21 (the user's choice): Claude runs on Opus 5.6, and one session plans a step and has subagents build and review it. From S45 to S47c Fable planned each step in a session of its own and Opus built it in another.

On 2026-12-24 the owner chose OpenAI's Codex to write the project's texts and join every step as a third reviewer. A model from another company may spot bugs that Opus misses when it plans, builds and reviews its own work.

## Roles

| Work | Who | Model | Effort |
|---|---|---|---|
| Planning, decisions with the user, checks 1 to 8 of `CLAUDE.md`, small fixes, deciding what records and documents say and checking them | Main session | Opus 5.6 | the saved level |
| Building an approved plan, with its tests | `executor` | Opus 5.6 | `medium`, set in its file |
| Reviewing the change against the plan | `reviewer` | Opus 5.6 | `high`, set in its file |
| Writing texts | Codex via `tools/codex-write.sh` | Codex default | `medium`, set in the script |
| Second review against the plan | Codex via `tools/codex-review.sh` | Codex default | `high`, set in the script |
| Vague, open-ended planning (e.g. rivers on plains do not merge); a second opinion on a major architecture decision | A session of its own | Fable, if the user agrees | the saved level |

- The two subagents are in `~/.claude/agents/` (`executor.md`, `reviewer.md`; not in git). Don't pass a model or effort when starting them.
- Claude suggests Fable only for the last row, says why, and the user decides.
- Never `max` effort: it overthinks and burns the limit.
- Effort is saved per model: `/model opus`, then `/effort <level>`. Use `s` in the `/effort` slider for a one-session change without changing the saved level.
- One model per session. Don't switch with `/model` in the middle of one: the next reply rereads the whole history without the cache. A plan made on Fable goes to a fresh Opus session through the plan file.

## What the subagents get

**`executor`:** the path of the approved plan and the name of the branch. It has not seen the conversation and can't ask the user anything, so whatever was agreed and matters is in the plan. It leaves documents to Codex and uses simple interface text until the final wording is ready. While it works, the main session doesn't edit the same files, and the stop hook waits. Its "done" is not taken on trust: the checks run the tests again.

**`reviewer`:** the paths of the plan and of the full diff, new files included, and nothing else: not the conversation, and not what Claude thinks of the change. Prepare its diff with the commands below.

```bash
mkdir -p out/sNN
git add -N .     # new files count too; check git status for strays first
git diff --merge-base main -- . ':(exclude)docs/plans' > out/sNN/step.diff
```

Run `/simplify` if required, then finish the documents and pictures. Start all three reviews together. Run `tools/codex-review.sh sNN docs/plans/sNN-plan.md` in the background alongside the `reviewer`. The script makes its own diff so Codex gets the same plan and diff. `/code-review` looks for bugs without knowing the plan. Wait for all three before editing.

## Writing with Codex

Codex writes everything people read, including the README, research documents and studies. Claude writes code comments, model prompts and rules (`CLAUDE.md`, `tools/codex-writer.md`), terminal replies and isolated changes to a figure, date or version.

1. Claude drafts the plan in `docs/plans/`. Have Codex rewrite it and check that every point survived before showing it to the owner.
2. While the code is still open for edits, put Codex's wording into the app and `lmcli`.
3. Once the code is final, have Codex write the documents before the reviews.
4. After the owner approves the step, give Codex the facts for `STATUS.md`, `HISTORY.md` and the commit message in one run.

Put the task in `out/<step>/codex/<name>.md`. Give the plan path if any. Name each file, its reader and its limit on added words. Supply what the code can't show. Include decisions, times, open points and results with units and settings. Copy in every figure needed from `out/`. The task goes to OpenAI. Omit people's names, private data, server addresses and logins.

For documents, name the files to bring back. For app or `lmcli` text, omit them and use only the answer.

```bash
tools/codex-write.sh s57 out/s57/codex/readme.md README.md docs/models/sediment.md
tools/codex-write.sh s57 out/s57/codex/texts.md
```

Only documents named on the command line come back. The script refuses `.claude/`, `src/`, `third_party/`, `CLAUDE.md` and `tools/codex-writer.md`. Beside the task are `<name>.answer.md`, `<name>.log` and `<name>.patch`. Read the patch as well as the answer. It includes everything Codex changed, even edits left behind. Never apply it whole.

Claude checks every added statement against the code or task and checks each word limit. Restore deleted facts unless obsolete or stated elsewhere. Undo unrelated edits. Correct facts with the smallest possible change and leave the style alone. For larger problems, list them and rerun once at most.

### What Codex can see

Codex gets the diff and a copy of files git tracks or would track. It can't see `out/`, `pictures/`, `.claude/` or the rest of the home folder. Network access goes only to OpenAI. Both scripts test this fence before each run and stop if it leaks. See `tools/codex-fence.sh`. After script changes, run `tools/codex-review-test.sh` and `tools/codex-write-test.sh` (about 20 seconds per script on average, no login needed).

### Without Codex

Run `codex login status` once at the start of each step, small fix or document. If it fails or a script stops later (expired login, exhausted quota or the 10-minute timeout), Claude writes the texts and keeps the step's `reviewer` and `/code-review`. Explain why in the summary and `HISTORY.md`. Never bypass the fence, install Codex or log in for the owner.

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
In the order they are built, each small enough to test on its own. File by file: what is added or changed. New functions with their signature and purpose. Name the documents and pictures that change.

## Numerics
Units, conservation, stability, what must stay bit-identical, what the Python check must reach.

## Tests
For each new test, say what it proves and how to break the rule on purpose to see it fail. Which existing tests must not change.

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

- Max: Fable may use up to half of the weekly limit, and it uses the limit faster than Opus. Claude models share one weekly pool. Codex usage counts against the ChatGPT plan and leaves Claude's limit untouched.
- Check `/usage` after each session for the first week.
- When Fable's half runs out: open-ended planning waits or runs on Opus (note it in the model lines). Don't buy usage credits for it.
- Back on Pro: Fable bills to usage credits. Return to `opusplan` and use Fable only for milestone plans, if at all.

## Recording for comparison

Add to each step's `HISTORY.md` entry:

```
Models: plan <model>/<effort>, executor <model>/<effort>, reviewer <model>/<effort>
Written: <who wrote the texts>, <n> statements corrected by Claude
Reviews: reviewer <found>/<held up>, /code-review <found>/<held up>, Codex <found>/<held up>, <n> found only by Codex, or <why Codex didn't run>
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
- Does Codex catch real bugs both other reviews miss? Do its texts need few corrections? Drop its review if it adds nothing over several steps.
- Did the advisor (on from 2026-12-15 to 2026-12-19) add anything that S45 to S46e, built without it, lacked?
- Where did `/usage` end up each week?

Clearly better: stay on Max. Slightly better: back to Pro with `opusplan`, and Fable on credits for milestone plans only. Record the decision in `PLAN.md`'s decision log.
