**Draft, not approved.**

# Speed step 3 plan: faster steps, then the app's waits, then drawing in 3D

Planned by Claude Opus 5.6, 2027-01-01, on `main` at eaf0eab. The user, 2027-01-01: "I want to make it faster", and "Computing steps as prio, but we look at everything."
Time (guess): 3a about 2 hours in the cloud, 3b about 1, 3c can't be guessed before its measurement. Each then needs the laptop for timings, a look and the finish.

## Goal

The same land in about half the time, and a window that doesn't stand still.

| Part | What the user will see | Target |
|---|---|---|
| **3a, steps** | Playing and long runs go about twice as fast | A 4096² step takes at most half of `main`'s time, on the laptop, both in turn |
| **3b, waits** | No freeze when a new picture comes; worlds open and save faster | No frame over 50 ms for a new picture at 4096² (470 to 620 ms in S65); opening and saving in at most half the time |
| **3c, drawing** | Smoother flying and looking around on large worlds | Set with the user after the first measurement |

Each part is built, reviewed and merged on its own.

## Choices for the user

1. **The land keeps every bit; the last digits of the rock ledger may change once.** Recommended. Adding up the ledger in blocks lets all cores share loops that one core does today. In the trial only "residual" and its share of the limit changed in the report (0.5 and 1.1 % of the limit in one case, 0.09 and 2.8 % in another). Sums that move land, such as the mud of the marshes, keep their order. Otherwise those loops stay on one core; the cost of that wasn't measured.
2. **When:** after S65a is merged and before S47a. Recommended. S65a changes `deltas`, `fan` and `evolution`, which 3a touches too; S47a and the rock milestone need many trial runs, which then take half the time.

Not proposed: results that are only nearly the same (fewer passes, 32-bit numbers, the graphics card for the simulation). The trial shows there is enough to gain without it.

## What the trial showed

Everything below ran in the cloud (4 cores, no graphics card) on the default map, seed 1. The trial's code is `speed3-trial/trial.patch`; it is rough and not for merging. **All six fields of the world were the same, bit for bit,** in every comparison: one and two steps from 60 and one from 90 kyr at 2048², one from 60 kyr at 4096². The filled surface, the routing surface and the receivers were too (1024² new, 2048² twice).

**The cause:** in 71 % of a 2048² run's time (opening and saving included, the faster erosion already in) only one core is busy. Speed step 2 and S64 threaded the largest loops; what was small then is now most of the step.

| 4096² from 60 kyr, ms a step | `main` | trial |
|---|---|---|
| rivers' erosion | 3512 | 1718 |
| routing, order (the fill beside them: 1094) | 1801 | 1276 |
| fill, now before them | (1094) | 356 |
| setup | 776 | 574 |
| floors | 443 | 216 |
| diffusion, landslides | 605 | 314 |
| deltas, lakes, drainage, handover, layers, uplift | 1000 | 562 |
| **step** | **8136** | **5016** |

One run of two steps each. At 2048² (medians of two) 1459 became 894. Peak memory 3664 MiB became 3869, 5.6 % more.

- **The trial's routing repeats work:** it fills the largest pool eight times over for a few cells at its rim, about 0.8 s of the 5.0. Taking the rim cells into the same flood should avoid that (by reading, not tried), which would leave about 4.2 s, 52 % of `main`'s. The rest to the target has to come from what the trial left alone: the lakes, the search for the sea and most of setup.
- **Opening and saving** a 4096² world together: 6.2 and 6.9 s became 1.8 and 2.0. Some 70 % of it was the checksum, which goes a byte at a time. `lmio.py` reads the new files and finds their checksums right.
- **A new 4096² map** with its water: 5.1 to 5.4 s became 3.8 to 3.9, from the flooding alone.
- **No use:** compiling for the laptop's processor (no gain); keeping memory between steps (3 % for 28 % more memory).

## Approach

**3a**
1. **Rivers' erosion** (`sim/erosion.cpp`): what the passes read is packed once a step in the rivers' order, and a task makes its pass and the next flux while the cells are in the cache.
2. **Fill in tiles** (Barnes 2016): each tile is flooded alone, a small graph joins them. A filled height is always a copy of a ground height, so the tiles can't change it.
3. **Routing surface from the filled one:** only cells without a lower filled neighbour need a queue (7 to 11 % of the dry cells), and pools don't depend on each other. It has exactly one solution (`sim/flow.hpp`), so how it is found doesn't matter.
4. **Donors and stack** on all cores.
5. **The one-core loops** in setup, floors, diffusion, landslides, layers, uplift, drainage and lakes; fields are first written by the tasks that use them.

**3b**
1. The freeze: the arrays for the graphics card are made on the simulation's thread and sent in strips over several frames, and the old picture stays until the new one is complete. The uplift map isn't sent again if it hasn't changed. Not tried: it needs the laptop.
2. The faster checksum, for opening and saving. The file format stays.
3. What is left of a new map: 2.7 of its 3.8 s are the terrain itself.

**3c** starts on the laptop with `--frame-times`. Known: 14 to 22 ms a frame for a still scenic view at 4096², with the aim at 16.7, and 9 to 31 ms in flight (S65). Candidates are in `docs/open-questions.md` (S46e, S47). Then a short plan of its own.

**Conventions that change:** the wording of FLOODS (`sim/neighbours.hpp`) and of parallel code (sums in blocks of cells, never of threads). No frozen definition, config key, file format or picture changes.

## Tests

- **Same bits:** `speed_compare.py bits` against `main` on its cases (slope exponents, no deposition, closed edges, refusals), plus seeds 2, 3 and 6 and a whole sea-level cycle at 1024². It learns to let the ledger's residual differ, and nothing else.
- **Fill and routing:** against the plain-queue floods already in the tests, on terraces, pits that cross several tiles, plateaus, one outlet, single rows and maps smaller than a tile; `check_routing.py` and `check_step.py` unchanged.
- **Threads:** 1, 2, 3 and 8 threads give the same world; the `tsan` preset.
- **Ledger:** block sums against exact sums in Python, and the balance as today.
- **Checksum:** the published values, and every length around a block's end against the byte-wise rule.
- **Freeze:** the picture after the strips is the one sent whole, and the slowest frame in `--frame-times`.

## Done when

- `speed_compare.py bits` finds no other difference, and all tests pass in `debug`, `release` and `tsan`.
- On the laptop, on mains, with no app open for the user: three turns of `main` and the new build at 4096² from 60 and 160 kyr meet the targets above, or the summary says by how much they are missed and why. Speed step 2 missed its own target, and the laptop's memory is slower than the cloud's, and the trial itself stopped at 62 %, so half is not certain.
- Peak memory is at most 10 % above `main`'s.

## Out of scope

Any change to what a step does, to the picture, or to the number of passes.
