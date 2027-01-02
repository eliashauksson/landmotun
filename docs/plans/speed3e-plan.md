# Speed step 3e plan: fans and lakes on all cores, and memory that is kept

**Approved by the user 2027-01-02:** "Approve, and keep memory". Planned by Claude Opus 5.6, 2027-01-02, on `main` at 1598077. The user, 2027-01-02, asked "Why dont we already spread all work over all cores?" and then "Yes plan that". It is to be built after 3c and before 3d.
Time (guess): about 2 hours in the cloud, then the laptop for timings and the finish.

## Goal

Steps about an eighth faster on large maps, with the same land bit for bit. In the cloud a 4096² step goes from 3.3 to 2.9 s. On the laptop that would be from 3.5 and 3.8 to about 3.1 and 3.3 s (guess, the same share). One second a step stays out of reach.

## Choice for the user

**May a run hold about 15 % more memory on large maps?** Recommended: yes. At 4096² the peak of `lmcli` was 4.5 GiB instead of 3.9, for 0.2 s less a step. In the app the memory is given back when the run pauses. Without it, only the first half of the gain is left. Maps of 1024² and below gain nothing from it and hold next to nothing more.

## What the profile shows

Cloud, 4 cores, default map, `main` with 3b (3c changes no step). For 1.1 s of a 3.3 s step at 4096² only one core is busy, a third of the time. That is more than the 0.6 s guessed before. The largest parts, in ms a step:

| One core alone | ms | What can be done |
|---|---|---|
| The system clearing new memory | 280 | keep the memory (part 2) |
| Fans of lakes and deltas | 210 | side by side (part 1) |
| Lake groups, levels of lakes, marshes | 140 | on all cores (part 1) |
| Fourteen small loops, 10 to 40 each | 440 | the easy ones (part 3) |
| Others, each below 10 | 60 | left alone |

Fans are many and small: about 29 000 in lakes and 60 000 in the sea a step, the largest 0.6 ms. In the sea 70 % of them touch an earlier one, but the longest chain of fans that have to wait for each other takes less than 1 ms.

## The parts

1. **Fans and lakes on all cores, same land.**
   - Each lake has its own cells, so the fans of different lakes are built side by side.
   - In the sea a fan stands on what larger ones left, so their order has to stay. The next 1024 fans are grown side by side on the ground as it is, then laid down one by one in today's order. A fan that read a cell which an earlier one of the 1024 has just raised is grown again first. That is one in twenty, and a tenth of the work.
   - The exits and rooms of lakes, their levels and the marshes' needs are worked out on all cores. Sums that move land keep their order and stay on one.
   - No step may run out of memory once it has begun to change the world. So the fans grown side by side get fixed room before the step, and a fan that needs more is grown alone in today's room. The trial doesn't do this yet.
2. **Memory kept between steps.** Today each step asks the system for its arrays and gives them back, and the system clears them each time. The programs will tell the allocator to keep what a step frees, and the app gives it back on Pause. The land can't depend on it.
3. **The small loops,** only those that are plain walks over the cells, such as adding rock and sediment to heights. Expected: 0.05 to 0.1 s (guess, not tried).

## What the trial showed

`speed3e-trial/trial.patch` holds parts 1 and, as a setting of the system's allocator, 2. It is rough and not for merging. Milliseconds a step, all stages without the fill, which runs beside others; peak memory in MiB:

| | today | fans and lakes | memory kept | both |
|---|---|---|---|---|
| 4096² from 60 kyr | 3340 | 3190 | 3090 to 3160 | 2905 |
| 2048² from 160 kyr | 764 | 688 | 678 | 654 |
| 1024² | 161 | 159 | 160 | 155 |
| peak at 4096² | 3960 | 4045 | 4490 to 4590 | 4610 |
| peak at 2048² | 948 | 1048 | 1160 | 1201 |

Today and memory kept at 4096² ran twice, which the figures show; the others are the second of two runs. All six fields of the world were the same bit for bit after two steps at 4096² and, three times over, after four at 2048². With the trial one core is alone for 25 % of the time, before 33 %.

## Tests

- The land: `speed_compare.py bits`, all 18 cases, and the 2048² and 4096² worlds from 60 and 160 kyr, each repeated, as an order that isn't kept shows only now and then.
- New in `ctest`: fans that touch, overlap and don't meet, in one batch and over its end, against the same fans built one by one; a fan that needs more than its room; lakes whose groups share a shore; the thread test with many fans. Each is seen to fail with its rule broken, for example without growing a fan again.
- The second definitions, `check_step.py` with lakes and a rising sea, and `tsan`.
- Memory: a run that is paused holds no more than before (measured in the app).

## Targets, on the laptop, both programs in turn

- A 4096² step from 60 and from 160 kyr takes at least 10 % less time.
- Peak memory at most 20 % more at 4096² for `lmcli`, and no more than today in a paused app.
- No map size gets slower.

