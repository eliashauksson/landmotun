# S49d plan: Loops, rolls and stalls in the small plane

Planned by: Claude Opus 5.6, 2026-12-27
Estimated time: building about 1 hour 30 minutes in two rounds, one session; checks and reviews about 2 hours; the user's own flying not counted (S49c: 2 hours 27 minutes and 2 hours 40 minutes)
Approved by user: 2026-12-27; not to be built yet, the user says when
Checked before approval: a fresh reader with only the plan and the code, 2026-12-27: 14 points, all of them changed the plan. The largest: five tests would have failed on right code or passed with their rule broken; after a steep bank the plane pulled itself up without a key; frame times in loops were not measured (they are now, and miss 33 ms at 4096² without the reserve too)

**Round 2 below replaces decision 1, THE KEYS and THE EYE IN FLIGHT, and most tests of the flight.**

## Goal

The plane of S49c gets three real controls: pitch, roll and a rudder (yaw). It can climb and dive at any angle, fly loops and rolls and fly upside down, as far as its speed carries it; pulled too hard when slow, it stalls. The picture tilts with it, and the ground stays sharp in loops. Only the flight, its camera and the reserve of detail tiles change: no simulation code, config key or file. The step: `IMPLEMENTATION.md`, "S49d". It is built on `main` at cd5ecf1, which has S49c and S63a.

## Decided at the start (user, 2026-12-26 and 27)

After the first choice the user flew a throwaway version of the model in the app, three times, and made the others in between.

1. **The model** is the middle one of three: real lift, drag and weight, but the keys ask for a load and a roll rate, and the plane finds the angle that gives them. Not S49c's (no loops), and not a full simulator with moments (without a key it sank 115 m in 40 s, and it reached 20 g with keys that are only on or off).
2. **The horizon tilts with the plane:** "yes the horizon should tilt". No switch.
3. **It can stall:** "Pull too hard when slow and it drops; let go of S and it flies again. No spin".
4. **Q and E are the rudder:** "Would feel more natural". So the motor moves to the up and down arrows. That was Claude's choice; the user was told and did not object.
5. **Without a key** bank, climb and motor stay as they are (S49c: "No user input makes no plane change"). The rudder goes back to the middle when it is let go. Where the wing cannot hold the climb, the nose drops and the bank stays: beyond about 60 degrees of bank (it would take more than 2 g), when too slow, and slowly upside down. The climb it then has is the one it keeps: levelled after a steep bank, it does not pull itself up (in the app that the user flew, it did, up to a bank of about 75 degrees).

A, D, W, S, the start, the crash, the end and the screen in flight stay as in S49c.

## Conventions touched

- **THE EYE, the free camera:** "a place, a compass heading and a pitch, with a level horizon" becomes a place and three axes. `EyeView` itself does not change, and the orbit camera's pictures stay the same bit for bit.
- **Flying:** THE FLIGHT and THE KEYS are written anew in `core/flight.hpp`. "Without a key bank, climb and motor stay as they are" is kept, with tolerances now (Tests, 4).
- **Detail tiles, FRAME** (`detail/tile_cache.hpp`): one more use for what is left of a frame's tiles.
- **Keys act in `handle_keys` only:** kept. The up and down arrows join the list of flight keys.
- **Every control and key explains itself:** `key_help()`, the help entry "fly", README's table, `--help`.
- **`--check-shading`:** its views do not change. **`--smoke`, `--frame-times`:** changed checks, two more rows.
- **Rules that exist twice, second definitions, config keys, snapshot version, pinned results:** none changes.

## Approach

**THE FLIGHT.** The plane is a point with a direction of flight and wings about it. Its nose stands off that direction by the angle of attack (up) and the slip (to the side). In SI units and radians, with `v` the speed (at least 1), `way` the unit direction of flight, `right` the unit vector to the right wing, `up = cross(right, way)`, `a` the angle of attack, `s` the slip, `m = 1100`, `g = 9.81`:

```
qS     = 0.5 * 1.225 * 16.2 * v^2
CL     = lift_at(a)                                      (table below)
CD     = 0.031 + 0.054 CL^2 + 0.17 |s| + 1.0 max(|a| - 0.28, 0)
thrust = motor * min(107000 / v, 3200)
nose   = cos(a) way + sin(a) up
acc    = (qS CL up + qS 0.31 s right - qS CD way + thrust nose) / m - g z
```

`lift_at`, linear between these points (angle: lift), and past them:

```
-0.09: -0.22   0: 0.25     0.09: 0.73  0.10: 0.83  0.12: 0.92  0.14: 1.02  0.16: 1.08  0.17: 1.13  0.19: 1.19
 0.21:  1.25   0.24: 1.35  0.26: 1.44  0.28: 1.47  0.30: 1.43  0.32: 1.38  0.34: 1.30  0.36: 1.15
a > 0.36:   (1 - f) * 1.15 + f * sin(2a),  f = min((a - 0.36) / 0.2, 1)
a < -0.09:  -min(lift_at(min(-0.096 - a, 0.36)), 1.1)
```

Sources: 0.031, 0.054 and the table are a Cessna 172's (FlightGear/UIUC `cessna172/linear.html`, CDo and CDK; JSBSim `c172x.xml`, table CLwbh without its hysteresis). Mass, wing and power are S49c's. **Without a source,** set so that it flies well: 0.17, 0.31, 1.0, the 3200 N, both ends of the table and everything under THE KEYS. The header says so.

**THE KEYS.** `pitch`, `roll`, `yaw` are 1, 0 or -1; two opposite keys are none.

```
climb = asin(way.z),  flat = max(cos(climb), 1e-6)
wanted load:  S 3.5,  W -1.5,  neither: flat * (flat + v (kept_climb - climb) / g) / u, held in -1 .. 2,
              with u = up.z, but at least 0.03 from 0 on its own side
needed CL = (wanted load * m g - thrust sin(a)) / qS
wanted angle:  the one below the stall that gives needed CL held in -0.9 .. 1.40;
               with S and needed CL > 1.47: 0.40, THE STALL
da/dt    = (wanted angle - a) / 0.25
ds/dt    = (yaw * 14 degrees - s) / 0.35
wanted roll rate = roll * 75 degrees/s * clamp(v / 61, 0.25, 1.3)
droll/dt = (wanted roll rate - roll) / 0.15
dmotor/dt = 0.25 a second, from 0 to 1
```

The wings turn with the rate `cross(way, acc) / v + (roll + k) way`. The first part carries them round with the path. With no roll key and `flat > 0.2`, `k = h sin(climb)`, which keeps the bank while the path turns; `h = (way.x acc.y - way.y acc.x) / (v flat^2)` is the turn of the heading, anticlockwise from above. Else `k = 0`. (By hand: a bank of a turning, climbing plane changes by the roll rate plus the clockwise turn times sin(climb); `k` cancels that.)

