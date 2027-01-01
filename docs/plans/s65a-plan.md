# S65a plan: deltas fill the valley behind them while the sea rises

Planned by Claude Opus 5.6, 2026-12-31, on `main` at eaf0eab.
Approved by the user: 2026-12-31, with both choices as recommended.
Time (guess): building and tests about 1 hour in the cloud, then a look and the finish on the laptop.

## Goal

While the sea rises, the small ponds that flicker along the rivers in 2D nearly go: on the default map from up to 346 drawn ponds to up to 66, and to 12 to 19 in the second half of the rise. The picture `s65a-trial/before-after.png` shows it.

**The cause is not the one S65 wrote down.** S65 took it that rivers fill their beds and the ground beside them stays behind. Raising that ground (as this step was meant to) changed nothing: 346 ponds stayed 346. What happens is this:

1. The sea rises by 12 m in a step and drowns the lower end of a valley.
2. The river's delta fills that end, up to a few metres above the new sea, as a delta's top slopes.
3. By its rule a delta covers only cells that were sea. So it stops at the new shoreline, and the river bed and low ground just behind it lie lower than its top. They are dammed, and drawn as ponds of 1.5 to 2 m, until the next step.

**What it doesn't solve: the many ponds on seed 6's filled hollow** (the user's point 4). Elsewhere on that map 365 ponds become 90 at 484 kyr; in the hollow, 118 ponds with 22 km² of water at 497 kyr become 90 with 23 km². S65's guess that half of that water has the same cause doesn't hold. This stays a known limit.

## Choices for the user

1. **The rule itself.** Recommended: a delta also covers low dry land that lies below its own surface, **only in a step in which the sea rises**. Without that condition ponds grow while the sea stands high (14 become 45 at 500 kyr), as the deltas then keep damming small rivers beside them.
2. **How smooth the delta is on that land.** Recommended: as rough as in the sea, which is today's rule for deltas and needs no exception. Smooth land leaves fewer ponds (at most 49 in place of 66), but seeds 2 and 3 then ran more straight rivers than the check allows (5.49 and 5.27 %, at most 5 asked; with `k` changed by 0.1 % 5.03 and 4.09, so part of it may be chance).

Not recommended: laying mud into every new pit wherever it is. It leaves the fewest ponds (22 at most in the moments read), but it needs a second flood in each step, moves rock from the sea to anywhere on the map, and would fill real new lakes too.

## Approach

**THE BACKFILL**, a new part of FILL (`src/sim/fan.hpp`), for the deltas in the sea only. In a step whose sea level is above that of the step's start:

- The basin of a fan is the sea, and also dry cells that are neither base level nor a lake at the step's start. They enter by the same rule as any other cell, at E, so a cell higher than the fan's surface is never covered.
- A fan is SHUT IN when no sea cell waits, no covered cell is on the foreset slope, and the next cell would need a larger R. So a full bay still ends at its flat top, and a fan never climbs the hills.
- SHAPE, ROUGHNESS, DEPOSITS, THE SHARE and the ledger stay. The rock is the river's own; only where it lies changes.

**Conventions touched:** THE FAN (`fan.hpp`, `deltas.hpp`), "Deltas are built by the rules of" (`docs/conventions.md`), and `docs/models/` where it describes deltas. Second definition: `fill_fan` and `fill_deltas` in `step_fills.py`. No config key, no file format, no world state. With a fixed or a falling sea every bit stays, so pinned hashes stay.

### What was tried

One throwaway patch (`s65a-trial/rules.patch`), in the cloud. Drawn ponds on the default map, from the same world at 480 kyr on:

| Rule | 482 | 484 | 486 | 488 | 490 | 500 kyr |
|---|---|---|---|---|---|---|
| Today | 126 | 346 | 204 | 155 | 61 | 14 |
| Banks beside a rising river are raised | 126 | 346 | 204 | 155 | 61 | 17 to 18 |
| Mud into every new pit | 22 | 15 | 6 | 3 | 5 | 1 |
| Deltas cover low land, always | 41 | 66 | 19 | 13 | 12 | 45 |
| **Only while the sea rises (recommended)** | 41 | 66 | 19 | 13 | 12 | 16 |
| The same, smooth on land | 35 | 41 | 10 | 4 | 7 | 11 |

- **Flicker:** small ponds' cells that are new in a step, added up over 482 to 490 kyr: 2026 today, 289 with the rule.
- **What is left** is mostly 0.5 to 0.6 m deep: the roughness of the deltas, just over what is drawn.
- **Other steps** (485 kyr; 484 for 2000 yr): 250 yr 164 to 45, 500 yr 206 to 19, 2000 yr 445 to 90, 5000 yr 448 to 93.
- **Other maps** (51.2 km, 84 kyr): seed 2 61 to 16, seed 3 22 to 7.
- **A fixed sea:** all 12 fields the same bit for bit after 50 kyr.
- **Time:** the deltas take 0.014 s of a step in place of 0.008 on the default map (single readings with other work beside them). At 4096² not measured.
- **M4f's check** (102.4 km, whole worlds of 500 kyr; one world each, S64a's figures in brackets):

  | Seed | Part 1, 30 to 60 | Part 2, at most 5 | Part 4, at least 15 | Sea, 80 to 120 |
  |---|---|---|---|---|
  | 1 | 33.7 (31.4) | 3.43 (3.64) | 16.4 (16.7) | 96 to 98 (95 to 98) |
  | 2 | 54.4 (53.7) | 4.86 (4.88) | 21.3 (21.1) | 101 to 103 (same) |
  | 3 | 53.4 (49.0) | 4.59 (4.53) | 16.4 (16.2) | 101 to 102 (same) |

  All pass; part 3 is 2.5 and 4.7 % on seeds 1 and 2 (2.5 and 4.1). Seed 6 misses parts 2, 3 and 4 as before.

  Straight rivers differ by up to a point between worlds that differ by a hair (S64), so none of these differences is sure. With `k` changed by 0.1 % part 2 reads 4.53 on seed 2 and 4.61 on seed 3, so both pass again. Over whole cycles it is 4.2, 5.3 and 5.3 % (4.5, 5.8 and 5.1).

