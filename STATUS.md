# Status

Read this first after a break. Rewritten at the end of every step, and kept to a page or two.

## Where it stands

E1 and M0 to M4e are complete, M4d in part (S45 to S47c). In M4f, ground that sinks and a sea that moves, S60 to S64a are merged, so new worlds have both, and hollows inland don't sink. So are the new interface (UI 1 to UI 8) and flying (S49c), with loops, rolls and stalls (S49d) and a new plane made as a Blender script (S49f; the skill `model` says how to make the next one), and a fast jet to choose (S49e).

**The order** (the user, 2026-12-20; `PLAN.md`, decision log): the large scale first, in steps of about 1000 years. After M4e come ground that sinks and a sea level that changes (M4f, S60 to S65), then braided gravel beds (S47a; the user, 2026-12-25), then more kinds of rock, faults and granite bodies, then climate, snow and glaciers (M6, M7, M7b). Only M4f is drafted. M4d, the zoom into detail, is paused after S47c: S47b, S48, S49, S49b, S50 and S51 wait, and the detail is not frozen. S49c to S49f, flying and 3D models, were moved forward and are done.

## Next action

**S65,** the review that ends M4f (`step/s65-m4f-review`): a draft, whose scope the user agreed to on 2026-12-29. Merge `main` in, bring it up to date and put it to the user for approval. The worlds it reads are in `out/s64a/` on the laptop (`docs/out-folder.md`).

Its plan was written before 2026-12-29 and names the `executor`, a fresh reader, `checks.md` and, as reviews, `/code-review`. What the skill `step` says now takes the place of that; what the plan says about the program stays.

## Not yet checked

- S49e: nobody has flown the merged version, whose drawing is faster than in the one the user flew; only the speed changed since. A flight by a person over a 4096² world. Another graphics card.
- S49f: nobody has flown the merged version, with smooth edges for the plane alone; the user saw its picture. Another graphics card. That the drawn propeller turns has no check of its own.
- S64a: the user judged the filled hollow from a picture of seed 6; whether they saw it in 3D is not known. `check_uplift_map.py` has not run at 4096².
- S64: the app's memory and pictures a second on a 4096² world with the new default, and steps there later than 60 kyr. The speed-up's fixes after the reviews were tested, not reviewed again.
- S63a: the user's run in the app (2026-12-26, judged right) had 19 pictures from 450 kyr on, so it probably ended before the marshes show; the picture beside it had both coasts, and `out/worlds/` has the two worlds. Marshes on cells of 50 m or less, and over more than 500 kyr. The rounding term of the ledger's outputs in a step where marshes keep something and deltas nothing: no test sees its condition.
- S49c, S49d: the flight on another graphics card or screen, with a sea that moves (tests and the picture check cover it, nobody has flown there), and without room for finer ground on the GPU (a check, not a flight). The user has not flown over a 4096² world. The pause while the window has no focus, and a page or a new map that ends a flight, have no check of their own.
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