`kept_climb` is the climb when the pitch key was let go. It stays the same within a step. After every step it is set to the new climb if a pitch key is held, or `|up.z| < 0.2` (on its side), or without a pitch key the wanted load was held at -1 or 2 at the half step (too steep a bank), or `|needed CL| > 1.40` there (too slow), or `cos(climb) < 0.2` (near the vertical).

**The step** is the midpoint rule: the rates at the start give the state half a step on, and the rates there move the plane by the whole step. The place moves with the mean of the old and the new velocity; `right` is turned about the rate's axis by its angle, then made square to `way`. The speed is at least 0.5. Steps are at most 1/120 s, as today.

**THE EYE IN FLIGHT.** `eye_way` turns towards `way` by the shortest way, at most 90 degrees a second. `eye_up` is carried along by that turn, then rolls towards the wings' `up` seen along `eye_way`, by `1 - exp(-dt / 0.2)` of what is missing and at most 4 rad/s; where `up` lies within 0.05 of `eye_way`, it stays. The eye is 52 m behind the plane and 7.3 m over its line of flight, as today, both along these axes as drawn.

**As drawn.** Heights are exaggerated, so a direction `d` is drawn as `normalize(d.x, d.y, e d.z)`. The axes that belong to it are carried by the shortest turn from `d` to its drawn direction. This keeps the angles between them right, is continuous through the vertical, and leaves a level turn's bank as it is. The plane's nose then stands `a` and `s` off the drawn direction.

**The reserve ahead.** In a loop the picture turns by up to 90 degrees a second. A frame's spare tiles today go to a view 1.25 times as large, so the ground comes back into the picture without its tiles. Now what is left after that goes to the view the eye will have **1.5 seconds later if the same keys stay held**: a copy of the plane is flown on by that time. It never takes the place of a tile that the present view or its margin uses.

### What was tried

Scripts, results and the app that was flown are in `out/s49d/` on the user's computer (not committed). The scripts, the tables and the app's patch are also in `docs/plans/s49d-trial/`, in the same folders, so `out/s49d/check/...` below is `docs/plans/s49d-trial/check/...` there. The app is 107476b with `trial-app.patch` (`patch -p0`), and the shell scripts expect it, built, as `app/` beside them. `check/flight_mid.cpp` is this model with the midpoint step, as throwaway code; `check/flight_model.py` is the same model written a second time in Python from its description, with its own steps (Runge-Kutta of 4th order).

1. **The flight.** Both agree: after 40 s with a loop, a roll, turns and a push they end less than 1 m apart, 2.1 km away. A climbing turn showed a mistake in both, a wrong sign of `k`, which let the bank grow from 37 to 65 degrees; it is corrected there and in the trial app, where the user's first two flights still had it. A loop with S held from cruising speed, the motor raised for the first second, comes round in 13.3 s, 165 m high at the top, slowest 17 m/s, at most 3.75 g. From 180 km/h it does not come round: it stalls. A roll takes 4.8 s and costs 39 m. 20 random pilots of 60 s stay between -1.6 and 3.8 g.
2. **Frame rates.** With the trial app's simple step the 40 s ended 54 m from the exact flight at 60 frames a second, 39 m at 144. With the midpoint step: 0.7 m at 30 and 60 and 6.2 m at 144. The rest comes from the rules that switch between two steps (`kept_climb`), not from the step's form.
3. **Sharpness** (`sharp/`; the tiles alone, 1920 x 1200, heights 2x, 30 frames a second, 14 s; share of the wanted patches drawn coarser, worst frame, and frames of 420 with any):

   | flight | cells | today | reserve 1 s | reserve 1.5 s |
   |---|---|---|---|---|
   | loop from 300 m | 512² | 89 %, 103 | 17 %, 31 | 0 %, 0 |
   | loop from 60 m | 512² | 96 %, 80 | 13 %, 27 | 2 %, 4 |
   | loop from 60 m | 1024² | 95 %, 80 | 5 %, 22 | 5 %, 5 |
   | half roll, then pulled through to the ground | 512² | 32 %, 60 | 10 %, 42 | 14 %, 37 |
   | other keys every 0.7 s | 512², 1024² | 0 % | 0 % | 0 % |

   Rolls and steep pulled turns were sharp without it. With the reserve, what is still coarser is so by one level, where it was up to four. At 4096² the loop from 300 m had 7 % and 16 frames, and none with a reserve of 1 s; 1.5 s was not tried there. The reserve makes one or two tiles more a frame in loops, up to five with changing keys; choosing them takes 0.4 to 2.3 ms on a busy computer.
4. **On screen.** The trial app flew a loop and a roll by real key presses, unseen; the pictures (`trial-sheet.jpg`) show the plane from behind throughout. With heights at 2x a loop shows only sky for about half its time.

5. **Frame times** (`times-*.txt`, `spread-*.txt`; the trial app with the reserve, alone on the computer; 95 % of the frames took at most, in ms, two runs where there are two numbers):

   | row | 1024² without the reserve | with it | 4096² without the reserve | with it |
   |---|---|---|---|---|
   | the four of S49c, the slowest | 25.9 | 29.0 | 31.2 | 31.5 |
   | loop | 34.4, 36.3 | 39.1, 33.4 | 36.6, 36.9 | 35.6, 35.8 |
   | roll, pull | 36.9, 31.2 | 35.2, 29.1 | 38.2, 38.0 | 39.3, 39.6 |

   With the reserve no frame of any row lost detail; without it up to 72 of the loop's 420 did. The median of the loop and the roll is 17 to 25 ms. So loops miss the milestone's 30 frames a second in their worst moments, without the reserve as well. At 4096² the slow frames spend 28 to 32 ms on drawing and 8 to 10 on tiles, probably as the ground then fills the picture. **Accepted with this plan:** loops and rolls may take up to 42 ms in 95 % of the frames; level flight and turns keep to 33. Drawing faster is not part of this step (S50 collects the frame rates).

### Alternatives dropped

- **A full simulator** (moments, moving control surfaces): see decision 1. Its extra is a plane that swings and has to be trimmed, which keys can't do well.
- **Tiles for all around the plane:** needs 11,224, the cache holds 4,096, and up to 19 % stayed coarser.
- **Fewer tiles a frame for the reserve, or a longer lead** (24 or 16 a frame, 1.5 or 2.5 s): at 4096² the 95 % stay at 35 to 39 ms, and at 1024² 16 to 23 frames of a loop lose detail again.
- **A fixed step with a remainder:** the same at every frame rate, but the plane then stutters or needs a second state to draw between two steps.
- **Four limits kept from S49c** (bank, climb up and down, climb by speed): the stall and the weight do their work.

## Steps

Round 1 is steps 1 to 4, then **the user flies it**. Round 2 is steps 5 and 6. The `executor` builds both; the main session writes the documents (step 7).

