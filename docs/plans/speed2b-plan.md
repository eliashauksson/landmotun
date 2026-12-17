# Speed 2b plan: floods that queue only what needs an order

Planned by: Fable, effort high (the saved setting; not read back), 2026-12-17
Approved by user: 2026-12-17

## Goal

The second of speed step 2's three steps (`IMPLEMENTATION.md`, M4d, "Speed step 2" and "Speed 2b"). The fill and the routing flood take 2.1 to 2.4 s of a 5.9 s step at 4096², nearly all of it queue work. Both surfaces have one answer whatever the order cells are taken in, so most cells can be set without the queue. This step changes how the two floods find their surfaces and nothing else: `filled`, `lake_depth`, the routing surface, the receivers, the donors and the stack stay bit for bit.

One execute session. It starts from the `main` that has speed 2a, and uses 2a's `tools/python/speed_compare.py` and `out/speed2/`. If 2a is not merged, stop and say so.

## Decided, 2026-12-17 (plan session)

The choices of the three steps together are in `docs/plans/speed2a-plan.md`, "Decided": same bits (snapshots, reports but their timing block, error texts); peak memory at most 10 % above `main`'s; `g = 1` measured, not a target. For this step:

1. **Its figure:** "fill" and "routing" at 4096² on a new map take at most 0.65 of what they take after 2a; on the two evolved worlds of `out/speed2/worlds/` at most 0.4.
2. **If the gain is under 20 % on any of the three, the step is not merged:** write what was measured under "Execute notes" and tell the user.
3. **No threads inside a flood.** The two floods stay side by side on two threads, as today.

## What the plan session measured

- **The floods are queue work.** `lmcli route`, release, default config at four sizes: "fill" and "routing" take 0.023 and 0.024 s at 512², 0.088 and 0.094 at 1024², 0.32 and 0.35 at 2048², 1.87 and 1.97 at 4096²: 77 to 117 ns a cell. Held to one core (`taskset -c 0`) the pair takes as long as the two added, so neither waits for the other's memory. With huge pages (2a) they are about 10 % faster.
- **The rule below, tried in Python** on worlds piped from `lmcli ... --routing` (heapq, lists; nothing written), compared with `lmcli`'s `filled_m` and `routing_surface_m`: 0 cells differ in every case.

  | World | Cells not base level | Queued, routing | Queued, fill | Raised above their ground |
  |---|---|---|---|---|
  | new default map, 512² | 172 472 | 45.3 % | 28.8 % | 15 252 |
  | new default map, 1024² at 100 m | 567 304 | 46.1 % | 30.0 % | 48 735 |
  | today's default after 1 Myr (`out/af3/runs/share0.5-seed1-n512-1Myr/t10.lmsnap`) and one more step, 512² | 253 309 | 10.7 % | 6.5 % | 3 844 |
  | AF2 world after 500 kyr (`out/af2/a50-...-n1024-dt1000-5Myr/t1.lmsnap`) and one more step, 1024² at 50 m | 1 044 484 | 5.1 % | 4.7 % | 406 |

  Today every cell that is not base level goes through the queue once. In the rule's own terms: 73 to 85 % of the cells wait once and are looked at a second time (8 reads), and of the cells queued only a fifth to a fiftieth then set anything.
- **Two variants that were dropped:**
  - Queueing a grown cell at once whenever it has an unset neighbour that is not higher: 85 % (routing) and 73 % (fill) still queued on the new maps, 85 % on the evolved one, because the neighbour is mostly just not reached yet.
  - Setting every cell that reaches base level over ground that only falls, with no flood: only 61 % of the new 1024² map and 58 % of the evolved one qualify, since one pit on a valley floor cuts off all that is upstream of it.

Expected, from the counts: a queued cell costs about what it does today, an unqueued one two looks at its 8 neighbours. With 5 to 11 % queued the floods should take a quarter to a third of today's time on evolved land, and a half to two thirds on a new map.

## Conventions touched

`docs/conventions.md`, group "Frozen definitions, water and routing":

