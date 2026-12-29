# S49e plan: a fast jet beside the small plane

Planned 2026-12-29 (Claude Opus 5.6). Approved by the user the same day, at 900 km/h. The user, 2026-12-29: "I want to have two planes you can choose from. One is the one we already have, and another one would be kind of like a fighter jet that's much faster, so you can cross the map much faster."

## Goal

Before a flight you choose the small plane or a jet. The jet starts at 900 km/h, four times as fast, and reaches about 1,290 km/h with the motor full. It crosses the default map (51.2 km) in about 3.5 minutes at its starting speed, where the small plane takes 14. It looks like a fighter: a pointed nose, swept wings, one fin, grey. The keys are the same. The small plane flies exactly as today.

## Choices for the user

1. **How fast.** Recommended: 900 km/h at the start, 1,290 at full motor. The other one tried: 1,170 and 1,650, which crosses the map in 2 min 40 s at the start speed, but turns wider (a loop is 2.5 km high instead of 1.4) and leaves almost no room in the making of finer ground. The numbers stand together, so they can be changed after flying.
2. **How to choose.** Recommended: while "Fly" is lit, two small buttons under it, "small plane" and "jet"; the keys `1` and `2` do the same. The choice stays until the app is closed, and the small plane is the first one. No change of plane in the air: `Esc`, choose, click.

## Approach

- **One flight, two sets of numbers.** The rules in `core/flight.hpp` (THE FLIGHT, THE KEYS, THE STALL) stay. What belongs to a plane moves from constants into a struct, `PlaneKind`: mass, wing, drag, power or thrust, start motor and speed, start height, pull and push, roll rate. `Flight` says which kind it is.
- **The jet's numbers** are rounded from an F-16C: mass 12,000 kg (normal take-off 12,295), wing 27.87 m2 (300 ft2), thrust 76.3 kN without afterburner, the same at every speed (sources: aerospaceweb.org gives 79.2 kN for its engine, af.mil the size and the 9 g). Without a source, set so that it flies as wanted: drag 0.034 + 0.12 CL^2, which stands in for the drag near the speed of sound; 7 g for `S`; 140 degrees a second for `A` and `D`; motor 50 % at the start. The lift by angle stays the small plane's table.
- **Start height** 600 m above the ground instead of 300, also after a crash: at 250 m/s, 300 m are gone in little more than a second.
- **Shape:** about 15 m long and 10 m wide, made as a Blender script with the workflow of S49f, which the user approved the same day. S49f also owns the drawing of planes and the eye's distance; this step does not touch them.
- **Screen:** the line in flight stays. The help entry "fly", the key list, README and `--help` name both planes. Texts by Codex at the finish.
- No simulation code, config key, file format or snapshot changes.

**The trial** (`docs/plans/s49e-trial/`; today's code with the jet's numbers put in):

| | small plane | jet, 900 km/h | jet, 1,170 km/h |
|---|---|---|---|
| speed at the start, full motor (km/h) | 220, 246 | 903, 1,291 | 1,166, 1,651 |
| loop: seconds, height | 13, 161 m | 21, 1,419 m | 30, 2,552 m |
| roll | 4.9 s | 2.8 s | 2.8 s |
| turn, pulled hard | 28 deg/s | 15 deg/s | 11 deg/s |
| most tiles made a frame, mean of a flight (48 at most) | 22 | 34 | 45 |

The claim the plan rests on is that the ground stays sharp at this speed. It does: level flight, loops, rolls, pulled turns and changing keys, 14 s each, on generated maps of 512² and 1024² from up to two places, and three of these flights at 4096², drew no patch coarser than wanted. Some of the flights went below the ground, as the trial has no crash. An eroded world and frame times on the laptop's graphics card were not tried.

## Tests