### 1. The free camera: `src/core/view3d.hpp/.cpp`

```cpp
// A level horizon: heading clockwise from north, pitch above the horizontal, -90 .. 90.
CameraBasis level_axes(double heading_deg, double pitch_deg);  // today's formulas, moved
struct FreeCamera {
    vec3 eye;  // z is a drawn height
    CameraBasis axes = level_axes(0.0, 0.0);
};
```

`EyeView(const FreeCamera&)` copies the axes. The callers that have angles (`frame_times.cpp`, `shading_scenes.cpp`, `test_view3d.cpp`, `test_detail_cache.cpp`) call `level_axes`.

### 2. The flight: `src/core/flight.hpp/.cpp`, `plane_shape.cpp`

```cpp
struct Flight {
    vec3 at;                             // true metres
    double speed_m_s = cruise_speed_m_s;
    vec3 way{0.0, 1.0, 0.0};             // unit: the direction of flight
    vec3 right{1.0, 0.0, 0.0};           // unit, square to way: to the right wing
    double alpha_rad = 0.0;              // the nose above way
    double slip_rad = 0.0;               // the nose to the right of way
    double roll_rad_s = 0.0;
    double kept_climb_rad = 0.0;
    double motor = motor_at_start;
    vec3 eye_way{0.0, 1.0, 0.0};         // THE EYE IN FLIGHT
    vec3 eye_up{0.0, 0.0, 1.0};
};
struct HeldKeys { bool left, right, down, up, more, less, nose_left, nose_right; };  // all false
double climb_rad(const Flight&);    // -pi/2 .. pi/2
double heading_rad(const Flight&);  // of way, -pi .. pi
double bank_rad(const Flight&);     // atan2(-right.z, up.z): to the right above 0, -pi .. pi
double load_g(const Flight&);       // lift / weight
bool stalled(const Flight&);        // alpha_rad > stall_angle_rad
double lift_at(double alpha_rad);
CameraBasis drawn_attitude(const Flight&, double exaggeration);  // forward is the nose
// chase_camera of the plane flown on by reserve_ahead_s = 1.5 with these keys held, without ground.
FreeCamera camera_ahead(const Flight&, HeldKeys, double exaggeration);
```

- `start_flight`, `fly`, `chase_camera`, `place_ahead`, `TrueGround` and `ahead_m` keep their signatures and meaning. `start_flight` sets the angle of attack that carries the plane level at 61 m/s. `line_of_flight` goes; `plane_vertices` uses `drawn_attitude`.
- `stall_angle_rad = 0.28`, the table's highest lift, also in the drag above.
- S49c's constants for limits and rates go. The new ones stand at the top of the header, those that decide the feel together, with THE FLIGHT, THE KEYS, THE STALL and THE EYE IN FLIGHT as above.
- The angle for a wanted lift is read from the table the other way round between -0.22 and 1.40, not searched for; below that it is `-0.096 - (angle for -CL)`.

### 3. The reserve ahead: `src/detail/tile_cache.hpp/.cpp`, `src/render/terrain_view.hpp/.cpp`

- `DetailFrame TileCache::frame(const DetailSource*, const DetailView& view, const DetailView* ahead = nullptr)`. In FRAME, after today's step 4: if no needed tile is missing and tiles are left of the count, it makes the missing needed tiles of `ahead`, in its order. The tiles of the view and of its margin are held by then. The comment says so, and that of `most_bounds` counts three views.
- `DetailStats` gets `ahead_needed`: the tiles that the view ahead needs, 0 without one or when nothing is left for it.
- `TerrainRenderer::draw` gets a last parameter `const EyeView* ahead = nullptr` and makes its `DetailView` as it makes the first.

### 4. The app: `view_input.cpp`, `flight_view.hpp/.cpp`, `main.cpp`, `settings_help.cpp`, `smoke*`

- Keys: Q `nose_left`, E `nose_right`, up arrow `more`, down arrow `less`.
- `FlightView` gets `std::optional<lm::FreeCamera> ahead`. While flying and not paused it is `camera_ahead` with the held keys, seated on the ground by the function that seats the eye (`place_eye`, split). It is empty when paused, after a crash and outside a flight. `draw_view` hands it to `terrain.draw`.
- The line: while `stalled(plane)`, `stalled: let go of S   ` stands before `motor`, as `paused   ` does.
- Everything that read `bank_rad`, `climb_rad` and `heading_rad` as fields calls the functions. `smoke_flight_checks.cpp:498` writes the heading: it starts a flight with it instead (`start_flight`) and keeps the motor it sets.
- `key_help()`: `in flight: A, D` "roll left or right", `in flight: W, S` "push the nose down or pull it up", `in flight: Q, E` "swing the nose left or right (rudder)", `in flight: up, down arrow` "more or less motor power". README's table gets the same lines at once, as `tests/test_settings_help.cpp` compares them. The help entry "fly" gets simple text; Codex writes the final wording.
- `check_fly_steering`: `SteeringKey::value` becomes a function of the plane. D, A: bank; W, S: climb; E, Q: slip; up, down arrow: motor. When a key is let go it waits until roll rate and slip are below `settled_rad`, and for W and S until the climb is within 0.1 degree of `kept_climb_rad`, before it checks that nothing changes; `flight_changed` allows 0.2 degree in bank and climb. `not_at_start` checks the new fields.
- New in `smoke_flight_checks.cpp`, `check_fly_tilt`: D held to a bank of 45 degrees and let go; 60 frames later the eye's `right` is within 1 degree of the plane's as drawn (its up is not: the nose stands off the path), `views.drawn.detail.ahead_needed` is above 0 in some frame, and 0 in every frame after `Esc`, and the arrows have moved no focus in the interface (`ImGuiIO::NavVisible` is false in flight and after `Esc`). Then a plane set to 32 m/s without motor, 300 m up, with S held: the line says "stalled" within 5 s, and no longer 1 s after S is let go.

**Then the user flies** (loops, rolls, a stall, the rudder, upside down without keys).

### 5. `--frame-times`: `frame_times.cpp`

The four rows in flight stay and get the reserve too, as the app has it: the camera of the same way 1.5 s later. Two more are flown by `fly`, `chase_camera` and `camera_ahead`, 14 s each, heading 35 degrees from the middle of the map: "loop" (S held, full motor, from 300 m) and "roll, pull" (D for 2.4 s, then S, motor 30 %, from 700 m). The heading of the table no longer gives one number of frames; each row prints its own. `Stage::draw` takes the eye ahead.

### 6. What the reviews and the user's flight change

### 7. Documents and pictures (main session)

