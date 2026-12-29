# S64a plan: hollows inland don't sink

Planned by: Claude Opus 5.6, 2026-12-29
Estimated time: building about 20 minutes (a guess: less code than S63a, which took 35); checks about 1 hour, of which M4f's check about 10 minutes in the cloud
Approved by user: 2026-12-29, with rule A
Checked before approval: a fresh reader with only the plan and the code, 2026-12-29: 12 points, all changed the plan (3 tests that would have passed with their rule broken, a wrong area, one claim that rested on seed 6 alone). Trying that claim on more seeds changed the picture of the problem (What was tried, 5)

## Goal

An inland hollow that starts below the level of the sea no longer sinks. Rivers fill it and drain it, as they did before S61, in place of a lake that gets deeper for as long as the world runs. The step isn't in `IMPLEMENTATION.md` yet. The user decided on 2026-12-28 that it comes between S64 and S65 (`docs/plans/s64-plan.md`, Out of scope). "S64a" is a suggested number, after the pattern of S63a.

**The problem.** THE BROAD PATTERN (`src/sim/uplift.hpp`) makes the uplift map from smoothed starting heights and doesn't ask what is sea. So a deep hollow inland gets a factor below 0 and sinks for the whole run by up to 0.5 mm a year. Seed 6 (102.4 km) has one of 841 km², down to -701 m (878 km² with its small ones). At 497 kyr it still holds a lake of about 384 km², up to 257 m deep, with crescent-shaped shores. **It is rarer than S64's plan says.** About one map in ten starts with a large hollow, but on most of them rivers fill it faster than it sinks. Of seeds 1 to 60, two or three keep a large lake at 102.4 km (6 and 60, and a shallow one on 42) and none at the default 51.2 km. Only the 11 maps with hollows over 3 % of the map were run; that smaller ones fill too is a guess. Marshes (S63a) don't help: they lift ground only up to half a metre above the sea, and by no more than it sank, so they never fill a deep lake.

What to weigh before approving:

- **Is it still worth a step?** You decided on it when one map in ten seemed to be hit. It is about one in twenty to thirty on maps twice the default width, and none of 60 at the default width. I still recommend it: the rule is small, it empties the lake on all three maps that keep one, and it leaves the maps without a large hollow nearly as they are. Leaving it as a known limit is a fair choice too, and saves about an hour and a half.
- **It empties the hollow, but seed 6 still misses parts of M4e's check.** Straight rivers fall from 10.6 to 7.3 %, where at most 5 is asked. Gravel falls from 17.3 to 14.6 %, where 15 is asked. No rule tried brings part 2 under 7 %. The cause is no longer the lake: a filled hollow is a flat plain, where rivers run straight, and at low sea the rest of this map has more straight reaches than the hollow. Seeds 1, 2 and 3, on which the check is judged, pass.
- **Seed 1 has little room in part 1,** as in S64: 31.4 %, where 30 to 60 is asked (39.0 in S64). With `k` changed by 0.1 to 0.2 % it is 33.3 to 38.9 (S64: 31.3 to 36.6), so the lower figure is chance and not the rule.
- **Low land beside a hollow goes on sinking,** if it starts above 0 m. On seed 6 that is about 62 km² within 1 km of the large hollow. Rivers fill it as it sinks.
- **The lake lasts a while.** On seed 6 it is still 262 km² at 400 kyr and nearly gone (24 km²) at 497. Rule B dries it out sooner, but changes much more of the map.

## Conventions touched

- **THE BROAD PATTERN** (`src/sim/uplift.hpp`; `docs/conventions.md`, "The uplift map is world state") gets one more rule, THE HOLLOWS. RISE and `CellRise` don't change.
- **Second definition:** `tools/python/check_uplift_map.py`. `check_step.py` takes the map from the snapshot and doesn't change.
- **Frozen definitions:** SEA (`src/sim/depressions.hpp`) is used as it is.
- **Config keys:** none. The rule is on wherever `sinking_share` is above 0, as marshes are.
- **Snapshot version:** not changed. The map is saved with the world, so saved worlds go on as they are, and older programs read new ones as before. A new world with sinking ground differs from one that S61 to S64 made from the same config.
- **Pinned hashes:** stay. They belong to worlds where nothing sinks.
- **Rules that exist twice for the views:** none.