- The small plane: every figure in `tests/test_flight.cpp` and `test_plane_shape.cpp` stays as it is.
- The jet: level speed at half and full motor from thrust = drag, worked out by hand; stall speed from weight = lift at the highest lift; a loop, a roll and a scripted 40 s against `stick_model.py` (the second version in Python) with the jet's numbers; without a key, bank, climb and motor stay; the same flight at 30, 60 and 144 frames a second.
- The jet's shape: closed, mirrored, faces outwards, size as given.
- `--smoke`: both buttons and both keys choose the plane; a crash brings back the same plane; the choice outlives a flight.
- `--frame-times`: a level flight and a loop of the jet.

## Done when

- `ctest` passes in `debug`, `release` and `tsan`, and `--smoke` passes.
- On the laptop at 1024² and 4096²: 95 % of the jet's frames take at most 33 ms in level flight and 42 ms in the loop (the limits of S49d), and no patch is coarser than wanted.
- The user has flown the jet and accepts how it feels and looks.

## Order

Built in the cloud on `step/s49e-jet`, independent of S64, S64a and S65: only `STATUS.md` and `HISTORY.md` will meet at the merge. The laptop is needed for the user's flight and for the finish.

## Out of scope

Sound, afterburner flame, weapons, a sonic boom, landing, changing planes in the air, more than two planes.

## Execute notes

- The second version is `s49e-trial/jet_model.py`: S49d's `stick_model.py` with the jet's numbers put in. Full motor level is 360.4 m/s (1,298 km/h) there and in the app; the trial's 1,291 was read before it had settled.
- The same flight at three frame rates is compared over 14 s with a loop, not over 40 s: S49d's script ends the jet far below its start, which says nothing more.
- The keys `1` and `2` are taken by the character typed, as `+` and `-` are, since `+` lies on the key "1" of a Swiss keyboard.
- S49f is merged into this branch (08d9462), so it goes into `main` first. The jet is `models/jet.py` (2,220 triangles); `apps/landmotun/plane_models.hpp` holds the model of each kind.
- `/code-review medium` (2026-12-29): `--frame-times` flew the jet's loop for 14 s of its 25, so its way down was not measured; fixed.
- The user flew it on 2026-12-29: "ok the turns feel a bit slow. And I like the camera", and "Also choosing the plane feels weird. Make it more intuitive". So:
  - **Turns.** `S` pulls 12 g instead of 7, the roll is 180 degrees a second instead of 140, the lift's drag 0.03 instead of 0.12 (the shape's 0.035), and without a key the jet carries up to 6 g, a bank of 80 degrees, instead of 2 g. A pulled half circle takes about 7 s; the loop is 1,005 m high and takes 15 s. Full motor level is 356.7 m/s (1,284 km/h). At a gentle bank the turn is as before, since there only speed and bank count.
  - **Down.** After round 2 the user said "for the jet most is much better now. Only when I press W its still slow to move". `W` pushed 7 g instead of 1.5 in round 3. The user then: "ok when I keep pressing W it does not go further than straight down. Sould'nt it be possible to do a reverse loop?" It was, but only from 2,250 m up. So `W` now pushes 12 g, as `S` pulls (with a lift coefficient of at least -1.05, `least_wanted_lift`): a reverse loop takes 17 s and 1,330 m of height. The jet now starts 1,500 m above the ground instead of 600, so that one fits in from the start. "no change it for both planes": the small plane's `W` pushes 3.8 g instead of 1.5, its reverse loop takes 13.5 s and 292 m, and it starts 450 m up instead of 300. This changes S49d's small plane, against the goal and the tests above, as the user asked; `stick_model.py` has the new numbers. They found choosing "much better" and the look "ok for now".
  - **Sharp ground.** With the final numbers a few frames of the pulled loop draw some ground one level coarser than wanted, because it is tighter than before: at worst 2.9 % of a frame, in 12 of 420 frames, in the mean of a flight at most 0.05 % (512² to 4096², two starts, eight flights each).
  - **No stall in the jet.** With 12 g it would stall within 2 s of a hard turn, which `/code-review medium` found. Its `S` now stops just below the stall (`PlaneKind::most_pulled_rad`), so `S` can't stall it. Only falling over at the top of a steep climb takes it past the stall for a moment, as the small plane without `S`; the line at the bottom says nothing then.
  - **Choosing.** Not two words under "Fly" but two cards beside it, with a picture of each plane drawn from its model, its name and its speed (`apps/landmotun/plane_choice.cpp`). `1` and `2` stay. The text at the mouse says which plane a click starts.
  - The table of the trial above has the numbers of before.