- Interface text and README (features, keys, "Flying", limits, frame times) with the skill `write-docs`. Its limits say: no spin, not a flight simulator.
- `docs/images/flying.jpg` is retaken at the same place and moment, now with the tilted horizon; `docs/images/README.md` says how.
- `docs/conventions.md` (the entries above), `PLAN.md` decision log (decisions 1 to 5), `IMPLEMENTATION.md` S49d (no longer a draft, what was decided), `STATUS.md` (known limits), `HISTORY.md`.

## Numerics

- True metres, m/s, radians; only `chase_camera` and `drawn_attitude` see the exaggeration.
- `way`, `right`, `eye_way`, `eye_up` stay unit vectors, and square where they are to be, to 1e-12 at any length of flight.
- No division by zero: `v >= 1`, `flat >= 1e-6`, `|u| >= 0.03`; straight up and down, at rest and upside down.
- Bit for bit the same: every picture of an orbit camera, and of a free camera with `level_axes`. With `ahead` null, `TileCache::frame` does what it does today.
- No simulation code changes; the second definitions are not concerned.

## Tests

Expected values come from `out/s49d/check/flight_model.py`, `more.py` and `steady.py` (the Python model; quoted in the tests as such), from published tables or by hand; never from the new C++ code. Flights are at 60 frames a second from `start_flight` unless said. Where a test starts on a slope, a helper of the test file sets all that belongs to it: `way`, `right`, `kept_climb_rad`, `eye_way` and `eye_up` (square to them). `tests/test_flight.cpp`:

| # | What | Expected | Broken on purpose |
|---|---|---|---|
| 1 | `lift_at` at the table's angles, between two, at 0.60 and at -0.186 | the table; at 0.15 1.05; sin(1.2) = 0.9320; -0.73 (all by hand) | one value of the table; the two ends left out |
| 2 | Steady speeds after 200 s: motor 0.5, 0.75, 1.0 level; 0.75 at -5 and -10 degrees; 1.0 at 4 and 6 | 51.18, 61.02, 68.23; 77.90, 93.07; 55.89, 49.91 m/s, to 0.05; the slope to 0.01 degree | the lift's drag left out; the weight's part along the path left out |
| 3 | D, A for 0.5 s, then 1 s without; S, W for 0.5 s, then 5 s without | bank ±37.49 to 0.1; climb 6.57 and -6.47 to 0.1 | each sign; `kept_climb` not set |
| 4 | Without a key, 35 s more: after 0.5 s of D, A, S and W and 5 s without, and after a climbing turn (motor 1.0, S 0.5 s, D 0.5 s, 5 s without) | bank and climb within 0.1 degree of those at the start of the 35 s; the motor equal; the climbing turn at 37.18 and 6.58 to 0.1 | `k` left out (41.7 in the climbing turn), and `k` with the other sign; the feedback of `kept_climb` left out |
| 4b | A steep bank: D 0.95 s, 8 s without, A until the bank is below 11.5 degrees, 1 s and 10 s more without | climb -22.9 to 0.3 before A; -22.4 and -23.0 to 0.5 after | `kept_climb` not set where the load is held (it climbs back to 0) |
| 5 | A banked turn: after D 0.5 s and 1 s, the heading's change in 5 s | 35.68 degrees to 0.1 (by hand g tan(bank) / v gives 35.58) | the load not divided by `u` |
| 6 | A loop: up arrow 1 s, then S until the path has turned by 360 degrees | 13.26 s to 0.1; top 164.96 m to 0.5; slowest 17.06 m/s to 0.1; most load 3.75 to 0.03 | the pull at 3.0 g; the stall at 1.40 |
| 7 | From 50 m/s, motor 0.5, up arrow and S for 14 s | never steeper than 60 degrees (Python: 49.5): it does not come round | the stall left out |
| 8 | A roll: D held at full motor until 360 degrees | 4.77 s to 0.05; 38.9 m lower to 1 | the roll's time constant left out; the roll rate not scaled with the speed |
| 9 | The stall: 32 m/s, no motor, S for 10 s; then no key | `stalled`; 58.4 m lower to 1; not stalled 0.3 s later; 5 s later 40.9 m/s to 0.2 | the angle 0.40 left out (17 m lower); the drag past the stall left out (32 m lower) |
| 10 | The rudder: E for 3 s, then 3 s without; Q the same mirrored | slip 14.0 to 0.05, heading 6.15 to 0.1, 57.76 m/s to 0.05; then slip 0 to 0.01 | the sign; the side force left out; the slip's drag left out |
| 11 | A scripted 40 s at 30, 60 and 144 frames a second (below) | at 14 s (0, 235.79, 1996.55) to 0.5 m; at 40 s (427.3, 2096.1, 1677.0) to 10 m and 82.71 m/s to 0.1 | the step without its midpoint (2 m off at 10 s) |
| 12 | 20 random pilots of 60 s, fixed seeds, keys changed every 0.1 to 3 s | load within -1.8 .. 4.0 (Python: -1.61 .. 3.84); all values finite; the unit vectors to 1e-12 | the pull at 4.5 g; `right` not made square |
| 13 | Two opposite keys; the motor's keys; crashes; `place_ahead` | as S49c's tests, the dives on a slope of -40 degrees; opposite keys leave bank, slip and motor equal and the climb within 0.01 degree (the start is not exactly in balance: 0.0012 in the trial) | as there |
| 14 | `chase_camera` at exaggeration 1, 2, 20, climbs -80 to 80 | looks along the drawn way; the plane at (0, -0.339) on screen: 7.3 / 52 / tan(22.5°); at 10 degrees and 2x 19.43 degrees up, by hand | the true climb used |
| 15 | The picture tilts: 2 s after D 0.5 s both wing tips are at the same height on screen; after D 2.4 s and 2 s the eye's up points down | to 1e-3; `up.z < 0` | `eye_up` held at the horizon |
| 16 | The eye when the plane falls over: 80 degrees up, no motor, no keys, 12 s | the path turns at more than 300 degrees a second (Python: 367), `eye_way` at more than 89 and at most 90.1 | the limit left out |
| 16b | `camera_ahead` in a loop, a roll and level | the same as `chase_camera` of a plane flown on by 1.5 s with the same keys, to 1e-9 | 1.0 s; the keys left out |
| 17 | `drawn_attitude`, level north, alpha 0.2, slip 0.1, at 1 and 2x | nose (0.0998, 0.9752, 0.1977), by hand | the signs of both angles |

Script of 11, from 2000 m: up arrow 0 to 1 s, S 1 to 14, D 16 to 21, A 26 to 26.5, S 28 to 30, W 34 to 35.

S49c's tests of what is gone are removed: the tightest turn, the bank easing into its limit, the nose dropping before it is too slow, and the mean of old and new bank in a step. `tests/test_plane_shape.cpp`: the banked plane sets `right` in place of `bank_rad`, and the eye in the plane (line 68) is a `FreeCamera` at the plane's drawn place in place of `line_of_flight`; its figures stay. `tests/test_view3d.cpp`: as today, through `level_axes`.