## Approach

**THE HOLLOWS (rule A).** After THE BROAD PATTERN, for the starting ground `z`:

```
hollow = z <= 0 m and not sea        (sea: SEA of sim/depressions.hpp on z, with the sea at 0 m)
factor = std::max(factor, 0.0)       where hollow; every other cell keeps its factor
```

A hollow whose surroundings are high keeps its factor above 0 and rises, as today. One that would sink stays. The rule looks at the start only, so there is no new state and no cost in a step. A sea that falls later and leaves a bay cut off changes nothing: that ground started as sea and goes on sinking.

**Why this one.** It empties every hollow that S64's program leaves as a lake, and it changes the least: 0.041, 0.029 and 0.004 % of the cells on seeds 1, 2 and 3 (102.4 km, 100 m cells), and 30 cells or fewer on the default size of 51.2 km (1024² and 512² cells). The sea floor keeps its factor everywhere, so M4f's part 1 is safe by construction as far as the map goes. It also holds every hollow by its definition, which C doesn't.

**What it costs.** The factor jumps at the hollow's shore, from 0 to that of the low ground beside it, which goes on sinking (median -0.10, lowest -0.41 on seed 6). Such a rim could become a trench. In the trial it didn't (What was tried, 4).

### What was tried

In the cloud, with S64's branch at bcd01e2 and its new default. The rules are switches in one throwaway patch. Worlds were made and measured by S64's `trial.py`: 1024² cells of 100 m, 1000 yr, unless it says otherwise. S64's row of seed 6 came out again exactly. Patches, scripts and every world's figures are in `docs/plans/s64a-trial/`: `rules.patch` and `second-version.patch` go on S64's branch, `cases.txt` is for S64's `trial.py`, and the scripts ran from `out/h/` with one small wrapper per rule that sets `HOLLOW_RULE` (none, lift = B, piece = C, clamp = A, inland = D) and starts `lmcli`. `seed-6-rules.png` shows seed 6 under each rule.

**1. Seed 6, all rules.** **Bold** misses. The lake is all water of 0.5 m or more on cells that started in a hollow, 878 km² in 48 pieces, one of them 841 km².

| Rule | Lake at 400 kyr | Lake at 497 kyr | Part 1, 30 to 60 | Part 2, at most 5 | Part 3, at most 5 | Part 4, at least 15 | Sea, % of that at 97 kyr |
|---|---|---|---|---|---|---|---|
| S64 as it is | 377 km², 371 m | 384 km², 257 m | **100** | **10.64** | **7.6** | 17.3 | 101 to 105 |
| **A: the hollow is held** | 262 km², 267 m | 24 km², 4 m | **100** | **7.32** | **5.9** | **14.6** | 102 to 105 |
| B: the hollow counts as 0 m | 7 km², 2 m | 7 km², 3 m | **72.2** | **7.83** | **7.3** | 16.9 | 101 to 103 |
| C: a cut-off sinking area is held | 420 km², 63 m | 11 km², 6 m | **100** | **7.64** | **6.6** | **14.2** | 101 to 104 |
| D: nothing inland sinks | 566 km², 78 m | 26 km², 10 m | **100** | **8.48** | **6.2** | 15.0 | 101 to 104 |

