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
