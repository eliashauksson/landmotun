**Approved by the user 2027-01-01,** with both of their points (3b is built after 3a).

# Speed step 3 plan: faster steps, fewer passes, then the app's waits and drawing in 3D

Planned by Claude Opus 5.6, 2027-01-01, on `main` at eaf0eab. The user, 2027-01-01: "I want to make it faster", and "Computing steps as prio, but we look at everything." After the analysis below they chose: "Ok lets plan 1. And 2.", the routing with the same land (now in 3a) and fewer passes in the erosion (3b).
Time (guess): 3a about 2 hours in the cloud, 3b about 2 with its study, 3c about 1; 3d can't be guessed before its measurement. Each then needs the laptop for timings, a look and the finish.

## Goal

Steps in about half the time, and a window that doesn't stand still. Only 3b changes the land.

| Part | What the user will see | Target |
|---|---|---|
| **3a, steps, same land** | Playing and long runs go about twice as fast | A 4096² step takes at most half of `main`'s time, on the laptop, both in turn |
| **3b, fewer passes** | Large maps a little faster again; every world made anew comes out a bit different | At least 0.15 s less a step at 4096² on top of 3a, and one step at least as exact as today |
| **3c, waits** | No freeze when a new picture comes; worlds open and save faster | No frame over 50 ms for a new picture at 4096² (470 to 620 ms in S65); opening and saving in at most half the time |
| **3d, drawing** | Smoother flying and looking around on large worlds | Set with the user after the first measurement |

Each part is built, reviewed and merged on its own.

## Choices for the user

1. **In 3a the land keeps every bit; the last digits of the rock ledger may change once.** Recommended. Adding up the ledger in blocks lets all cores share loops that one core does today. In the trial only "residual" and its share of the limit changed in the report (0.5 and 1.1 % of the limit in one case, 0.09 and 2.8 % in another). Sums that move land, such as the mud of the marshes, keep their order. Otherwise those loops stay on one core; the cost of that wasn't measured.
2. **3b corrects the passes instead of stopping them earlier.** Recommended; the reasons are under "Fewer passes". It comes after 3a is merged, so that "every bit the same" can still check all of 3a.
3. **When:** after S65a is merged and before S47a. Recommended. S65a changes `deltas`, `fan` and `evolution`, which 3a touches too; S47a and the rock milestone need many trial runs, which then take half the time.

## What the trial showed

Everything below ran in the cloud (4 cores, no graphics card) on the default map, seed 1 unless said. The trial's code is `speed3-trial/trial.patch`; it is rough and not for merging. **All six fields of the world were the same as `main`'s, bit for bit:** three worlds of 300 kyr at 512² (seeds 1 to 3, three sea-level cycles), two steps from 60 kyr at 4096² and one from 160 kyr at 2048². That last step gave the same routing surface in 25 of 25 runs.

**The cause:** in 71 % of a 2048² run's time (opening and saving included, the faster erosion already in) only one core is busy. Speed step 2 and S64 threaded the largest loops; what was small then is now most of the step.

| 4096² from 60 kyr, ms a step | `main` | share | trial |
|---|---|---|---|
| rivers' erosion | 3696 | 48 % | 1784 |
| fill, routing, order (`main`: the fill, 898, beside the others) | 1537 | 20 % | 943 |
| setup | 673 | 9 % | 537 |
| diffusion, landslides | 575 | 7 % | 309 |
| floors | 405 | 5 % | 208 |
| deltas, lakes | 375 | 5 % | 322 |
| drainage, handover, layers, uplift | 496 | 6 % | 206 |
| **step** | **7757** | | **4310** |

Medians of two runs of two steps, the builds in turn. An earlier state of the trial: one core alone is busy 31 % of the time and half of it in `main`; 2048² took 894 ms against 1459; peak memory 3663 MiB became 3847, 5 % more.