## Tests

1. **A valley behind a delta,** by hand: a flat sea floor, a river bed that rises slowly from the shore, high walls. A volume whose surface P(R*, d) is worked out by hand from SHAPE. The land cells below P end on it, those above keep their ground. Broken by using the foreset slope on land and by leaving out the lake or outlet exception.
2. **Only while the sea rises:** the same ground with the sea fixed and falling gives today's result bit for bit; with it rising it doesn't. Broken by swapping the two levels.
3. **Shut in:** a full bay with low land and a hill beside it ends at the flat top that E gives. Broken by leaving out each of the three conditions.
4. **`check_step.py`** on a step of a small map with a rising sea, sinking ground, layers and floors on, and a count that requires land cells under a delta.
5. **The pits themselves:** a small valley over a rise of the sea holds no pond deeper than twice the roughness behind its delta. Seen to fail on today's rule.
6. The ledger closes in all of them.

## Done when

1. `debug`, `release` and `tsan` pass; `check_step.py` matches on the default map in a step of the rise.
2. `drawn_ponds.py` gives the recommended row of the table; `speed_compare.py bits` gives the same worlds as `main` with a fixed sea.
3. A step at 4096² on the laptop is no more than 5 % slower than before.
4. The user has watched a rise of the sea in 2D and in 3D.
5. `docs/known-limits.md` and `docs/open-questions.md` give the right cause.

## Out of scope

- The straight rivers on the dry sea floor (an accepted limit).
- The ponds on a filled hollow. Letting the fans in lakes cover low land too was tried on seed 6 and didn't help (223 ponds on the map at 497 kyr, 214 today).
- The cutoff of 0.5 m for drawn ponds.

## Execute notes

Cloud, 2026-12-31.