`tests/test_detail_cache.cpp`, on its existing world:

| # | What | Expected | Broken on purpose |
|---|---|---|---|
| 18 | A settled view with `ahead` turned by 180 degrees, until no frame makes a tile; then that view | nothing missing in its first frame; without `ahead`, some are | `ahead` ignored |
| 19 | The same with a cache just large enough for the first view | the first view stays settled in every frame | the tiles of the view not spared |
| 20 | From an empty cache, each frame with `ahead`, until none makes a tile | at most `tiles_per_frame` made in every frame, the one that goes over from the margin to `ahead` too, and that frame makes tiles for both; the drawn patches equal those without `ahead`; `ahead_needed` 0 without it | the count started anew for `ahead` |

## Done when

- `debug`, `release` and `tsan` build without warnings and pass in full.
- `python3 tools/python/run_hidden.py build/release/bin/landmotun --smoke` and `--check-shading` pass.
- `--frame-times` (behind the user's windows, alone): at 1024² and 4096² 95 % of the frames take at most 33 ms in S49c's four rows and 42 ms in "loop" and "roll, pull", and no frame of any row loses detail.
- The flights of `out/s49d/sharp/flight5.cpp`, run by the main session on the finished code with the reserve, are no coarser than in "What was tried".
- The user has flown it.

## Risks

- **Loops stutter** on a large map (the user has not flown over 4096² yet). Then the choice is the user's: accept it, or a step that draws faster. The reserve is not the cause.
- **It feels different from the trial,** as the step is more exact and the plane no longer pulls itself up after a steep bank. The user flies it after round 1; the numbers of the feel stand together.
- **After S or W is let go the nose swings on by up to 3 degrees and comes back** within 5 s. It was so in the trial. If it bothers, 0.25 s and the feedback are the numbers to change.
- **Someone gets sick of the tilting picture.** Decided; a switch would be a change of its own.

## Out of scope

Spins, wind, flaps, trim, sound, landing, a mouse or joystick, a switch for the horizon, a cockpit, load or attitude in the line, more tiles in the cache, other keys for A, D, W and S.

## Execute notes

**Round 1 (steps 1 to 4), built in the cloud on 2026-12-28.** `out/s49d/` of the plan's text is now `docs/plans/s49d-trial/`. What came out differently or was added:

- **`--smoke`: steering is two checks,** "steering in flight" (D, A, W, S) and "the rudder and the motor in flight" (E, Q, the arrows). Eight keys in one check took 75 s in the cloud, which draws a few frames a second, and a check may take 60. The limit and every rule stayed; the halves took 45 and 38 s there.
- After W and S that check waits until the climb was within 0.1 degree of the kept one for 10 frames in a row, as the climb also starts there and swings past.
- `check_fly_tilt` waits for a second in the air in place of 60 frames, so that it also holds on a fast screen, and for tiles needed by the view ahead before it goes on. It looks at the interface's focus before the mouse moves, which hides it.
- Test 20 makes 11 tiles a frame: with 10 no frame made tiles for both views.
- Not in the plan: an eye that looks exactly against the flight turns over the top, and `way` stays if the speed is exactly 0.
- One test more than planned, that nothing divides by zero straight up and down, at rest and upside down. It passed with each guard left out, so it was strengthened: a plane exactly on its side with a kept climb of -g / v (0 / 0 without the least `u`), and a slow fall against `flight_model.py` (climb -62.971, without the least speed -62.978).
- **Broken on purpose:** 48 rules in the unit tests and 9 in `--smoke`, all caught in the end. Missed at first: the eye against the flight (16b), the two guards above, and the interface's focus.
- **Sharpness on the finished code,** measured in the cloud with `docs/plans/s49d-trial/sharp/flight6.cpp` (the trial's `flight5.cpp` with `camera_ahead` and `TileCache::frame`; all figures in `finished.csv` beside it). The 512² world was made anew, the default map at 500 kyr. Worst frame, and frames of 420 with any patch drawn coarser:

  | flight | cells | without the reserve | with it | the trial, 1.5 s |
  |---|---|---|---|---|
  | loop from 300 m | 512² | 90 %, 103 | 0 %, 0 | 0 %, 0 |
  | loop from 60 m | 512² | 95 %, 80 | 5.4 %, 5 | 2 %, 4 |
  | loop from 60 m | 1024² | 94 %, 79 | 6.0 %, 4 | 5 %, 5 |
  | half roll, then pulled through to the ground | 512² | 32 %, 60 | 12.6 %, 41 | 14 %, 37 |
  | other keys every 0.7 s | 512², 1024² | 0 % | 0 % | 0 % |

  So "no coarser than in the trial" is met but for a frame or four and 1 to 3 % of the patches, always by one level. The flights are not the same to the metre: the step is more exact than the trial app's. The user judges it in the air.
- `level_axes` has today's formulas word for word, and `EyeView` of an orbit camera did not change.

## Round 2: a stick, as flight simulators have it

**Approved by the user, 2026-12-28.**

Planned by: Claude Opus 5.6, 2026-12-28
Estimated time: building about 45 minutes, checks in the cloud about 30 (round 1: 66 and 15); the user's flight not counted; the finish on the laptop about 2 hours as planned at the top

**Why:** the user after the first flight, 2026-12-28: "it feels a bit off", then: "I want you to look at flight simulators how they handle flying and take those controls." The user then flew a throwaway app with three ways of steering and chose: "I like 2 the most".

**Goal:** the keys move a stick, the stick turns the plane's nose, the path follows the nose, and let go, the nose stays where it is. The picture follows the nose. Only THE KEYS, THE EYE IN FLIGHT and what belongs to them change. This round replaces those two parts of the plan above, its decision 1 and its tests 3 to 12, 15, 16 and "straight up and down"; everything else of it holds.

**Checked before approval:** a fresh reader with only the plan and the code, 2026-12-28, who also built it as a throwaway: 12 points. Changed: two tests that right code would have failed, four rules that no test covered, two guards and a condition that did nothing (dropped), and what the picture shows at heights 2x.

**Decisions:** 1 becomes "a stick with help" (the user, 2026-12-28). 2 to 5 stay: the horizon tilts, stalls and no spin, `Q` and `E` for the rudder, and bank, climb and motor stay without a key. A banked plane turns, as a real one does (asked by the user, answered with the figures of the trial). The keys stay the same.

### What simulators do

| Program | What a key does | When it is let go | Help |
|---|---|---|---|
| FlightGear (`keyboard.xml`, `controls.nas` of fgdata, branch next; read) | Arrows or number pad move elevator and ailerons by 0.05 of their way a press, repeated while held | The control stays where it is; `5` puts all in the middle | Trim on Home and End; rudder with the ailerons by a switch |
| Microsoft Flight Simulator (an old handbook at flightsimbooks.com, read) | Number pad 8, 2, 4, 6; rudder 0 and Enter | `5` puts ailerons and rudder in the middle | Not stated there |
| GeoFS (instructions, read) | Arrows tilt and roll | Enter "recenter keyboard control input" | Roll is "mixed with yaw by default" |
| War Thunder (wiki, axis settings, read) | A key stands for a control's axis | "releasing the corresponding button will immediately return the axis value to neutral", unless set otherwise | An "instructor" trims, so that the plane keeps its path when let go, and keeps it out of stalls (only from a search engine's summary of its old wiki; the page could not be read) |
| X-Plane (manual, read) | Flying by keys is called "cumbersome and unrealistic" | Not stated | Without a rudder axis it "will attempt to stabilize it for you" |

Common to all: **a key moves a control, the control turns the plane's nose, and the path follows the nose.** Round 1 asks for a load instead, so the path is steered and the nose has to hurry ahead.

**A likely reason for "a bit off":** NASA TM-86795 (Berry, "A Flightpath Overshoot Flying Qualities Metric for the Landing Task", read) compared pilots' ratings with how far the path runs on after the stick is let go: 77 % of the ratings lay within one point of what that alone predicts. "If the aircraft significantly overshoots the flightpath angle that the pilot sees when he releases the controls, it is difficult for him to anticipate the response." It is about landings of large aircraft, so it is a hint, not a proof.

### What was tried

`docs/plans/s49d-trial/stick/`: `trial-app.patch` (on a61b0e7), `compare.cpp` and `compare.sh`, `results.txt`. The same presses, 60 frames a second, from level flight at 61 m/s:

| | 1: round 1 | 2: a stick, with help | 3: a stick, without help |
|---|---|---|---|
| `S` for 1 s: the picture's angle when let go, 0.5 s, 2 s and 4 s later | 17.8, 22.0, 18.4, 17.5 | 18.3, 23.7, 23.9, 25.0 | 20.5, 21.7, 19.6, 16.5 |
| `S` for 0.3 s: highest within a second, after 5 s | 5.7, 2.8 | 5.4, 5.7 | 6.2, 3.6 |
| `D` for 0.1 s: bank | 7.5 | 1.6 | 1.6 |
| Turn at about 45 degrees of bank, 40 s without a key: height | -1 m (at 52.5) | 0 m | -555 m |
| Loop from 61 m/s | 13.3 s | 13.2 s | 17.0 s |
| 300 random pilots: load | -1.7 to 3.8 g | -1.7 to 4.2 g | -11.9 to 22.0 g |
| A simulated pilot who holds a climb by keys: off by | 1.4 degrees | 3.8 degrees | 3.5 degrees |

**Way 2, chosen.** A key moves a stick to its end in 0.30 s, and let go it is back in 0.08 s, so that a tap is a small correction. The stick turns the nose, at most 45 degrees a second and 3.8 g. Let go, the nose stops and stays, and the path comes up to it and is kept. The help is that of War Thunder's instructor: rudder in turns, height kept in turns up to 60 degrees of bank, no stall without `S`. The picture looks along the nose, not along the path, so it answers at once.

**Way 3** is the plain simulator: a Cessna 172's pitching moments (FlightGear/UIUC `linear.html`) and no help. Let go, the nose goes back to the angle that it is trimmed for. In a turn `S` has to be tapped all the time.

**Against way 2:** the simulated pilot, whose habits were set for round 1, holds a climb less exactly with it.

### THE KEYS, new

Everything that the user flew keeps its number. `sense` of two opposite keys is 0. `climb`, `h`, `acc`, `way`, `up`, `qS`, `v` as in round 1; `flat = cos(climb)`. The least `flat` and the least `u` of round 1 go: they change nothing any more.

```
THE STICK has three parts, pitch, roll and yaw, each from -1 to 1. While a key is held its part goes
to the key's end, the whole way from the middle in 0.30 s; without a key it goes back to the middle,
the whole way in 0.08 s. On the other side of the middle it first goes back, as fast as without a key,
and uses what is left of the time for the way out.

path_up  = (cross(way, acc) / v) . right                     how fast the path turns up
h        = the turn of the heading as in round 1; 0 where flat <= 0.2
turning  = h * right.z                                       the nose stays as high while it turns
u2       = up.z, but at least 0.2 from 0 on its own side

level angle:  the angle that keeps the climb as it is now. load = flat^2 / up.z, held in -1 .. 2;
              needed CL = (load * m g - thrust sin(a)) / qS; the angle below the stall that gives it,
              held in -0.9 .. 1.40. OUT OF REACH if the load was held or |needed CL| > 1.40

wanted nose rate
  stick off the middle:   turning + stick * min(45 degrees/s, n g / v),  n = 3.8 - 1 pulling, 1 + 1.5 pushing
  stick in the middle:    turning + (level angle + (kept_climb - climb) / u2 - a) / 0.25
  held within             path_up + (lowest - a) / 0.20  ..  path_up + (highest - a) / 0.20
highest = the angle for CL = 3.8 m g / qS, if that is at most 1.40; else 0.40 while S is held and the
          stick pulls (THE STALL), else 0.24
lowest  = the angle for CL = max(-1.5 m g / qS, -0.9). Both without the thrust's part

dnose/dt = (wanted nose rate - nose) / 0.07
da/dt    = nose - path_up
droll/dt = (stick roll * 75 degrees/s * clamp(v / 61, 0.25, 1.3) - roll) / 0.10
ds/dt    = (stick yaw * 14 degrees - s) / 0.35
dmotor/dt as in round 1. The wings turn as in round 1; k acts while the roll stick is in the middle.
```

`kept_climb` after every step: the new climb, if OUT OF REACH at the half step or `|up.z| < 0.2` (on its side and near the vertical). Else, if the pitch stick is off the middle at the end of the step, the climb that the path comes to when the nose has come to rest, from the new state: `climb + (a + (nose - turning) * 0.07 - level angle) * u2`. Else it stays. So the nose has nothing to go back to when the stick is let go.

**A step** is the midpoint rule as in round 1. The state half a step on has the stick of that moment too.

### THE EYE IN FLIGHT, new

`eye_way` turns towards the nose without the slip, `cos(a) way + sin(a) up`, and no longer towards `way`: by `1 - exp(-dt / 0.10)` of what is missing, at most 90 degrees a second. The rest of its rules, `chase_camera`, `camera_ahead` and `drawn_attitude` stay. `start_flight` sets `eye_way` to that nose and `eye_up` square to it.

With heights at 2x `chase_camera` stretches all of `eye_way`, the angle of attack too, while `drawn_attitude` adds that angle to the drawn path as it is. So in slow flight the picture points further up than the drawn nose (level at 151 km/h: 7.7 and 3.9 degrees). The user flew it so and chose it, and it stays; the header says it.

### Steps

1. **`src/core/flight.hpp/.cpp`.** `Flight` gets `stick_pitch`, `stick_roll`, `stick_yaw` and `nose_rad_s` (the nose's turn up), all 0 at the start. The header comment has THE STICK, THE KEYS, THE STALL and THE EYE IN FLIGHT as above. The numbers of the feel stay together at the top: `pull_load` 3.8, `push_load`, `least_held_load`, `most_held_load`, `least_wanted_lift`, `most_wanted_lift`, `stalled_angle_rad`, new `held_angle_rad` 0.24, `stick_out_s`, `stick_back_s`, `nose_most_rad_s`, `nose_time_s`, `hold_time_s`, `limit_time_s`, `eye_time_s`; `roll_time_s` 0.10. What nothing uses any more goes (`angle_time_s`, `stall_lift`). `docs/plans/s49d-trial/stick/trial-app.patch` shows the trial's form of it, for comparing only: it holds all three ways, moves the stick in whole steps and takes `kept_climb` from the half step. Nothing of ways 1 and 3 is built.
2. **`apps/landmotun/smoke_flight_checks.cpp`.** `not_at_start`: the stick and `nose_rad_s` are 0, `eye_way` is within 1e-9 of the nose, `eye_up` within 1e-9 of the plane's up square to it. `check_fly_steering` waits, after a key is let go, also until the stick is in the middle. `picture_not_tilted`: 3 degrees in place of 1, as the picture now follows the nose 0.1 s late (at heights 2x and the 55 to 74 degrees of bank that this check reaches, up to 2.5 degrees). Its comments that speak of the climb "swinging past" say what holds now. The key texts and the help entry "fly" stay true and don't change.
3. **`--frame-times`:** step 5 of the plan above, as it stands there.
4. **Tests** (below). Then `debug`, `release`, `tsan` and both window checks.

### Tests

Expected values come from `docs/plans/s49d-trial/stick/stick_model.py` (the rules above a second time, in Python, with Runge-Kutta steps of 4th order, written from this description; run at 240 steps a second) or are worked out by hand; never from the C++ code. 60 frames a second from `start_flight` unless said. The numbers are those of the plan above. Tests 1, 2, 13, 14, 16b and 17 keep their values. The helper `flying` keeps `eye_way = way`: test 14 needs a known direction, and in the others the eye settles in half a second.

| # | What | Expected | Broken on purpose |
|---|---|---|---|
| 2a, new | The stick, each time one call of `fly` with just these seconds: `D` for 0.15 s, 0.30 s; let go for 0.04 s, 0.08 s; from the end of `D`, `A` for 0.08 s and 0.23 s; the same for `S`, `W` and `Q`, `E`. The roll rate after `D` for 0.25 s | 0.5, 1; 0.5, 0; 0, -0.5, to 1e-9; 39.55 degrees/s to 0.2, all by hand: 250 (0.25 - 0.1 (1 - exp(-2.5))) | 0.30 and 0.08 exchanged; the way back at the speed of the way out; the stick of the step's start at the half step |
| 2b, new | **The nose stays:** `S` for 0.1, 0.3, 0.5 and 1 s, `W` for 0.5 s. From letting go, 3 s: how far the picture's angle comes back from its farthest | at most 0.15 degree (model: 0.07; round 1: 1.3 to 4.4) | `kept_climb` set to the climb when let go; without `(nose - turning) * 0.07` |
| 2c, new | `S` for 1 s: the picture's angle when let go, and 0.5 s later | 18.14 to 0.15; 23.68 to 0.1 | the eye following `way`; the eye's 0.10 s left out |
| 2d, new | How fast the nose turns when slow: 20 m/s, no motor, `W` for 1 s | at most 45.0 degrees/s to 0.1 (67 without the limit) | the 45 degrees a second left out |
| 2e, new | Let go near the vertical: 85 m/s, full motor, `S` until the climb is over 75 degrees, 2 s without | climb 81.25 to 0.4 (without the rule 79.0) | `kept_climb` not set where `|up.z| < 0.2` |
| 3 | `D`, `A` for 0.1 and 0.5 s, 1 s later; `S`, `W` for 0.5 s, 5 s later; `S` for 0.1 s, 5 s later | bank 1.583 to 0.05, 29.25 to 0.1; climb 10.03, -8.96 to 0.1; 0.547 to 0.05 | each sign; the stick at its end at once |
| 4 | As round 1 | the climbing turn at 29.24 and 10.05 to 0.1; all within 0.1 for 35 s | `k` left out, and with the other sign; `level angle` left out of the wanted nose rate |
| 4b | A steep bank: `D` 1.1 s, 8 s without, `A` until below 11.5 degrees, 1 s and 10 s more | bank 74.2 to 0.4, climb -27.0 to 0.7; -27.4 to 0.7; -27.4 to 0.7 | `kept_climb` not set where the climb is OUT OF REACH |
| 5 | The turn in 5 s, and the climb after it | 25.88 to 0.1 (by hand 25.90); 0 to 0.1 | the load not divided by `up.z` (climb -0.40) |
| 6 | The loop | 13.19 s to 0.1; top 161.62 to 0.5; slowest 20.76 to 0.1; most load 4.10 to 0.03 | the pull at 3.5 g; 0.40 at 0.28 |
| 7 | From 50 m/s | steepest between 40 and 70 (model 60.4): it does not come round | THE STALL left out |
| 8 | The roll | 4.88 s to 0.05; 36.6 m lower to 1 | the roll's time constant left out; the rate not scaled with the speed |
| 9 | The stall | `stalled`; 56.6 m lower to 1; not stalled 0.4 s later (model 0.26); 5 s later 32.17 m/s to 0.2 | 0.40 left out; the drag past the stall left out; 0.40 also without `S` |
| 10 | The rudder | slip 14.0 to 0.05, heading 5.81 to 0.1, 57.91 m/s to 0.05; then slip 0 to 0.01 | as round 1 |
| 11 | The script at 30, 60 and 144 frames a second | at 14 s (0, 236.33, 1981.52) to 0.5 m; at 40 s (-258.0, 543.9, 1826.5) to 12 m and 76.65 m/s to 0.6 | the step without its midpoint |
| 12 | Random pilots | load within -1.8 .. 4.3 (model: -1.61 .. 4.13) | the pull at 4.5 g; `lowest` left out; `right` not made square |
| 15 | The picture tilts | as round 1 | `eye_up` held at the horizon |
| 16 | The eye when the plane falls over; from a look straight back | the path faster than 300 degrees a second (model 347), the eye at more than 89 and at most 90.1; straight back: 0.75 degree in the first step, and after 6 s `dot(eye_way, nose) > 1 - 1e-9` | the limit left out |
| zero | Straight up and down, at rest, upside down; and a plane exactly on its side with climb and kept climb 0 | as round 1, but the eye within 0.99 of the nose, not of `way`; finite (0 / 0 without the least `u2`) | the least `u2` |
| slow | A plane that hardly moves, 0.1 s | 1.101 m/s to 0.0005, climb -62.944 to 0.002 | the least speed |

### Done when

- `debug`, `release` and `tsan` build without warnings and pass in full; `--smoke` and `--check-shading` pass in the cloud and on the laptop.
- `docs/plans/s49d-trial/sharp/flight6.cpp` on the finished code: at 512² no frame has a coarser patch in the loops, the half roll and the changing keys (measured already with the trial's code in the form of this plan: 0 frames in all four, where round 1 had 0, 5, 41 and 0).
- `--frame-times` as in the plan above, on the laptop.
- The user has flown it.

### Risks

- **It feels different from the trial app:** the stick now moves within a step and the kept climb is exact. The differences are below 0.1 degree in the picture after a key press.
- **Holding an exact climb by keys:** the simulated pilot was 3.8 degrees off, and 1.4 with round 1. The user flew it and chose it; if it bothers later, 0.30 s and 45 degrees a second are the numbers to change.
- **Loads up to 4.1 g,** not 3.8, as the nose follows its limit 0.2 s late. It is only a number of the feel.

### Out of scope

Way 3 and a switch between ways, trim, a key that centres the stick, the simulators' own key layout, a joystick or mouse, and what the plan above names.

### Execute notes, round 2

**Steps 1 to 4, built in the cloud on 2026-12-28** (74 minutes with all checks). Way 2 as described, nothing of ways 1 and 3. What came out differently or was added:

- **One test more:** "too slow for its climb the plane drops its nose and keeps the climb it comes to". The table's tests missed the "too slow" half of OUT OF REACH. `S` for 1 s: climb 22.69 after 5 s and -7.09 after 40 s, both of `stick_model.py`; 11.77 with that half left out.
- **A condition that no test can see:** "the stick pulls" of THE STALL makes no difference while `S` is held. It is built as planned; for `/simplify` to judge.
- **Broken on purpose:** every rule of the table, and 6 in `--smoke`, all caught. "The stick at its end at once" was seen to fail in test 2a, not 3. "`level angle` left out" fails in test 4 (climb 5.96 for 8.88) and nine others.
- **Tests:** `debug`, `release` and `tsan`, 992 each, no warnings. `--smoke` (113 checks) and `--check-shading` pass in the cloud. The two steering checks of `--smoke` take 36 and 38 s there and may take 60: on a busy cloud computer they can run out of time, which happened once beside another program.
- **Sharpness on the finished code,** `flight6.cpp` at 512² with the reserve: no frame with a coarser patch in the loops from 300 and 60 m, the half roll and the changing keys.
- **`--frame-times`** has the rows "loop" and "roll, pull", and the four old rows have the reserve now too. In the cloud only the flight table was run, on `check-64`, to see that it works. The times come from the laptop.

### Finish, on the laptop, 2026-12-29

- **The user flew it:** "flying looks good".
- **Reviews:** Codex (9 findings) and the `reviewer`. Changed: the line says "let go of S" only while `S` is held (falling over after a steep climb takes the angle past the stall for up to half a second without it); tests for the drawn nose in a climb, the eye's roll, bank and climb at every moment of the 35 s, the eye's axes finite, the view ahead in `--smoke`. "The stick pulls" of THE STALL does matter, while `S` brings the stick back from `W`: it has a test now, and the note above that no test can see it is wrong.
- **Not changed:** the kept climb slowly upside down (`docs/open-questions.md`). The rest was too small to see or can't be met in a flight: exactly on its side, a stall 3 m above the ground, 0.7 m in the way of a measured turn.
- **Broken on purpose:** 7 rules in the unit tests and 2 in `--smoke`, all caught.
- **Clean checkout of fa14bb5:** `debug`, `release` and `tsan`, 994 tests each; `--smoke` and `--check-shading` pass on the laptop.
- **Frame times** (`s49d-results/times-*.txt`; Iris Xe, 1920 x 1200, alone on the computer; ms in 95 % of the frames). No frame lost detail.

  | row | 1024² | 4096² | limit |
  |---|---|---|---|
  | 61 m/s straight | 19.6 | 25.0 | 33 |
  | 61 m/s turning | 25.7 | 31.7 | 33 |
  | 61 m/s swinging | 17.8 | 24.8 | 33 |
  | 120 m/s straight | 21.8 | 28.0 | 33 |
  | loop | 32.7 | 35.1 | 42 |
  | roll, pull | 29.8 | 40.6 | 42 |

## Hand-over

**Round 2, first time.** The program itself now has the steering that the user chose in the trial app: the keys move a stick, the stick turns the nose, and let go, the nose stays where it is. The keys `1`, `2` and `3` of the trial are gone, and so are the other two ways. `--frame-times` has two new rows, a loop and a roll.

The commands below run the two window checks on the real graphics card, unseen. They take some minutes, need no space and make no world.

```bash run
check() {
    local name=$1
    shift
    if ~/.claude/tools/heavy.sh python3 tools/python/run_hidden.py build/release/bin/landmotun "$@" >"$RESULTS/$name.log" 2>&1; then
        echo "$name: OK"
    else
        echo "$name: FAILED, exit $?"
    fi
}
check smoke --smoke
check shading --check-shading
```

**What to try.** **Fly** or `F` and a click on the land; a saved world shows more than the new map at the start.

1. **Does it feel like way 2 of the trial?** Tap `S`, then hold it for a second and let go: the nose stays there. Tap `D`: a small tilt.
2. **A loop:** the up arrow until the motor is at 100 %, then hold `S`, about 13 s. Is the ground sharp when it comes back, and does the picture stutter?
3. **A roll:** hold `D` for about 5 s. Let go half way round to fly upside down.
4. **A stall:** the down arrow to 0 %, then hold `S` until the line says "stalled: let go of S". Let go and it flies again.
5. **Some minutes along a valley:** is holding a height easy enough, and is the tilting picture comfortable?

**If it feels right,** the next step is "finish s49d" in a session on the laptop. **If not,** what is off goes back to the cloud session; the numbers of the feel stand together at the top of `src/core/flight.hpp`.

**Open for the finish:** the frame times on the laptop (at 1024² and 4096², limits 33 ms in level flight and turns, 42 ms in loops and rolls, for 95 % of the frames), `/simplify`, the reviews, the texts and pictures, and `docs/conventions.md`, whose group "Flying" still describes S49c and names `line_of_flight`, which is gone. Clean-up: the trial app's worktree `out/s49d/stick-app` on the laptop; its link `out` has to be deleted before `git worktree remove --force`, so that nothing follows it into the real `out/`. Sizes to name: `smoke_flight_checks.cpp` has 785 lines, `steer_with` 65 and `check_fly_tilt` 73.