- The interface text is Claude's until Codex writes it at the finish.

- **The finish** (2026-12-29). The `reviewer` and Codex found eleven things that held up. Fixed: the line "stalled: let go of S" could show in the jet for a moment; `F` and `2` in one slow frame started the plane chosen before; the checks didn't see which plane is drawn, where the jet is after a crash, or whether "Fly" keeps the choice; a row "jet, W loop" in `--frame-times`; texts and comments. The texts are Codex's, put in with one correction ("S can't stall the jet" instead of "never stalls") and "no key held" for "keys up".
- **Frame times** (`docs/plans/s49e-results/`, 95 % of the frames, measured before S64a was merged in): at 1024² 28.7 ms in level flight (limit 33), 22.8 and 35.3 in the loops (42). At 4096² two runs gave 38.6 and 42.7 level, 39.0 and 44.8 in the loop, 41.8 and 50.4 in the reverse loop, so "Done when" wasn't met there until the next entry. No tile was coarser than wanted in these flights.
- **Faster, since the user chose "Make it faster first"** (2026-12-29). Nearly half of a frame's time went into looking for rivers: with cells of 12.5 m a pixel searched 49 cells or so, since the map's largest river could reach that far, and nearly all found none. A small texture now says for each block of 4 x 4 cells whether a river is near (NEARBY, `core/view3d.hpp`), and the picture is the same (`--check-shading`). On the laptop, median and 95 % of the frames in ms, by `speed/run.sh`:

  | 4096² | limit | before | now | now, again | without rivers |
  |---|---|---|---|---|---|
  | 61 m/s turning | 33 | 35.0, 46.5 | 18.7, 24.7 | 18.5, 23.5 | 13.5, 17.4 |
  | jet, level | 33 | 33.8, 39.2 | 18.0, 21.5 | 17.9, 22.2 | 12.7, 16.5 |
  | jet, loop | 42 | 6.0, 24.9 | 5.2, 13.1 | 5.5, 13.1 | 5.3, 12.3 |
  | jet, W loop | 42 | 12.2, 31.1 | 9.8, 18.7 | 9.9, 18.6 | 9.1, 17.8 |

  Every flight of both planes holds its limit at 4096² and at 1024² (jet level 25.5, turning at 61 m/s 30.1, one run), and none draws anything coarser. Only searching less near a river, by the size of the rivers there, is left; it wasn't needed. `/code-review medium` found nothing.
- **Over an eroded world** (512², 500,000 years, cloud, two starts, six flights each): sharp everywhere but in the loops from one start, where 24 and 25 of 420 frames drew at most 3.6 and 7.1 % one level coarser.

## Hand-over

**The user flew round 4 on 2026-12-29: "Yes flying is good now."** The look of both planes is "ok for now". What is left is the finish, once S49f is final and the laptop free.

**Round 4, 2026-12-29.** In both planes `W` pushes as hard as `S` pulls, and held it flies a reverse loop. So that one fits in, the small plane starts 450 m up and the jet 1,500 m. The rest is as before.

```bash open
exec build/release/bin/landmotun
```

**What to look at.** Press "Fly" (or `F`), click the jet's picture, then click the land.

1. In each plane, hold `W` right after the start: a reverse loop, down and round to where it began.
2. A short `W`: is it too strong now?
3. The higher starts: too high over the land?

**Still open:** `--check-shading` once on the laptop's own graphics card with the faster shader, and the user's yes to the merge.
