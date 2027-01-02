# Speed step 3b: fewer passes in the rivers' erosion

Approved by the user on 2027-01-01 as part 3b of `speed3-plan.md`, which has the goal, the trial, the tests and the targets. Here are the execute notes and the hand-over. Built by Claude Opus 5.6 on `step/speed3b`, on top of `main` at acbac98 (3a).

## Execute notes

- **Built:** THE SWING in PASSES (`sim/erosion.hpp`) and, as its second definition, in `step_erosion.py`. Where a cell's load changes back from one pass to the next, the next pass starts from where the swing would settle, which always lies between the last two loads. `deposition_tolerance` is 1e-5, 1e-4 before. The rule holds for every step with deposition, not only for those with gravel, as in the trial: one rule is simpler, and it mends steps that were refused.
- **Times in the cloud** (4 cores, medians, erosion in ms a step, 3a then 3b): 4096² from 60 kyr 1724 and 1418, in an earlier round 1654 and 1291, with 11.5 and 6.5 passes a step. That is 0.31 to 0.36 s less, where the target is 0.15. Smaller maps gain nothing and lose nothing beyond the scatter: 280 and 278 at 2048², 72 and 72 at 1024², 20 and 21 at 512². Peak memory at 4096² 3845 and 3905 MiB.
- **Times on the laptop** (2027-01-01, 4096², medians of three turns, 3a then 3b, on mains, the clock held at 2.35 of 4.7 GHz for both, nothing else running): a step from 60 kyr 3858 and 3533 ms, from 160 kyr 4204 and 3806. So 0.33 and 0.40 s less, 8 and 9 %, and the target of 0.15 is met. All of it is in the erosion, 1376 and 1084, 1410 and 1054. Peak memory 3995 and 4008 MiB, 3955 and 3945.
- **One step is nearer to the exact one** (`speed3b-trial/err.py`; the exact one is solved to 1e-10, and the old way to 1e-9 agrees with it to 0.0001 mm): the largest error falls from 1.5 to 0.02 mm at 4096² and from 6.3 to 0.05 mm at 2048², the rms from 0.0009 to 0.00002 mm and from 0.0045 to 0.00006.
- **The land over 300 kyr** (`speed3b-trial/study.sh`, `land.py`; eight seeds at 512²), as the difference to today's: rms 6.7 to 14.0 m with 3b and 6.8 to 13.9 m with today's way solved to 1e-6. So both move the rivers equally far. Of ten numbers a map (heights, slopes, sediment, floors, land) none leans to one side: the mean difference is at most 1.3 standard errors, and 1.4 for the exact runs.
- **The plan's land test is not met to the letter.** It asks that no number lies further from today's than in the exact runs. The scatter is about the same, but the largest of eight is somewhat larger in eight of ten numbers, for example the mean height 3.0 m against 2.5 and the mean sediment 1.1 m against 1.0. One largest value of eight says little; the user gets both figures.
- **Fewer refusals** (`speed3b-trial/refuse.py`, 1400 random extreme settings on `check-64`): 79 refused, 228 before. Four of the 79 ran before; their sediment is 100 to 1000 times harder than the rock. With layers of 0.5 m, sediment five times harder than the rock and steps of 20 000 yr (`harder.py`) 43 of 144 are refused, 57 before. Three tests needed a harder setting to be refused.
- **No proven bound on a negative flux any more:** the load a pass took need not be the flux of any heights. The sum at the end still takes the flux itself, so the ledger closes as before.
- **New tests**, each seen to fail with the rule broken: a channel by hand, where the third pass is exact; the heights of a real map against the equation with their own flux, at g = 1, 4 and 10; `check_step.py` at g = 10, with loads that swing by more than the limit. Six faults were planted, such as the swing left out of steps with gravel, or the flux kept in the place of what was taken.

- **What stays the same:** without deposition every bit does (`speed_compare.py bits`, cases "rules-off" and "route"); "refused-passes" is refused by both programs at its new setting. `check_valleys.py` passes, as do all pinned numbers of `ctest`. The older studies, whose numbers are in `docs/studies/`, were not run again.
- **The `reviewer`** found no fault in the program. It asked for a test that holds the tolerance's value, which is added, and for older figures in the documents to be renewed or dated, which is done.
- **Codex** (377794f) found no fault in the program either: two statements in `erosion.hpp` that weren't exact, and four tests or checks that could have passed for the wrong reason (a margin that was wider than written, a flux taken from the program, refusals of any kind, a count that included the limit itself). All mended; no program code changed after its review.

## Hand-over

**Round 1.** The `run` block takes about 5 minutes (guess): steps at 4096² with 3a's program and with 3b's in turn. The laptop should be on mains and not in heavy use meanwhile. "Land: DIFFERS" is right here.

```bash run
OLD=out/speed3/laptop-4096/lmcli OUT=out/speed3b/laptop-4096 docs/plans/speed3-trial/measure.sh
```

```bash open
exec build/release/bin/landmotun
```

**To decide: is the land as good as before?** The plan's test for it is missed to the letter (see above), so this is the user's choice and not settled by the numbers.

**What to look at:** two maps after 300 kyr, today's and the new ones, in the picture that came with the message. Rivers lie a little elsewhere; does the land look as good? In the app, play a large world for some steps.