Part 1 means little here, as few cells count (30 in S64's trial). The differences between A, B, C and D in parts 2 to 4 are about as large as chance (S64 saw up to 1.2 points in part 2), one world each. That all four lie below S64's 10.64 is probably real.

**2. Where the straight rivers are** (river cells on low ground, % on straight reaches):

| Seed 6 | 400 kyr, hollow / rest | 480 kyr (low sea), hollow / rest | 500 kyr, hollow / rest |
|---|---|---|---|
| S64 as it is | 22.5 / 4.4 | 9.7 / 16.2 | 20.8 / 5.4 |
| A | 12.4 / 2.7 | 8.0 / 14.8 | 5.0 / 4.4 |

Once the hollow is filled (500 kyr) it is like the rest of the map. At low sea the rest is worse than the hollow, which no rule for hollows can change.

**3. Seeds 1, 2 and 3 with rule A**, S64's figures in brackets:

| Seed | Part 1 | Part 2 | Part 4 | Sea, % of that at 97 kyr |
|---|---|---|---|---|
| 1 | 31.4 (39.0) | 3.64 (3.44) | 16.7 (16.6) | 95 to 98 |
| 2 | 53.7 (55.1) | 4.88 (4.77) | 21.1 (21.2) | 101 to 103 |
| 3 | 49.0 (48.9) | 4.53 (3.87) | 16.2 (16.7) | 101 to 102 |

All pass. Part 3 is 3.1 % over 12 pairs (3.3). The ledger's largest residual is 0.033 of its limit.

**4. Trenches and pillars.** Held cells against the sinking ground two cells away, at 497 kyr. On seeds 1, 2, 3 and 6 there are 67 pieces of held ground. Four stand more than 20 m above their surroundings, the highest by 86 m (one cell). All four are under the sea at that moment, with tops from 77 to 116 m down. So while the sea is low (down to -120 m) they show as small islands. The large hollow of seed 6 has no trench: no inland lake in it is deeper than 4 m.

**5. Other hollows, cells and steps.**

**All large hollows of seeds 1 to 60** (over 3 % of the map at the start): water of 0.5 m or more on the cells that started in a hollow, and the deepest there. 512² cells, so 200 m at 102.4 km and 100 m at 51.2 km.

| Seed, map | Hollows at the start | As in S64: 197 kyr | 497 kyr | Rule A: 197 kyr | 497 kyr |
|---|---|---|---|---|---|
| 6, 102.4 km | 877 km² | 609 km², 556 m | **656 km², 60 m** | 586 km², 493 m | 34 km², 10 m |
| 60 | 621 | 520, 683 | **466, 50** | 393, 560 | 13, 5 |
| 42 | 534 | 393, 256 | **73, 12** | 398, 228 | 16, 8 |
| 8 | 1259 | 362, 633 | 36, 11 | 314, 491 | 11, 7 |
| 11 | 394 | 0, 4 | 0, 1 | 0, 1 | 13, 24 |
| 36 | 596 | 0, 1 | 0, 1 | 0, 1 | 13, 5 |
| 52 | 846 | 1, 1 | 0, 1 | 0, 1 | 11, 9 |
| 26, 51.2 km | 207 | 5, 2 | 1, 2 | 3, 2 | 6, 2 |
| 52 | 582 | 0, 1 | 0, 0 | 0, 1 | 0, 1 |
| 57 | 174 | 0, 1 | 0, 0 | 0, 1 | 0, 0 |
| 59 | 221 | 25, 37 | 4, 6 | 9, 26 | 3, 6 |

Rule A empties the hollow by 497 kyr on all of them. It takes its time: on seed 60 there are still 490 km² of water at 397 kyr. On seeds 11, 36 and 52 it leaves some 10 km² of lakes that weren't there before. Why isn't known.

**Two more seeds in full** (1024², as in 1):

| Seed, rule | Part 1 | Part 2 | Part 3 | Part 4 | Sea, % of that at 97 kyr |
|---|---|---|---|---|---|
| 52, S64 | 40.9 | **5.88** | **6.8** | 17.1 | 95 to 98 |
| 52, A | 45.7 | **5.04** | **5.2** | 17.5 | 89 to 98 |
| 52, B | 54.7 | 4.87 | 4.9 | 20.4 | 84 to 93 |
| 8, A | 44.1 | **5.91** | **5.1** | **14.3** | 97 to 99 |

**Seeds 1 and 2 with rule A and `k` changed** as in S64's table 2: part 1 on seed 1 is 31.4, 34.7, 38.9 and 33.3 % (`k` as it is, +0.1, -0.1, +0.2 %), part 2 is 3.64, 4.00, 3.89 and 3.24. On seed 2 with +0.1 % they are 55.6 and 4.67. All pass.

**Other cells and steps on seed 6, rule A:** at 200 m cells part 2 is 22.1 % (26.2 without the rule), as coarse cells always miss it (S64, 7). Steps of 500 yr (200 m) and 5000 yr (100 m) give the same sea, 101 to 105 %, and the ledger closes (0.043 of its limit at most).

**6. The existing tests** with rule A in the program and in `check_uplift_map.py` (release, without `--smoke` and `--check-shading`): all pass but one, "check_step.py at marshes short of mud", which loses its case and not its match (Tests, 4).

### Alternatives dropped

- **B: a hollow counts as 0 m before the smoothing.** No jump at the shore, and the lake is gone by 400 kyr. But the whole hollow and its surroundings then rise by about 0.5 mm a year, the change reaches 18 % of seed 6's map, 1 to 3 % on seeds 1, 2 and 5, and it takes sinking away from the real sea nearby (2.3 % of the map on seed 6, 5.5 on seed 8, 18 on seed 52 at 51.2 km). That works against the reason for sinking, a sea that lasts: on seed 52 it shrinks to 84 % of its first size, where 80 is the least allowed. **If you want hollows to become land with valleys and not a plain, this is the one to choose.**
- **C: a connected area of sinking ground that holds no sea is held.** No jump, and nothing else changes. But smoothing over 6 km often joins a hollow's sinking area to the sea's. Then nothing is held: seeds 11 and 36, and nearly nothing on seed 52 (256² cells, the start only).
- **D: nothing that starts inland sinks.** The hollow is held, but so are the coastal plains: 7 % of the map on seeds 1 to 3, on which S64's values were set, with a jump of the full 0.5 along the whole coast.
- **A rule in every step** (a lake's bed doesn't sink): it would act on every lake for the whole run and needs a copy in `check_step.py`. Not tried.
- **Leave it as a known limit:** see "What to weigh". `STATUS.md` would then say: two or three maps in 60 at 102.4 km, none in 60 at 51.2 km.

## Steps

Built on `main` after S64 is merged, on the branch `step/s64a-hollows`.

1. **`src/sim/uplift.hpp`:** THE HOLLOWS after THE BROAD PATTERN, as above. The sentences "The pattern does not ask what is sea, nor which edges are outlets: a hollow inland whose surroundings lie below 0 m sinks too" and "the boundary is not looked at" (comment of `make_uplift_factor`, with its list of refusals, as `mark_base_level` now checks ground and boundary too) become wrong and are replaced. With every edge closed there is no sea, so all ground at or below 0 m counts as a hollow; the config refuses such a map.
2. **`src/sim/uplift.cpp`:** a function `void hold_hollows(Field2D<double>& factor, const Field2D<double>& ground, const Field2D<std::uint8_t>& sea)` in the unnamed namespace. `make_uplift_factor` calls it on the result of `broad_pattern`, with `sea_of(ground, boundary)`. `broad_pattern` checks the ground first, so the refusals stay as they are.
3. **`tools/python/check_uplift_map.py`:** the same rule from the header's text, with `find_sea`, `outlet_cells` and `neighbour_lists` of `check_routing.py` and the boundary of the saved config. It prints "hollow cells held", the hollow cells whose factor the rule raised, and gets a flag `--expect-hollow`, which fails if there are none. Its usage, argument check and docstring follow; today it stops unless it gets exactly one argument.
4. **`tests/CMakeLists.txt`, `tests/test_uplift.cpp`:** Tests, below.
5. **`src/io/settings_help.cpp`**, `smoothing_m`: "This includes inland hollows with low ground around them" becomes wrong. Simple text now, the final wording from `write-docs`.
6. **The user looks** (Done when, 4).
7. **Documents:**
   - `docs/models/uplift.md`: the rule, its limits (the jump at the shore, small islands at low sea), the tests' table.
   - `docs/conventions.md`: the entry on the uplift map. `README.md`: "Low ground sinks even inland".
   - The comment on sinking ground in both files of `configs/`: one sentence.
   - `docs/studies/s64-values.md`: a note that the figures of seeds 1 to 3 are from before this rule, with the new ones beside them.
   - `IMPLEMENTATION.md` (this step, and M4f's count of steps), `PLAN.md` (decision log), `STATUS.md` (the hollow leaves Known limits and Open questions; seed 6 stays there for what it still misses), `HISTORY.md`.
   - Pictures: none retaken. On the default map (seed 1, 51.2 km, 512²) the rule holds 2 cells, but every later bit differs a little.

## Numerics

- Factors stay within -1 to 1, so stability, PASSES' tolerance and the ledger's lines need nothing new.
- **Bit for bit the same:** every world with `sinking_share` 0, every saved world that goes on, and the map of any start without a hollow that sinks.
- The rule is per cell and SEA doesn't depend on the order of cells, so a turned or mirrored map gives the turned or mirrored factors, if its outlet edges turn with it.
- **Time:** one more search for the sea when a map is made, none in a step. Not measured alone; at 4096² it has to stay small beside the 10 s that the smoothing takes there.

## Tests

1. **New, "ground that starts in a hollow doesn't sink", in `test_uplift.cpp`,** at 100 m and 400 m cells, the outlet in the west only, `sinking_share` 0.5:
   - Without smoothing (`smoothing_m` 0), so that the factors follow by hand from `z / 100 m` and `0.5 * z / 200 m`: sea at -100 m in the west -0.25, land at 50 m 0.5, a hollow at -100 m in it 0.
   - The same ground with a channel at -10 m from the sea to the hollow, once along the cells' sides and once over corners only: the hollow is sea and gets -0.25.
   - With a smoothing of 500 m, one cell of land at 5 m in deep sea: its factor stays below 0, as it is land but no hollow.

   - The same smoothing, and in deep sea 3 x 3 cells of land at 5 m whose middle cell is at exactly 0 m: the middle cell is cut off and gets 0. (Without the rule -0.24 at 100 m cells and -0.09 at 400, by the second version.) The trial's patch had `z < 0`, which made no difference on its maps; this case tells the two apart.

   Broken on purpose: the rule left out (first case); applied to all ground below 0 m, sea too (second); a sea found through sides only (second, corners); applied to all land (third, which is rule D); `<` for `<=` (fourth).
2. **"a turned or mirrored map ..."** has five hollow cells on its random ground today, and none of them would sink, so it wouldn't notice the rule. Its ground gets a deep hollow (13 x 9 cells or more, near -1000 m) inside a wall of one cell at 50 m, and the test asks for more than 100 held cells. A quick try gave 140 or more for each of its three cases. Broken on purpose: a rule that holds a cell only if its western neighbour is a hollow too.
3. **The second version:** the case "sinking ground" gets `--expect-hollow`. `check-64` has 109 hollow cells that would sink (seen in the trial), so no new config is needed. `add_uplift_map_check` has to pass flags on (`${ARGN}`). The case "ny = 40" holds none and gets no flag. Broken on purpose: the rule left out of the C++ alone, and out of both (the flag catches it). A sea found through sides only holds the same 109 cells here, so test 1 has that break.
4. **"marshes short of mud" loses its case,** as its marsh cells under a lake lay in `check-64`'s hollow. It is split in two, each with its own start, run of 20 kyr and step, from `marsh_deposit_config` with another seed. Seen in the trial (1 step after 20 kyr):
   - seed 17, `kept_share` 0.999: 9 marsh cells, all short, 6 up to the top (`--expect-marsh-short --expect-marsh-top`)
   - seed 12, `kept_share` 0.9999: 5 marsh cells, all short, 3 under a lake (`--expect-marsh-short --expect-marsh-lake`)

   None of seeds 1 to 24 has all three. Both steps match `check_step.py` bit for bit. What they guard is S63a's rule and not this one: the first the sharing of scarce mud and the top, the second that a lake cell can have a need. Broken on purpose, in the C++ alone: `part` always 1 (first), no need under a lake (second). `marsh_short_config` goes, the run "marshes" stays for "marshes, river cells", and the comment above them changes.
5. **A run,** in `test_uplift.cpp`: the first ground of test 1 with its hollow (24 x 9 cells, outlet in the west only, no erosion, creep or slides), 50 kyr at 1 mm a year in steps of 500 and 5000 yr. By hand: the hollow's bedrock stays, the sea floor goes down by 0.25 x 50 = 12.5 m, the land goes up by 25 m, and `sinking_m3` is 12.5 m times the area of the sea cells alone. The ledger closes. Broken on purpose: the rule left out.
6. **Must not change:** the pinned hashes, every other case.

## Done when

1. `debug`, `release` and `tsan` pass in full, `--smoke` and `--check-shading` too.
2. **The trial that shows it works,** in the cloud with `trial.py`: at 497 kyr seed 6 has less than 50 km² of lake on the cells that started in a hollow, and none deeper than 20 m (S64: 384 km² and 257 m; the trial: 24 km² and 4 m). The two limits are judgements. Seed 60 at 200 m cells, on which no limit was set, has less than 50 km² too (S64: 466; the trial: 13).
3. **M4f's check** (`study_sea.py`) passes on seeds 1, 2 and 3, with the figures of table 3. At the finish, on the laptop, the finished program makes these worlds and they are kept in `out/s64a/`, with seed 6 beside them and the default map (512², seed 1) at 480 and 500 kyr. S65 reads them and then makes no large world of its own (`step/s65-m4f-review:docs/plans/s65-plan.md`, "What S65 needs"). (Added after the approval.)
4. The user has looked at seed 6 at 497 kyr before and after, in 2D and in the app, and agrees that the filled plain looks right.
5. The ledger closes in every run.

## Risks

- **The filled hollow is a very flat plain** with many side-by-side rivers. If the user finds that wrong, B is the way back, with M4f's check to run again.
- **The study of S64** measures seeds 1 to 3 without this rule. If S64 isn't finished on the laptop yet, tell that session: its long runs could then wait and be done once, with the rule.
- **A new small change can tip a part of the check** on seeds 1 to 3, as S64 says of part 2. If a figure misses by less than S64's chance table shows, that is put to the user and the values aren't searched again.
- **Small islands at low sea** where a tiny hollow near the coast is held (What was tried, 4). If they are seen, a least size for a hollow would be a second rule and needs the user's word.

### What depends on S64's outcome

S64 is built and handed over, but not approved or merged.

- **The values stay as they are now:** nothing in this plan changes.
- **Other values are chosen:** the rule and the tests stay. Tables 1 to 3 and the figures under "Done when" are run again before this step is built (about 20 minutes).
- **Sinking stays off by default:** the rule would act only where a user switches sinking on. Then I'd suggest leaving this step until sinking goes on.
- `docs/studies/s64-values.md` and S64's entries in `STATUS.md` don't exist until S64 is finished. This step changes them.

## Out of scope

- **Straight rivers on filled plains and on the dry sea floor,** which is what seed 6 still misses. S65 or M4c.
- **Bays that a falling sea cuts off.** At 480 kyr seed 6 has about 350 km² of such lakes, up to 449 m deep, outside the hollow. They are sea again at the next high sea.
- **Seed 7,** which misses part 4 without any hollow.
- Any new key, a search of values, a rule in every step, and the fade (`sinking_share` 0).

## Execute notes

**2026-12-29, built in the cloud** by Claude Opus 5.6 on top of `step/s64-values`, before S64 is merged (the user's decision that day, against "Built on `main` after S64 is merged"). The new workflow of that day holds: no `executor`.

- **As planned**, with one thing more: in test 2 the hollow has a corner cut off, so that no turn of it looks like another.
- **"marshes short of mud"** became two cases, "marshes short of mud" (seed 17) and "marshes short of mud in lakes" (seed 12), each with a run of its own.
- **Broken on purpose, all ten caught:** the rule left out of the C++, and out of both versions; sea held too; all land held (rule D); `<` for `<=`; only cells with a hollow in the west; a hollow set to 0 where it rises (by the second version alone); a sea found through sides only; all marshes get their full need; no marsh under a lake.
- **Tests:** `debug`, `release` and `tsan` pass in full (1003 tests), `--smoke` and `--check-shading` in the cloud. After the last merge of S64's branch (help texts and documents) `debug` and `release` ran in full again, `tsan` only the 120 tests of the parts touched.
- **The trial again with the finished program** (`trial.py`, defaults only): seeds 1, 2, 3 and 6 have exactly the figures of tables 1 and 3, so M4f's check passes on seeds 1 to 3. Lake left in the starting hollows at 497 kyr: seed 6 24 km², 4 m at most; seed 60 (200 m cells) 13 km², 5 m at most. "Done when" 2, 3 and 5 are met.
- `study_sea.py` itself wasn't run, only its measures through `trial.py`.
- **After S64's merge (2026-12-29):** `main` is merged in, with S64's faster smoothing in blocks and rivers' erosion. All 1018 tests pass in `debug`, `release` and `tsan`. Seed 6 at 497 kyr has the same land and water, bit for bit, as the world the user judged.
- **The `reviewer`** ran in the cloud and found no fault in the program. Fixed: a test of a hollow at a closed edge and of a map without sea (broken on purpose by passing outlets on every edge, caught), and seven statements in the model card, known limits, this plan and comments.

**2026-12-29, the finish on the laptop** by Claude Opus 5.6:

- **Codex's limit for writing was reached,** so Claude wrote the help text and the README's lines. The README's figures of the check are now those with this rule.
- **Codex's review** compared with a local `main` from before S64, so it read S64's code too. Seven findings. Fixed: a single cell of land, and one at exactly 0 m, with sea on all sides (new test, both broken on purpose and caught); `check_uplift_map.py` made all neighbour lists at once, too much memory at 4096²; the help of "fastest sinking" names the hollows; a comment in `test_uplift.cpp`. Two are about S64's code and stand in `docs/open-questions.md`. None is about the rule's results.
- **`study_sea.py` on the finished program** passes on seeds 1, 2 and 3 with table 3's figures. Only part 3 is 3.1 % and not the 3.2 written there before: the trial's own numbers give 3.14.

## Hand-over

**Round 1, 2026-12-29.** Hollows inland that start below the sea's level no longer sink. The command below makes seed 6 on a large map, the worst one before this step, at 497,000 years. It takes about 3 to 5 minutes (3 min 20 s on four cores in the cloud) and 100 MB.

```bash run
docs/plans/s64a-trial/look.sh
```

**The user's answer, 2026-12-29:** the filled plain looks alright, judged from a before and after picture of seed 6. Whether they also looked in 3D is not known, and question 2 below was not answered. The merge is not approved yet. S64 is being made faster at 4096² first, so merge it in again and test before the finish.

**What to look at.** On the **Worlds** page open `out/s64a/seed-6-497.lmsnap`. The hollow is the large plain in the north-west. `docs/plans/s64a-trial/seed-6-rules.png` shows it before (left) and now (second).

1. Does the filled plain look right, in 2D and in 3D? It is very flat, with many rivers side by side and small shallow lakes.
2. Is there anything odd along its edge, such as a trench or a step?

**Known, and not part of this step:** seed 6 still has more straight rivers than M4e's check asks for (7.3 %, 5 asked; 10.6 before).

**Open for the finish, on the laptop,** right after S49f there (agreed with its thread and S49e's; write to S49e's when done):

1. Codex for the help text of `smoothing_m` (`src/io/settings_help.cpp`; "Hollows inland that start below sea level don't sink" is simple text) and for `README.md` (facts in `docs/plans/s64a-codex/readme.md`).
2. Codex's review: `tools/codex-review.sh s64a docs/plans/s64a-plan.md`. The `reviewer` is done.
3. The worlds that S65 needs, kept in `out/s64a/` ("Done when", 3), and the time of a new map at 4096², at 51.2 and 10 km. Nothing heavy while the user has an app open for testing.
4. A clean checkout with all presets, the records (`PLAN.md`'s log, `HISTORY.md`, `STATUS.md`), and the question to the user about the merge.