- **The finished rule is the trial's,** bit for bit over 481 to 500 kyr of the default map, up to the two changes that the review brought (below). With them the ponds are 42, 66, 19, 13 and 12 at 482 to 490 kyr. A fixed sea gives `main`'s bits.
- **`/code-review medium`** found two real faults, both fixed, each with a test that was seen to fail: a step whose summed time starts a rounding before the sea stands counted as one of a rising sea (steps of 1428.57 yr, say), so a rise is now more than 1e-6 m (1e-4 since the final review); and a fan that crossed a low spit took a deep edge cell behind it for dry land, so LAND queues no outlet cell.
- **Test 5 is another than planned.** The plan asked for no pond deeper than the roughness behind a delta. That doesn't hold: a fan falls away from its mouth on every side, so a bed of slope `s` keeps a pond of `H * t / (s + t)`. The test now asks for that depth, and for `H` while the sea falls. This is also what is left on the map, and stands in `docs/open-questions.md`.
- **`check_step.py`** runs on a step of the default at 84 kyr, with every process on, as `check-64`'s cells of 800 m are too wide for a delta to reach over land. The world at 110 kyr goes on from that one, which saves its time.
- **Broken on purpose,** each seen by a test: lake cells as land, edge cells as land, each of the three conditions of the fan's end, falling and rising swapped, and the two fixes.
- **M4f's check again** on the final program: all three seeds pass. Part 1 reads 32.8, 53.9 and 48.4 %, part 2 3.35, 4.84 and 4.33 %, part 4 16.5, 22.0 and 16.0 %, and part 3 2.4 and 3.8 % on seeds 1 and 2; the sea keeps 95 to 103 %.
- **Tests:** 1046, passing in `debug`, `release` and `tsan` (the one for huge pages skips itself in two of them). Not run in the cloud: `--smoke`, as no drawing code changed, and the time at 4096².

## Hand-over

**Round 1, 2026-12-31.** The `run` block takes about 10 minutes (guess), most of it for a world of 4096² cells and its times; the laptop shouldn't be in heavy use meanwhile.

```bash run
docs/plans/s65a-trial/look.sh
docs/plans/s65a-trial/measure.sh
```

```bash open
docs/plans/s65a-trial/look.sh
exec build/release/bin/landmotun
```

**What to look at,** about 10 minutes. The worlds are in `out/s65a/look/`; on the page Worlds, type that path or use Browse.

1. **`1-sea-lowest`** in 2D: play 10 steps slowly, or press `.` for one step at a time. The sea rises by 120 m. Do the small blue pixels still bother you? A few are left.
2. The same world again in 3D, low over the coast: does the new land behind the river mouths look right?
3. **`2-hollow`**, only if you like: the many ponds in the filled hollow are still there, as agreed.

**The look, 2027-01-01** (in the build of `step/speed3`, which holds S65a with the same land): "definitely less blue pixels but there are still some", which the user calls acceptable at this step; the coast "looks also alright". 

**Times at 4096² cells** on the laptop, two steps with a rising sea, medians of three (`docs/plans/s65a-results/steps.txt`): `deltas` 1.62 to 2.22 s, all stages (without `fill`, which runs beside others) 10.8 to 11.4 s, so **5.7 % slower, a little over the 5 % of "Done when" 3**; the whole run with reading and writing 18.4 to 19.1 s, 3 %. Only steps with a rising sea are slower, 10 of 100 in the default cycle.

**The `reviewer`, 2027-01-01,** found no fault in the program: the limit on time missed, as above, three comments that still said deltas touch the sea only, and old figures in the documents (straight rivers over whole cycles, ponds right after a rise), all mended and the figures measured again.

**Codex, 2027-01-01** (at `e70c17f`), five findings, all small:

1. Over very long runs (98,000 steps of 909.09 yr) summed times drift further than 1e-6 m of sea level. The least rise is now 1e-4 m.
2. A map without river mouths reserved room for fans while the sea rose. Now it doesn't.
3. to 4. Two tests could pass without a delta, or with land left out of the volume. Both sharpened.
5. The falling sea is compared with 1e-9 m of slack, not bit for bit. No test can do better, as the levels differ and the rounding with them. Done once by hand instead: seed 2 of M4f's maps from 400 to 410 kyr, all layers bit for bit as with the rule before.

Each new check was seen to fail with its rule broken.

**Merged** with the user's yes, 2027-01-01.