- **The routing definition is frozen** (`src/sim/flow.hpp`). Its results do not change. What changes is the wording of ROUTING SURFACE: today it defines `s` by the queue's steps; after this step it defines `s` by its equations, which have one solution, and gives the method under it. The entry's "the seeds and queue order" goes; ε, the ε rule, the D8 slope and tie-break, donor order and stack order stay.
- **The fill is derived state** and **FILLED SURFACE** (`src/sim/depressions.hpp`) is already a definition by paths; only the function's comment names the method.
- **Both floods use `detail::FloodQueue` and `detail::seed_flood`** (`src/sim/neighbours.hpp`): still true; the entry gains the growing rule and loses "the (level, index) order of the routing definition".
- **`tools/python/check_routing.py` is the second definition:** not edited. Its docstring already states both surfaces as solutions and proves that the routing surface has only one. Both `ctest` cases (`python: check_routing.py on check-64` and `... on a run of check-64`) must pass.
- **Parallel code:** the floods run beside each other through `parallel_invoke`; code beside that call changes, so the tsan preset is run.
- **Not touched:** the drainage definition, the stack, erosion and everything after it, config keys, the snapshot format, shaders, the app.

## Approach

### The rule

Seeds and queue as today (`detail::seed_flood`, `detail::FloodQueue`). `z` is the ground, `v` the surface being made (`filled` or `s`), and a cell is set once.

```
repeat until the queue is empty:
    take (L, c) from the queue
    SPREAD(c, L)
    until the level list and the grow list are both empty:
        while the level list is not empty:        (the fill only)
            SPREAD(its last cell, L)
        while the grow list is not empty:
            g = its last cell
            for each neighbour m of g that is not set:
                if z[m] > v[g]:  v[m] = z[m]; m is set; m goes on the grow list
                else:            g has a neighbour left
            if g has a neighbour left: g goes on the waiting list
    for each g on the waiting list, in the order it was put there:
        if g has a neighbour that is not set: queue (v[g], g)
    empty the waiting list

SPREAD(c, L): for each neighbour n of c that is not set, n is set, and
    if z[n] > L:      v[n] = z[n]; n goes on the grow list
    else, the fill:   v[n] = L; n goes on the level list
    else, routing:    v[n] = L + routing_epsilon_m; if not v[n] > L, throw as today; queue (v[n], n)
```

The three lists are plain `std::vector<std::uint32_t>` used from the back. Every value queued is above `L`: `L + ε` by the check, a waiting cell's `z[g]` because it was grown from a cell at `L` or from one grown before it. So `FloodQueue`'s rule (only levels above the last one taken) holds, and its `push` stays as it is.

After the loop the fill computes `lake_depth` as today.

### Why the surfaces are the same

To be written into the headers in short (below), and in full here for the reviewer.

**Values.** By induction over the order in which cells are set, every `v` is the surface's value.
- *Grown* (`z[n] > v[p]` for a set neighbour `p`, where `v[p]` is right by induction). Routing: `s[n] = z[n]` if `z[n]` is above the lowest neighbour's `s`, and that is at most `s[p] < z[n]`. Fill: the path through `p` never goes above `max(z[n], filled[p]) = z[n]`, and no path is below `z[n]`.
- *Set from the queue or the level list at `L`* (`z[n] <= L`): right if no neighbour of `n` has a value below `L`. Suppose `q` has.
  - `q` is set. It was not taken from the queue or the level list before, or it would have set `n`. It is not in the queue, which gives out the lowest first and gave out `L`. It was not grown in this round, where every grown value is above `L`. Grown in an earlier round, it was queued at that round's end, since `n` was not set then: in the queue again.
  - `q` is not set. Routing: take the cell that is not set with the lowest `s` below `L`; in the solution it has a neighbour `r` with a lower `s`, and `r` is set. Fill: `q`'s best path to base level stays at or below `filled[q]`; going along it from `q`, take the first set cell `r`, whose neighbour before it on the path is not set. Either way `r` is a set cell with a value below `L` and a neighbour that is not set, and by the first case it would have been taken before `c`. (A base-level cell with a neighbour that is not base level is always a seed: a dry outlet cell always, a sea cell when it has a neighbour that is not sea.)