## Left out

- Shared perfectly, all the one-core work would give 0.8 s, but that can't be reached. Most of the small loops follow a chain, such as water down a river.
- Faster passes in the erosion, 1.3 s and the largest stage: it already runs on all cores.

## Execute notes

Built by Claude Opus 5.6 on `step/speed3e`, on top of `main` at 1598077 (3b).

- **The fans in the sea** go as planned: 1024 at a time are grown by 16 lanes, each with room for 8192 queued cells, then laid down in today's order (SIDE BY SIDE, `sim/fan.hpp`). A fan that needs more room, or that queued a cell raised since, is grown at its turn. **The fans in lakes** go lake by lake in the same lanes.
- **Lake groups** are numbered in the pieces of the stack that the routing already has; levels, rooms and the marshes' needs are worked out on all cores. What moves rock is still added up on one.
- **Memory kept between steps** is done by our own `operator new`, not by a setting of the system's allocator, so that it can have a limit and be given back (`core/kept_blocks.hpp`). The limit is 64 bytes a cell, and nothing is kept at 1024² and below. Without one a 4096² step would be another 3 to 4 % shorter, for 19 % more memory instead of 10.
- **The small loops:** the sum of rock and sediment. And, not in the plan but the same kind of work, the large arrays that were set to a first value on one core, before each step, are now set on all cores or, where nothing reads that value, not at all (`RawVector`, `core/field2d.hpp`). To be sure of the second, a build that fills them with NaN instead passed all of `ctest` and gave the same 2048² world.
- **In the cloud** (4 cores; `lmcli`, both programs in turn, median of three): a 4096² step from 60 kyr 3.32 to 2.84 s with 10 % more memory at the peak, 2048² from 160 kyr 0.73 to 0.65 s with 19 %, 1024² no faster (0.17 s) with 3 %. The last was 27 % before the review, because of the lanes' room (65536 cells each then) and memory kept for nothing.
- **On the laptop** (ef6b9bd against 1598077, in turn, medians of three; on mains, clock held at 2.35 GHz; stages without the fill). Targets met:

  | Map, start | A step, ms | Peak memory, MiB |
  |---|---|---|
  | 4096², 60 kyr | 3181 to 2852 (-10 %) | 4024 to 4346 (+8 %) |
  | 4096², 160 kyr | 3464 to 3116 (-10 %) | 3974 to 4466 (+12 %) |
  | 2048², 160 kyr | 761 to 683 (-10 %) | 958 to 1124 (+17 %) |
  | 1024², 160 kyr | 174 to 167 (-4 %) | 297 to 305 (+3 %) |

  At 2048² the kept memory gives 32 ms of the 78 for all of the 17 %, so it stays on there. The landslides' own stage takes some 96 ms longer at 4096² and the setup some 140 less. Very likely that is the system clearing the landslides' arrays, which now happens where they are first written (not tested). All saved worlds were the same bit for bit.
- **Paused,** the app at 4096² held 185 MiB more than with 3c (2980 and 2800, on the laptop): no array of ours, but smaller blocks that the system's allocator holds on to. When the last keeper goes it is now asked to give them back (`malloc_trim`, 1 to 4 ms). On the laptop the paused app now holds 2735 MiB, 83 less than with 3c: target met.
- **Same land:** `speed_compare.py bits` says "same" in all 18 cases, and so are the 2048² world after 36 steps with the sea falling and rising, three times over, and the 4096² world after three.
- **New tests:** the fans in the sea against the same fans built one by one, with over 3000 sources, and with one fan that needs more than a lane's room; the numbers of lake groups against their definition; the fans of some 400 lakes against each lake alone; a lake's fan over a lane's room; the kept blocks; and that Pause gives the memory back. Each was seen to fail: 21 faults planted, one of them only after its test was mended. `tsan` finds nothing in the fans and lakes; the kept blocks aren't in sanitizer builds.
- **Review** (the `reviewer`): no fault in the land. Kept memory outlived its run while a new map was made, and its limit could be the old world's: both mended. Two rules had no test that held them, the fixed room of the lanes and that a run lets go of what its steps don't ask for: both have one now, and the test of a delta's fan over a lane's room, which had never grown one in a lane, is mended. Five more faults planted, all seen.
- **Codex's review** (on ef6b9bd), seven findings. Mended: a kept block could be handed out with up to a page more than was asked of the system for it; three tests, one that could fail on a busy computer, one that saw only the book-keeping of freed memory, and one that not every compiler takes. Put right in words: the largest limit holds until the last keeper goes, which our programs never notice. Left: small arrays that the lakes' filling allocated in mid-step before, too (`docs/open-questions.md`), and some 50 KB for the lanes on a map without sea. Three more faults planted, all seen.