- **Routing (the user's point 1):** the trial's first routing filled the largest pool eight times over. Now every pool is flooded once, with the cells that it might lift: 257 ms instead of 888. An earlier try of this let two pools that touch write into each other's cells, and about one run in six gave a slightly different land. Now pools that touch are one pool, and each writes only its own cells.
- **Opening and saving** a 4096² world together: 6.2 and 6.9 s became 1.8 and 2.0. Some 70 % of it was the checksum, which goes a byte at a time. `lmio.py` reads the new files and finds their checksums right.
- **A new 4096² map** with its water: 5.1 to 5.4 s became 3.8 to 3.9, from the flooding alone.
- **No use:** compiling for the laptop's processor (no gain); letting all cores clear fresh memory (no gain, 14 % more memory).

## Where more time could be cut

"Measured" is from the trial, 4096² unless said, in seconds of a step of 4.3 s.

| What | Saves | Land | Cost |
|---|---|---|---|
| Keep working memory between steps | 0.3 measured | the same | 3 % more peak memory, but held all the time (2048²: 28 % more, 0.04 s) |
| Setup, the search for the sea, lake groups, other small loops on all cores | 0.3 estimated | the same | a few hours, part of 3a |
| The fans of deltas and lakes side by side | 0.1 to 0.2 estimated | the same if fans that touch keep their order | harder to prove right; they are on one core now |
| All one-core work shared perfectly | 1.0 calculated, a bound | the same | not reachable |
| Passes stop at 1e-3 instead of 1e-4 | 0.27 measured | changes | ten times less exact; see below |
| The passes corrected (3b) | 0.2 measured; about nothing at 2048² and below | changes | a new rule in a frozen definition; see below |
| 32-bit numbers for what the passes read | 0.1 measured, within the scatter | changes | not worth it |
| 32-bit heights | not tried | changes | near 1000 m they are 0.06 mm apart, and routing adds 0.001 mm a cell, so routing and ledger need new rules |
| The simulation on the graphics card | at most 2.9 calculated, if erosion, flooding, drainage and diffusion took no time | changes | the laptop's Iris Xe has no 64-bit numbers in hardware; a second version of most of the simulation, and it draws the window too; weeks, and G1 decides it |
| Steps of 2000 yr | 47 % a year measured (2048²) | changes most | none to build: it is a setting today |

**What "changes" means.** Any change in the last digits soon sends some rivers and deltas another way, and steps of 2000 yr do more than that: after ten steps at 2048² heights differ by 4.3 m (rms), against about 1 m for the others.

## Fewer passes (3b)

Each pass works out the rivers' load from the heights of the pass before. On large maps the load swings around its final value, and a pass leaves up to 0.63 of the change. The correction compares a cell's last two changes of load, and if they swing, starts the next pass from where the swing will settle.

| 4096², ten steps from 60 kyr | passes a step | erosion, s a step | error of one step, largest and rms |
|---|---|---|---|
| today, 1e-4 | 10.4 (at most 15) | 1.57 to 1.64 | 2.4 mm, 0.002 mm |
| stop earlier, 1e-3 | 6.9 | 1.33 | 24 mm, 0.018 mm |
| corrected, 1e-4 | 6.0 | 1.26 | 15 mm, 0.005 mm |
| **corrected, 1e-5** | 7.1 | 1.36 to 1.41 | 0.2 mm, 0.0001 mm |

The error is the distance to the same step solved to 1e-9, 1e-10 for the corrected one; both agree to 0.00004 mm. In a step at 2048² from 160 kyr today's largest error is 5.5 mm, 1e-3 gives 95, corrected 1e-4 gives 62 and corrected 1e-5 gives 0.2. So the correction with 1e-5 is proposed: in both steps more exact than today, and at 4096² in two thirds of the passes. Stopping earlier saves only slightly more (0.27 s) and is ten times less exact; the user turned it down in S29.

**What changes in the land.** Three maps of 300 kyr at 512² (seeds 1 to 3), against today's:

| rms difference on land, m | seed 1 | seed 2 | seed 3 |
|---|---|---|---|
| today's way, solved more exactly (1e-6) | 12.0 | 13.8 | 7.5 |
| stop earlier, 1e-3 | 11.9 | 10.9 | 8.7 |
| corrected, 1e-5 | 11.7 | 11.1 | 7.9 |

A third to a half of the land cells differ by over 1 m, 277 m at most: rivers, and so valleys, lie elsewhere. Solving today's way more exactly moves the land just as much, so this is how far such a run is settled at all, not damage by the correction. The maps' own numbers stay close: mean height within 1.1 %, median slope within 1.5 %, highest top within 2 cm, share of valley floors within 0.1 points. Mean sediment varies most, by up to 13 %, and by up to 9 % in the more exact runs. Three maps can't show a small lean to one side; the study below is for that.

**The gain is small:** 0.2 s of a 4.3 s step, 5 %. At 2048² over 100 kyr the passes go from 6.9 to 6.2 and the erosion takes 2 % less.

## Approach

**3a**
1. **Rivers' erosion** (`sim/erosion.cpp`): what the passes read is packed once a step in the rivers' order, and a task makes its pass and the next flux while the cells are in the cache.
2. **Fill in tiles** (Barnes 2016): each tile is flooded alone, a small graph joins them. A filled height is always a copy of a ground height, so the tiles can't change it.
3. **Routing surface from the filled one:** only cells without a lower filled neighbour need a queue (7 to 11 % of the dry cells). Cells within 1 cm of needing it join the pool they touch, so that no two pools share a cell; a check at the end widens the 1 cm if a cell was missed. It has exactly one solution (`sim/flow.hpp`), so how it is found doesn't matter.
4. **Donors and stack** on all cores.
5. **The one-core loops** in setup, floors, diffusion, landslides, layers, uplift, drainage and lakes; fields are first written by the tasks that use them.

**3b.** The correction goes into PASSES (`sim/erosion.hpp`) and, as its second definition, into `step_erosion.py`. Then the study: today, corrected and 1e-6 on eight seeds.

**3c**
1. The freeze: the arrays for the graphics card are made on the simulation's thread and sent in strips over several frames, and the old picture stays until the new one is complete. The uplift map isn't sent again if it hasn't changed. Not tried: it needs the laptop.
2. The faster checksum, for opening and saving. The file format stays.
3. What is left of a new map: 2.7 of its 3.8 s are the terrain itself.

**3d** starts on the laptop with `--frame-times`. Known: 14 to 22 ms a frame for a still scenic view at 4096², with the aim at 16.7, and 9 to 31 ms in flight (S65). Candidates are in `docs/open-questions.md` (S46e, S47). Then a short plan of its own.

**Conventions that change:** the wording of FLOODS (`sim/neighbours.hpp`) and of parallel code (sums in blocks of cells, never of threads). 3b changes a frozen definition, PASSES, and the pinned results that follow from it. No config key, file format or picture changes, and old worlds open and run on.

## Tests

- **Same bits (3a, 3c):** `speed_compare.py bits` against `main` on its cases (slope exponents, no deposition, closed edges, refusals), plus seeds 2, 3 and 6 and a whole sea-level cycle at 1024². It learns to let the ledger's residual differ, and nothing else.
- **Fill and routing:** against the plain-queue floods already in the tests, on terraces, pits that cross several tiles, plateaus, one outlet, single rows and maps smaller than a tile; `check_routing.py` and `check_step.py` unchanged.
- **Threads:** 1, 2, 3 and 8 threads give the same world; the `tsan` preset; a map with pools that touch at one cell, stepped 50 times from the same start.
- **Passes (3b):** `check_step.py` with the new rule; the corrected step against one solved to 1e-9, at most today's error; slope exponents other than 1, g above 1, lakes, closed edges and no deposition still settle, in no more than today's cap.
- **Land (3b):** over eight seeds, the corrected maps' mean height, slopes, sediment and valley floors lie from today's no further than the 1e-6 maps do. `check_valleys.py` and the studies that pin numbers run again.
- **Ledger:** block sums against exact sums in Python, and the balance as today.
- **Checksum:** the published values, and every length around a block's end against the byte-wise rule.
- **Freeze:** the picture after the strips is the one sent whole, and the slowest frame in `--frame-times`.

## Done when

- `speed_compare.py bits` finds no other difference in 3a and 3c, and all tests pass in `debug`, `release` and `tsan`.
- On the laptop, on mains, with no app open for the user: three turns of `main` and the new build at 4096² from 60 and 160 kyr meet the targets above, or the summary says by how much they are missed and why. Speed step 2 missed its own target, and the laptop's memory is slower than the cloud's, and the trial itself stopped at 56 %, so half is not certain.
- 3b is merged only if it meets its target and the land test; otherwise it is dropped, with the numbers kept in `HISTORY.md`.
- Peak memory is at most 10 % above `main`'s.

## Out of scope

Any other change to what a step does or to the picture: 32-bit numbers, the graphics card for the simulation, longer steps.

## Execute notes

- 3a is built on top of `step/s65a-river-banks`, which waits for the user's look, so the wait costs nothing. The merge order stays as approved: S65a first. If S65a changes, its branch is merged in again.
- **Built, 3a, 2027-01-01.** The trial was written again in clean form: `sim/floods.*` (the fill in tiles, the routing in pools), `sim/cell_loops.hpp` (loops, block sums and lists over cells on all threads), the packed passes and `up_and_down` in the rivers' erosion, donors and stack on all threads, and the other loops over cells.
- **Same land:** against S65a's program all fields agree bit for bit in the 18 cases of `speed_compare.py bits`, in 160 kyr at 512² (seeds 1, 2, 3 and 6), 130 kyr at 1024², five steps at 2048² from 160 kyr, two at 4096² from 60 kyr and two on a new 4096² map. The same step at 2048² gave one result in 12 of 12 runs. With `--other-sums`, a new option, the script lets the ledgers' residuals and the last digits of what is printed differ, and nothing else.
- **Times in the cloud** (4 cores, medians, ms a step): 4096² from 60 kyr 7459 became 4218 (57 %), 2048² from 160 kyr 1447 became 881 (61 %). Peak memory at 4096² 3664 MiB became 3852, 5 % more. So half is missed here, as the trial said it might be.
- **Found while building:** block sums that drop their blocks' corrections would have broken the ledger's limit, so a sum now takes another sum's correction along (`core/ledger.hpp`). The trial's loops asked for memory after a step had begun to change the world; the clean ones get their room before.
- **Tried and left out:** letting all threads touch the landslides' working memory first moved 130 ms from "setup" to "landslides" and saved 40 ms of 4230, within the scatter.
- **Left on one core:** the fans of deltas and lakes, the lake groups, clearing fresh memory. Together about 0.6 s of the 4.2 s step, by a profile.
- **New tests**, each seen to fail with its rule broken: tiles of 1, 2, 7 and 64 cells and three widths of pool against the plain-queue floods; pools beside the same ground, 100 runs on 8 threads (about 80 of them wrong with the trial's first rule); walks up and down in one go; block sums, maxima and lists; large fields; the room for the creep's edge; `--other-sums`.
- **Times on the laptop, round 1** (`speed3-results/times.txt`, 4096², medians of three turns): a step from 60 kyr 6508 ms became 4168, from 160 kyr 7354 became 4678, so 64 % in both, and the target of half is missed. The land is the same bit for bit, peak memory 7 % more. One run of each program from 160 kyr (13.8 and 11.3 s) was disturbed, most likely by another project's programs; the other two turns agree with the median. Erosion is 64 to 68 % of before and 1.5 to 1.6 s of the step; lakes and deltas, still on one core, hardly gained.
- **The user's look, round 1, 2027-01-01:** "not sure if its faster. It plays ~160years a second"; fewer blue pixels, some left; the coast looks all right. 160 years a second is about 6.2 s a step where the program alone took 4.7. The app finds the water a second time for each picture, as a moving sea stands at another level in the next step. In the cloud, with the app's worker and no window (`speed3-trial/play.cpp`, 4096² from 60 kyr), a step with its picture took 9.6 to 11.1 s before and 5.4 to 6.0 now, 1.1 of it the picture's water. By that the laptop's app played at about 100 years a second before 3a (calculated, not measured).
- **The laptop's clock was held at 2.35 of 4.7 GHz** by its TUXEDO profile "Cool and breezy" while the user looked, and very likely in the measurement too. Old and new ran alike, so the shares hold, but the seconds are those of a slowed laptop.
- **Reviews, 2027-01-01.** The `reviewer` (from the plan and the diff) found nothing that changes the land; its four findings are mended: an allocation in every parallel loop, a storage sum that rounded, a missing test, old texts. Codex (`32330b8` against S65a's `615f2e4`) had eight, two of them the same. Mended: a read past a sediment grid of another size, cells of a plateau listed about three times each, an endless retry with `near` at 0, the creep's edge of an empty fill, and `--other-sums`, which also let a ledger's verdict differ. Written down only (`src/sim/floods.hpp`): where heights of 0.0 and -0.0 meet, the tiles decide which zero a cell gets.
- **One of these fixes was wrong at first:** a cell that keeps its ground could be lifted by one of exactly its height. The test against the plain queue and `check_step.py` caught it. The mended program was compared with the merged S65a's again: the same bit for bit in the 18 cases, two steps at 4096² from 60 kyr, five at 2048² from 160 kyr, 130 kyr at 512² (seeds 2 and 6), and one result in 12 of 12 runs of a step at 2048². In the cloud it is no slower than the one timed on the laptop.

## Hand-over

**Round 1, 3a, 2027-01-01.** The `run` block takes about 5 minutes (guess): the times of 24 steps at 4096² with the old and the new program in turn. The laptop should be on mains and not in heavy use meanwhile.

```bash run
docs/plans/speed3-trial/measure.sh
for world in 1-sea-lowest 2-hollow; do   # S65a's worlds open and step in this build too
    build/release/bin/lmcli run "out/s65a/look/$world.toml" --from "out/s65a/look/$world.lmsnap" --years 1000 --save out/speed3/part.lmsnap
done
rm -f out/speed3/part.lmsnap   # made by this block
```

```bash open
exec build/release/bin/landmotun
```

**What to look at,** a few minutes. The picture should be the same as before; only the time between steps is shorter.

1. On the page Worlds, open `out/s65/laptop-4096/k160.lmsnap` and play ten steps in 2D. Does it go faster, and does anything look odd?
2. S65a's look, which this build holds too: `out/s65a/look/1-sea-lowest.lmsnap`, ten steps in 2D. Do the small blue pixels still bother you while the sea rises?
3. The same world in 3D, low over the coast: does the new land behind the river mouths look right?

**Still open, for "finish speed3" (3a):** the records and the merge, which wait for the user's yes.