**Every cell is set.** The loop ends only when no set cell with a neighbour that is not set is in the queue, the level list, the grow list or the waiting list, and every cell is joined to a base-level cell through neighbours.

**The error.** `route_flow` throws "the heights are too large for routing_epsilon_m" when `L + ε` is not above `L`. The same cells get `L + ε` at the same `L`, so it throws for the same grounds; the text has no cell in it.

### The headers' wording

`src/sim/flow.hpp`, ROUTING SURFACE, replacing the paragraph that starts "A queue holds cells" up to "keeps its ground height":

```
// ... The routing surface s is a second surface on the same ground that rises by
// at least a little on each step away from the drain (Priority-Flood+epsilon,
// Barnes, Lehman & Mulla 2014). It is the solution of
//   s[k] = sea_level_m on sea, z[k] on other outlet cells,
//   s[k] = z[k] if z[k] > L, else L + routing_epsilon_m (rounded to a double),
//          where L is the lowest s among the neighbours of k,
// which has exactly one solution (tools/python/check_routing.py says why). So a
// base-level cell never gets epsilon, every other cell has a neighbour with a
// strictly lower s, s is never below the filled surface, and a cell whose
// ground is above L, even by less than epsilon, keeps its ground height.
// HOW IT IS FOUND does not change it: sim/neighbours.hpp, FLOODS.
```

`src/sim/neighbours.hpp` gets a section FLOODS with the rule above and the two "why" paragraphs in a dozen lines; `fill_depressions`' comment (`sim/depressions.hpp`) says "by the flood of sim/neighbours.hpp" in place of naming Priority-Flood alone.

### The code

- `src/sim/neighbours.hpp`: one function template that both floods call, since the loop is the same but for the `else` branch of SPREAD:

  ```cpp
  // FLOODS: sets `level` and `done` for every cell the seeds reach. lift(L) is what a
  // neighbour not above L gets, and queued says whether such a cell is queued
  // (the routing flood) or spread from at once at the same level (the fill).
  template <typename Lift>
  void flood(int nx, int ny, std::span<const double> height, std::span<double> level,
             std::span<std::uint8_t> done, FloodQueue& queue, bool queued, Lift lift);
  ```

  The exact shape is the execute session's (for instance two small policy types instead of `bool` and a callable), as long as there is one loop and no virtual call or `std::function` inside it. If it passes 60 lines, split SPREAD and the growing into two helpers.
- `src/sim/depressions.cpp`, `flood_filled`: seeds, the call with `lift(L) = L` and not queued, then `lake_depth` as today.
- `src/sim/flow.cpp`, `flood_with_epsilon`: seeds, the call with `lift(L) = L + routing_epsilon_m`, the check and the throw inside `lift`, queued.
- The grow and waiting lists can each reach one entry a cell (4 bytes; 64 MiB each at 4096² at worst, far less in the worlds tried). Do not reserve them at full size.

## Changes

| File | Change |
|---|---|
| `src/sim/neighbours.hpp` | FLOODS and the shared loop |
| `src/sim/depressions.cpp`, `src/sim/flow.cpp` | the two floods call it |
| `src/sim/flow.hpp`, `src/sim/depressions.hpp` | the wording above |
| `tests/test_parallel.cpp` or a new `tests/flood_reference.hpp`, `tests/test_flow.cpp`, `tests/test_depressions.cpp` | below |
| `docs/conventions.md` | the three entries named above |
| `docs/models/flow-routing.md` | steps 2 and 3 of its method, and the two rows of its table of checks that name the queue |
| `README.md` | only if it describes the floods' method |

## Numerics

No arithmetic is added or reordered: a surface value is a copied ground height, a copied level, or one addition `L + routing_epsilon_m`, as today. What must stay bit for bit: `filled`, `lake_depth`, `sea`, `base_level`, the routing surface, `max_lift_m`, the receivers, donors and stack, and so every snapshot and report. `check_routing.py` reaches both surfaces on `check-64` and on a run of it; it does not reach large lakes or maps, which the C++ references and `speed_compare.py bits` do.

