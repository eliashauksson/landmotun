# Status

Read this first after a break. Rewritten at the end of every step, and kept to a page or two.

## Where it stands

E1 and M0 to M4e are complete, M4d in part (S45 to S47c). In M4f, ground that sinks and a sea that moves, S60 to S63a are merged. So are the new interface (UI 1 to UI 8) and flying (S49c).

**The order** (the user, 2026-12-20; `PLAN.md`, decision log): the large scale first, in steps of about 1000 years. After M4e come ground that sinks and a sea level that changes (M4f, S60 to S65), then braided gravel beds (S47a; the user, 2026-12-25), then more kinds of rock, faults and granite bodies, then climate, snow and glaciers (M6, M7, M7b). Only M4f is drafted. M4d, the zoom into detail, is paused after S47c: S47b, S48, S49, S49b, S50 and S51 wait, and the detail is not frozen. S49c was moved forward (the user, 2026-12-26); S49d, better flight mechanics, is drafted and has no place in the order yet.

## Next action

In this order, each on its branch:

1. **S49d,** better flight mechanics (`step/s49d-flight-mechanics`): built in the cloud, waits for the user's look with `tools/try.sh s49d`, then "finish S49d" on the laptop. It is also the first trial of a step that goes from the cloud to the laptop.
2. **S64,** the values set again, sinking ground and a moving sea on by default (`step/s64-values`): built, waits for the user's look with `tools/try.sh s64`, then "finish S64".
3. **S64a,** hollows inland that sink for ever (`step/s64a-hollows`): the plan is approved. It is built once S64 is merged.
4. **S65,** the review that ends M4f (`step/s65-m4f-review`): a draft, to be brought up to date and approved once the three are merged.

Their plans were written before 2026-12-29 and name the `executor`, a fresh reader, `checks.md` and, as reviews, `/code-review`. What the skill `step` says now takes the place of that; what a plan says about the program stays.

## Not yet checked

- S63a: the user's run in the app (2026-12-26, judged right) had 19 pictures from 450 kyr on, so it probably ended before the marshes show; the picture beside it had both coasts, and `out/worlds/` has the two worlds. Marshes on cells of 50 m or less, and over more than 500 kyr. The rounding term of the ledger's outputs in a step where marshes keep something and deltas nothing: no test sees its condition.
- S49c: the flight on another graphics card or screen, with a sea that moves (tests and the picture check cover it, nobody has flown there), and without room for finer ground on the GPU (a check, not a flight). The user has not flown over a 4096² world. The pause while the window has no focus, and a page or a new map that ends a flight, have no check of their own.
- S63: nobody has watched a moving coast from low down with finer ground; the user's run (2026-12-26, judged right) drew none. The user did not say whether they saw a full cycle in both 2D and 3D. The frame times are from before the clean-up of the code.
- UI 1 to UI 8: the user ran the whole app and approved it (2026-12-26), without a word on single points. Open is the drainage area in 3D from afar on a 4096 x 4096 map, which is fine speckle and may flicker while the view turns.
- UI 1 to UI 8, not tried: a display with a scale other than 1, and a keyboard layout other than this laptop's.

S59 closed the last three entries before these: S58's look on other worlds is judged right by the user, its measurements are under Known limits, and the time that the faster checks take stands in the records of S58 and S59 in `HISTORY.md` (two steps, too few to say how much they save).

The M4d check-up closed the entries of S45 to S47c.

## Elsewhere

- **Known limits:** `docs/known-limits.md`
- **Open questions:** `docs/open-questions.md`
- **What finished steps left for later ones:** `docs/step-notes.md`
- **What lies in `out/` on the laptop:** `docs/out-folder.md`
- **Conventions:** `docs/conventions.md`
- **The record of every step:** `HISTORY.md`