## Tests

The references are plain floods with one `std::priority_queue` of (level, index) and no lists, kept in the tests: `reference_surface` exists in `tests/test_parallel.cpp`; a `reference_filled` beside it is new (`filled[n] = max(z[n], L)`). Move both into `tests/flood_reference.hpp` if more than one test file needs them.

One new case, "floods: both surfaces as a plain queue gives them", compares `fill_depressions` and `route_flow` with the references, all cells, on:

- the three terraced grounds of the existing case;
- `check-64`'s ground, and a new default map at 256²;
- that map after 50 default steps (lake beds filled to their spill, delta plains);
- heights drawn at random per cell (nearly every cell a pit or a peak), 200 x 150, three seeds;
- one level plateau above the sea with a single lower outlet cell, and the same with a pit in it;
- a ground with only the west edge an outlet, the others closed;
- a single row and a single column;
- a ground below sea level cut off from every outlet (a lake below 0).

And:

- The existing cases of `tests/test_flow.cpp` and `tests/test_depressions.cpp` pass unchanged, among them "every rule holds on generated terrain" (the surface against a version with no queue), "ground less than epsilon above a flat keeps its height", "a long river does not overflow the call stack" and both "bad input is rejected".
- The error: a ground whose heights are so large that `L + ε == L` on a flat still throws `std::invalid_argument` with today's text (the existing case in `tests/test_flow.cpp`; add one if none reaches the ε branch).
- "parallel: threads do not change results" passes with 1, 2, 3 and 8 threads.
- Break the rule once in each of three ways and see the new case fail: grow on `>=` in place of `>`; do not queue waiting cells; queue a waiting cell at `L` in place of its value (this one must trip `FloodQueue`'s check). Say so in the summary.
- tsan: `setarch -R ctest --preset tsan`.

## Done when

```
echo '{}' | .claude/hooks/test-on-stop.sh
cmake --build --preset release && ctest --preset release
setarch -R ctest --preset tsan
tools/.venv/bin/python tools/python/speed_compare.py bits  --old out/speed2/main/lmcli --new build/release/bin/lmcli
tools/.venv/bin/python tools/python/speed_compare.py times --old out/speed2/2a/lmcli   --new build/release/bin/lmcli
```

- Before the first change, copy the release `lmcli` and `landmotun` of this step's start to `out/speed2/2a/`.
- `bits` against `main`'s `lmcli` of before 2a: every case "same". This is the check that counts.
- `times` against 2a's: "fill" and "routing" at most 0.65 of 2a's in `new-4096`, at most 0.4 in `evolved-4096` and `evolved-1024`; peak memory at most 10 % above `out/speed2/main/lmcli`'s. The table goes into the summary and `HISTORY.md`, with the whole step's time beside it.
- Both `check_routing.py` cases pass (they are in `ctest`).

## Risks

- **A case the proof misses.** The references on pits, plateaus and stepped worlds, and `bits` on all its cases, are there to find it. If any cell differs, do not adjust the rule by trial: write the smallest ground that shows it under "Execute notes" and stop.
- **Less gain than counted.** The growing visits each cell's neighbours twice and the waiting list once more; if a new map gains under 20 %, first look at where the time goes (2a's "order" timer shows what is not flood at all), then follow decision 2.
- **Deep growth.** The grow list is a list, not recursion, so a long slope cannot overflow the call stack; "a long river does not overflow the call stack" stays.
- **Memory.** Two lists of up to 4 bytes a cell each at worst. If peak memory in `times` rises by more than 2 % from them, say so; it is within the 10 %.

## Out of scope

- Threads inside a flood, the routing flood in tiles, or setting cells before any flood (dropped above).
- A bit set for the `done` marks, a different queue, prefetching.
- `find_receivers`, `list_donors`, `order_stack`; drainage; anything of the step after its water.
- The Python second definition.

## Execute notes

Executed 2026-12-17, on the `main` at c194ced, which has speed 2a. The rule is the plan's and no cell differs: `speed_compare.py bits` against the `main` of before 2a gives "same" in all 16 cases.

**Results,** final code against 2a, medians of three on mains with nothing else running:

| | Fill | Routing | Aim | Whole run |
|---|---|---|---|---|
| new-4096, 5 steps | 0.473 | 0.538 | 0.65 | 0.896 |
| new-4096-one, 1 step | 0.506 | 0.608 | 0.65 | 0.901 |
| evolved-4096 | 0.293 | 0.381 | 0.4 | 0.760 |
| evolved-1024 | 0.393 | **0.434** | 0.4 | 0.821 |
| deposition-1024 | 0.746 | 0.757 | none | 0.963 |

A step at 4096² on a new map takes 3.85 s against 4.31 (0.894). Peak memory is 3.03 GiB on a new map and 3.05 on the evolved one, 2.2 and 1.2 % above the 2.96 and 3.02 of `main` before 2a (from 2a's own run).

**Routing on evolved-1024 misses its figure.** A probe (temporary timers and counters in the version before `/simplify`, since removed) showed where the time is. The work around the loop (finding the sea, the seeds, the marks, the lakes' depths, the lift's maximum) is 6 to 16 % of a stage on the evolved worlds, and 25 % of "fill" and 9 % of "routing" on a new map, so it is the loop. Cells in millions, in one step (one flood of a new map for the first):

| | Cells | Taken from the queue, fill and routing | Waited once | Of those queued |
|---|---|---|---|---|
| new map, 4096² | 16.8 | 2.6, 4.6 | 6.2, 6.5 | 2.4, 3.0 |
| evolved, 4096² | 16.8 | 1.4, 4.8 | 9.4, 9.6 | 1.4, 2.1 |
| evolved, 1024² | 1.05 | 0.08, 0.11 | 0.77, 0.77 | 0.07, 0.09 |

On evolved land over half the cells wait once and have their neighbours looked at again, which the rule asks for, and few of them are then queued. At 1024² little queue work is left, and a cell cost less there before than at 4096² (105 ns against 148), so the looks weigh more.

**Differences from the plan:**
- The rule's outer "until both lists are empty" is one pass: growing never adds to the level list.
- `detail::flood` holds the marks, the queue and the seeding, so each caller is one call. Whether a lifted cell is queued follows from `lift(L) > L`, with no flag for it. It is 74 lines, of which three scans are short named lambdas; taken out, each would need most of the flood's state passed to it.
- One scan for spreading and growing together, told apart by the cell's level, was up to 50 % slower on the evolved world, and still about a quarter slower in routing with the level passed in. So they are two scans that share `set_higher`.
- The test's stepped map is 128² and not 256²: 50 steps at 256² took 54 s in debug.
- "lakes and flats route as with a plain queue" is now part of the new case. The error's text is checked in `tests/test_flow.cpp`, in "bad input is rejected", which reached that branch already.

**Tried and not kept:** each surface started as a copy of the ground, so that a grown cell needs only its mark (same rule, all flood tests passed). In turn with the final code, routing took 3 % less on evolved-1024 (five runs each) and 5 % less on evolved-4096 (three), which leaves evolved-1024 above its figure (0.43 against 0.45 of 2a in those runs), and both callers would have to keep the copy.

**Left by `/simplify`:** a branch-free scan in the growing (5 to 15 % by its guess, harder to read, not tried); one `any_neighbour` helper for `seed_flood`, the flood and `find_river_mouths` (reaches outside the step); fewer steps in the new test (17 s in debug). `flood_difference` stays beside `same()` because it names the first cell that differs.

**The rule broken on purpose,** each time on the final code: growing on `>=` and waiting cells not queued both make the new case fail; a waiting cell queued at `L` trips `FloodQueue`'s check.

**A first timing run does not count:** other programs were running, and one run of 2a took 49 s where others took 26.
