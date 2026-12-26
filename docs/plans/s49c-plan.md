# S49c plan: Flying through the land

Planned by: Claude Opus 5.6, 2026-12-26
Estimated time: building about 1 hour 30 minutes in two rounds; checks and reviews about 1 hour 30 minutes; the user's own flying not counted (S61, with the app and two shaders: 40 and about 90 minutes)
Approved by user: 2026-12-26
Checked before approval: a fresh reader with only the plan and the code, 2026-12-26: 21 points, all of them changed the plan. The largest: crashes would have been judged by the cells' coarse ground while no ground is in the picture; the sharpness of the ground had only been tried in level flight (tried again since, with dives and turns: it holds); the wheel could have stopped working in flight; three tests would have passed with their rule broken.

## Goal

The user presses "Fly", clicks a place, and flies over the land in a small plane, 300 m above that place: the mouse steers, the wheel sets the motor, diving makes it faster and climbing slower. `Esc` ends the flight and shows the land ahead of the plane in the normal 3D view. Only the app and the 3D camera change, not the simulation, the config or the files. The step: `IMPLEMENTATION.md`, "S49c: Flying through the land". It is built before S47a to S49b, at the user's request (2026-12-26), on `main` at 32b6a73, which has S62.

## Decided at the start (user, 2026-12-26)

Each was chosen on a page with real views (`out/s49c/look-1-plane.html` to `look-7-end.html`).

1. **Controls:** the mouse steers; A and D turn, W dives, S climbs; `Esc` ends the flight and gives the mouse back. (Replaced after the first flight: Round 1b.)
2. **The plane is seen:** a small one ahead of the eye that banks as it turns. It is the first thing to go if time runs out.
3. **The screen in flight:** one line at the bottom, in the place of the time bar: motor, speed, height above the ground, north, "Esc ends the flight". The other controls go away and come back afterwards. No map.
4. **A playing run** is paused by the start and stays paused. Space does nothing in flight.
5. **The map's edge:** the plane can fly out. Nothing stops it, and beyond the edge there is only sky, above and below.
6. **Speed:** "Make it realistic, this mean we have a motor that gives speed, but if we fly down we speed up and if we go up we slow down." So the wheel sets the motor's power, not the speed.
7. **The ground:** nothing helps the plane. After a crash there is a short message, then it is in the air again, 300 m above the same place, level, at cruising speed.
8. **The start:** the button "Fly", then a click on any place that can be seen; 300 m above it, level, at cruising speed, heading the way the view looks, and north from the 2D map.
9. **After the flight:** the normal 3D view of the ground ahead of the plane, from the same direction; outside the land, of the nearest land.

This replaces three parts of the draft in `IMPLEMENTATION.md`: the plane that cannot crash and climbs by itself, the gentle turn at the edge, and speeds that grow with the height.

## Conventions touched

- **Orbit camera, near plane, anchor (3D precision):** a second camera comes, and both give THE EYE (below). The orbit camera's pictures stay the same bit for bit.
- **"Nothing else sets the mode"** (`switch_view`): kept. A flight is not a third `ViewMode`; it runs in the mode `terrain_3d`.
- **Keys act in `handle_keys` only;** W, A, S and D were kept free for this. New: `F`.
- **Every control and key explains itself:** an entry for "Fly" and lines in `key_help()`, so also README's table, `--help` and `--smoke`'s key check.
- **Groups of controls have fixed places:** the line in flight takes the place and the name of the bar; the crash message is a new window and gets its line in `order_windows`.
- **What is not to scale is always said in 3D:** the corner text stays in flight, as while the controls are hidden.
- **Depth test:** today only `TerrainRenderer::draw` turns it on. The plane needs it too, so both go through one pair of functions.
- **Haze applies to everything drawn in 3D:** the plane's comes from `haze_amount` on the CPU, so there is no third copy of the rule.
- **Detail tiles (FRAME, SETTLED):** not changed. **`--check-shading`:** two new views. **`--smoke`, `--frame-times`:** new checks and a new table.
- **Rules that exist twice, second definitions, config keys, snapshot version, pinned results:** none changes.

## Approach

**THE EYE.** The renderer, the choice of patches and the tiles need only this of a camera: where it is, its three axes, the near plane's distance and the place whose cell is the anchor. That becomes one small type, `EyeView`, made from an orbit camera or from the new free camera. It converts implicitly, so existing calls (`terrain.draw(map, camera, ...)`, `lod_view(camera, ...)`) and tests stay as they are, and there is one path through the renderer.

**The free camera** is a place, a heading and a pitch. Its axes come from the angles, not from `look_at`, so no direction throws. It has no roll: the horizon stays level, as in the pictures that the user chose, and the plane shows the bank. Its near plane is fixed at 0.5 m, a quarter of the eye's least height above the ground (`eye_clearance_of_near`). With the reversed float depth that costs no precision far away.

**THE FLIGHT** is a point with a motor, drag and weight, in true metres:

```
q    = 0.5 * 1.225 * 16.2          (air kg/m3, wing m2)
D0   = q * 0.031                    drag of the shape
D1   = 0.054 * (m g)^2 / q          drag of the lift, m = 1100 kg, g = 9.81
load = 1 / cos(bank)
dv/dt       = motor * 107000 W / (m v) - (D0 v^2 + D1 load^2 / v^2) / m - g sin(climb)
dheading/dt = g tan(bank) / v
```

Speed and place are advanced with the mean of the old and the new speed and heading, which keeps the energy exactly when there is no motor and no drag. The numbers are rounded from a Cessna 172R (Wikipedia, "Cessna 172", after Cessna's 2010 specification: wing 16.2 m², 1,111 kg, aspect ratio 7.32, cruise 226 km/h; 0.054 is 1 / (pi x 0.8 x 7.32)). The motor gives 0.8 of 134 kW at the propeller. The 0.031 and the two 0.8 are usual values without a source of their own. It is a feeling of flight, not a simulator: no stall, no spin, no limit of speed.

**THE AIM.** The mouse and the keys move an aim (a heading and a climb), and the plane follows it:

- Wanted bank: `tan(bank) = v * off / (g * 1.5 s)`, with `off` the aim's heading less the plane's, held within 30 degrees. At most 60 degrees, and at most `acos((24 / v)^2)`, what the wing still carries at this speed (`v` in m/s).
- Wanted climb: the aim's, from -40 to +25 degrees, but at most `(v - 30) * 1.6` degrees (`v` in m/s). So below 108 km/h the nose drops until there is speed again.
- Bank follows with a time constant of 0.3 s and at most 60 degrees a second; climb with 0.4 s and at most 25 degrees a second or `2.5 g / v`, whichever is less.
- Mouse: 0.11 degrees a window unit, right turns right, up climbs. The aim stays when the mouse stops.
- A and D hold the aim 30 degrees to the side; when let go, it is put where the plane's turn takes it in 0.6 s. W and S move the aim's climb by 20 degrees a second.
- Wheel: the motor by 5 points of 100 a notch, from 0 to 100 %. It starts at 75 %.

All these numbers stand together at the top of `core/flight.hpp`: the user judges them in the air.

**Frames.** A frame's time (`ImGuiIO::DeltaTime`, at most 0.1 s of it, so that a long frame does not throw the plane) is cut into equal steps of at most 1/120 s. The ground is asked after every step.

**The ground** is `level_at` at the finest level there is with detail on, else of the cells, in true metres, inside the part of the map that 3D draws. Not at `near_level`, as for the orbit camera: with no ground in the picture, as in a climb, that is 0, the level of the cells, which can lie metres off. The finest level is what is drawn 50 m from the eye once the tiles are there. A crash is the plane less than 2 m above it, water included. Outside there is no ground: no crash, no height in the line, and coming back in below the land's surface is a crash at its edge.

**The eye** stands 52 m behind the plane and 7.3 m above its line of flight, both in the drawn scene, and looks along the drawn direction of flight, `atan(exaggeration * tan(climb))`. It is kept 2 m above the same ground.

**The plane** is a shape of about 100 triangles, made in code (wings 11.0 m, length 8.3 m, white with red tips). Its triangles are placed, lit and hazed on the CPU, so its shader only passes colours on. It keeps its true proportions whatever the exaggeration.

**The start waits for the step in progress.** The click pauses the run; the flight begins once the worker is idle and its last picture is on screen. So no picture of a run can move the ground under the plane, and in flight the worker is asked for no tiles (`wanted_detail` returns nothing).

### What was tried

Scripts and tables are in `out/s49c/` (not committed).

1. **Do the tiles keep up with the eye?** (`flight/`; the tiles alone, 30 frames a second, 1920 x 1200, 512², 1024² and 4096² cells, 100 m above the ground.) Straight on, 0 % of the patches are drawn coarser than wanted up to 200 m/s and 0.13 % at 500 m/s; from 800 m/s on 12 % and more. Turning at 200 m/s: 0 % up to 30 degrees a second, 35 % at 60. That trial flew level. `flight2.cpp` flies the equations of this plan at 61 to 108 m/s, heights 2x, with the nose swinging up to 48 drawn degrees a second: level, pushing over to -40 degrees and pulling up to 25 every 3 s, a long dive, full turns, and both together, 12 flights of 12 s a grid. 0 % is coarser on all three grids but for one frame of 12,960, with 0.3 %, and the wildest flight makes 23 tiles a frame of the 48 there may be. So sharpness needs no rule of its own. A dive at 40 degrees that never ends reaches 155 m/s (127 after 1000 m), and the tightest turn there can be is 28.6 degrees a second, at 34 m/s: both within the first trial's limits.
2. **The flight** (`model/model.py`, `level.py`): the speeds below are roots of the equation. 4,000 random pilots over 120 s stay between 25.5 and 118 m/s, and with the motor off and the nose held up the slowest is 26.2.

   | motor | level | dive 5° | dive 10° | climb 4° | climb 6° |
   |---|---|---|---|---|---|
   | 100 % | 68.23 m/s | | | 55.86 | 49.84 |
   | 75 % | 61.01 (220 km/h) | 77.89 | 93.05 | | |
   | 50 % | 51.13 | | | | |

3. **The aim** (`model/steer.py`): an aim 30 degrees to the side is reached to within 1 degree after 4.8 s without overshoot; D held for 3 s turns 37 degrees, and 10 more after it is let go.
4. **Frame rates** (`model/steer.py`, `coarse.py`): after a scripted minute the place at 30, 60 and 144 frames a second is 0.3 to 0.4 m from that of steps of 1/3840 s; with steps of 1/30 s it is 1.7 m off.
5. **Mountains** (`physics/ridges.py`): of 1,000 straight flights of 10 km over the 500 kyr world 2 % meet the ground when they start 100 m up, none from 300 m.
6. **Taking the mouse** (`shots/views-capture.txt`): SDL's relative mode works in the unseen window, which has the focus, and motion pushed as `--smoke` does arrives with its relative part. On the user's own desktop it has not been tried.

**Not measured:** frame times in flight. The closest orbit cameras take up to 16.3 ms at 4096², and a frame that makes 48 tiles about 11 ms more, so about 27 ms is expected against a limit of 33.

### Alternatives dropped

- **A third `ViewMode`.** Every place that asks for the mode would need a third answer; a flight differs from 3D only in its eye and its controls.
- **A base class for cameras, or a second `draw`.** One plain value does it, without a second path.
- **The mouse as a stick** that has to be brought back to the middle to fly straight. The aim flies straight when the mouse stops.
- **A tilting horizon.** Not in the pictures that were chosen. If the user misses it in the air, it is a change of its own.
- **A shader that lights and hazes the plane.** It would repeat two rules in GLSL for 100 triangles.

## Steps

Round 1 is steps 1 to 4: flying without a plane to see. **The user flies it then,** and the numbers of THE AIM are set. Round 2 is steps 5 to 7. The `executor` builds both, the main session writes the documents (step 8).

### 1. The eye: `src/core/math`, `src/core/view3d`, `terrain_lod`, `src/detail/tile_cache`, `src/render/terrain_view`

- `math.hpp`: `mat4 view_from_axes(vec3 eye, vec3 forward, vec3 right, vec3 up)`, the last block of `look_at` moved out; `look_at` calls it.
- `view3d.hpp`:

```cpp
// A camera that looks anywhere. The horizon is level.
struct FreeCamera {
    vec3 eye;                  // z is a drawn height
    double heading_deg = 0.0;  // compass bearing, clockwise from north
    double pitch_deg = 0.0;    // above the horizontal, within -90 .. 90
    bool operator==(const FreeCamera&) const = default;
};
inline constexpr double free_near_m = 0.5;

// THE EYE: all that drawing needs of a camera. Implicit on purpose.
struct EyeView {
    EyeView(const OrbitCamera& camera);
    EyeView(const FreeCamera& camera);
    vec3 position;
    CameraBasis basis;
    double near_m;
    WorldPoint anchor_at;  // its cell is the anchor: the orbit's target, the free eye itself
};
mat4 view_projection(const EyeView& eye, double aspect, vec3 anchor);
```

  Free axes, with h the heading and p the pitch: forward `(sin h cos p, cos h cos p, sin p)`, right `(cos h, -sin h, 0)`, up `(-sin h sin p, -cos h sin p, cos p)`. The orbit's come from `eye_position` and `camera_basis`, unchanged.
- `lod_view`, `detail_view` and `TerrainRenderer::draw` take `const EyeView&`. `DetailCamera` stays an orbit camera, as the worker lifts it: `detail_view(const EyeView&, ViewportPx, double exaggeration, const MapExtent&, HeightRange)` replaces the version with `DetailCamera`, and `SimThread::add_detail` calls it with `seen`'s parts. That is the only change in `src/session`.
- `shading_reference.cpp` takes its anchor, eye and matrix from an `EyeView`.

### 2. The flight: new `src/core/flight.hpp`, `flight.cpp`

```cpp
struct Flight { vec3 at; double speed_m_s, climb_rad, heading_rad, bank_rad; };  // true metres; heading not wrapped
struct FlightAim { double heading_rad, climb_rad; };
struct HeldKeys { bool left, right, down, up; };
using TrueGround = std::function<std::optional<double>(WorldPoint)>;  // nothing: no ground there

Flight start_flight(vec3 at, double heading_rad);  // level, 61.0 m/s
// Moves it on by seconds in equal steps of at most flight_step_s. Stops and returns true at the
// first step that ends less than crash_height_m above the ground.
bool fly(Flight& flight, const FlightAim& aim, double motor, double seconds, const TrueGround& ground);
void aim_by_mouse(FlightAim& aim, const Flight& flight, double right, double up);  // window units
void aim_by_keys(FlightAim& aim, const Flight& flight, HeldKeys now, HeldKeys before, double seconds);
FreeCamera chase_camera(const Flight& flight, double exaggeration);
// Where the normal view looks after a flight: 1.5 km ahead, each axis held between the first and
// the last cell centre of land (as pan_orbit holds its target).
WorldPoint place_ahead(const Flight& flight, const MapExtent& land);  // land: shown_extent
```

The header says THE FLIGHT and THE AIM as above, with the constants and their source.

### 3. The app: new `apps/landmotun/flight_view.hpp`, `flight_view.cpp`

- `ViewState` gets `FlightView flight`: a phase (`off`, `choosing`, `waiting`, `flying`, `crashed`), the start's place and heading, `Flight`, `FlightAim`, motor, seconds left of the crash message, `FreeCamera`, and the mouse's motion since the last frame. `in_flight(views)` is true for `flying` and `crashed`.
- **Fly** (the button under "2D" and "3D" in `view_group.cpp`, lit while choosing, and the key `F`): `off` to `choosing` and back. While choosing, a tooltip at the mouse says "click where to start", and drags and the wheel go on moving the view. `handle_map_input` and `handle_orbit_input` give a click to `choose_start` in place of `pin`: in 3D the spot of THE PICK, in 2D the point under the mouse if it lies in the land that 3D draws. A click on nothing changes nothing. `Esc` gives up before it closes anything else; so do `H`, opening a page or a new map. While the controls are hidden `F` does nothing, as clicks do not either.
- **Start:** `pause_run`, then `waiting` (tooltip "finishing step...") until the worker is idle and `shown_steps` is `status.steps`. While waiting, Space, "Play", "Step" and `.` do nothing. Then `switch_view` to 3D if needed, 300 m above `level_at` of the place at the finest level, `SDL_SetWindowRelativeMouseMode(window, true)`.
- **Each frame** in flight, in `build_ui` after `handle_keys`: aim, `fly`, `chase_camera`, and its eye raised to `eye_clearance_m` above the ground if it is over land. The ground is asked through a new `ground_shown(views, map, renderer, place)` in `view_camera` (the finest level, as `seat_level`; nothing outside), whose rectangle is the one `spot_at` works out today, moved into a function both use. While the window has no focus the plane stands still and the line says "paused".
- **A crash:** phase `crashed` for 1.5 s; the picture stands still with "Crashed. Back in the air in a moment". Then `start_flight` 300 m above the same place with the same heading, the aim level and straight ahead, and the motor at 75 %. Motion of the mouse during the message, or while the window has no focus, is dropped.
- **The end** (`Esc`, a page that opens, a new map): mouse mode off, phase `off`, and `show_place` (new in `view_camera`): target at `place_ahead`, azimuth the heading in 0 .. 360, elevation 25 degrees, distance 2.5 km within `camera_limits`, seated on the ground, `zoomed` false, `target_over_ground_m` 0.
- `process_events` adds up `xrel` and `yrel` of motion events for the flight. `handle_keys` in flight knows only `Esc`, `F12` and A, D, W, S, which it reads there. `handle_view_input` takes only the wheel, without asking `io.WantCaptureMouse`: the hidden pointer still moves in relative mode and could rest on a window. `update_camera` leaves the orbit camera alone and `wanted_detail` returns nothing.
- **What is drawn** in flight is decided in `build_ui`: the corner text as `H` leaves it (`corner_button` gets `views` already), `message_box` only for a problem (`state.status_is_error`), and the line: `motor 75 %   speed 220 km/h   above ground 300 m   [needle]   Esc ends the flight`. The height is that of the plane in true metres, "-" outside the land. The needle is that of the compass, moved into a function both use. The line is drawn as the group "bar", which is not drawn in flight otherwise, so the corner text and a message stand above it as they do above the time bar. The line and the crash message take no input (`ImGuiWindowFlags_NoInputs`).
- `draw_view` gives `EyeView(views.flight.camera)` to the renderer in flight. The help gets an entry `view`/`fly` (topic `looking`, key `F`), and `key_help()` the lines `F` "fly: click where to start", and as mouse lines `in flight: mouse or A, D, W, S` "turn, dive and climb" and `in flight: wheel` "more or less motor". `Esc` stays "close one item at a time". README's table of keys gets the same lines at once, since `tests/test_settings_help.cpp` compares the two; this is the only document that the `executor` changes.

### 4. Its checks in `--smoke`: new `smoke_flight_checks.cpp`

As under Tests. `key_lines()` gets `F`. **Then the user flies.**

### 5. The plane: new `src/core/plane_shape.hpp/.cpp`, `src/render/plane_view.hpp/.cpp`, `shaders/plane.vert`, `plane.frag`

- `plane_shape()`: triangles with a colour, in the plane's axes (x right wing, y nose, z up, metres), corners counter-clockwise seen from outside. It is put together from closed parts (body, wings, tail, fin, cabin).
- `plane_colour(colour, vec3 normal, vec3 sun, double haze)`: `colour * (terrain_ambient + (1 - terrain_ambient) * max(n . sun, 0))`, then mixed with `sky_horizon_colour` by the haze.
- `std::vector<PlaneVertex> plane_vertices(const Flight&, double exaggeration, const EyeView&, vec3 sun)`: positions from the eye, and those colours with `haze_amount`. The sun is handed in, as `lm_core` does not link `lm_sim`, where `sun_direction` is; `PlaneRenderer` gives the one that the ground has.
- `PlaneRenderer(shader_dir)` with `draw(...)`, called in `draw_view` after the terrain and before the copy to the window, so the plane is in screenshots too.
- `begin_reversed_depth()` and `end_reversed_depth()` in `render/gl_context`, taken from `TerrainRenderer::draw`, for both: clip control, depth test, mask and compare. The clear stays in `TerrainRenderer::draw`: the plane is hidden behind a ridge.

### 6. `--check-shading`

`SceneView` gets `std::optional<lm::FreeCamera> free` and `EyeView eye() const`, which the check uses everywhere. The scene "finer ground" gets two views along its long side (heading 80 degrees), heights 2x, the eye 8 m above the finest ground: one level, one looking 10 degrees up. `shading_check.hpp` says that the plane is not compared.

### 7. `--frame-times`

A table "in flight", after the turns: from the middle of the map, heading 35 degrees, the eye 100 m (drawn) above the highest ground of the next 600 m, 10 s at 30 frames a second after settling, for 61 m/s straight, 61 m/s turning at 16.4 degrees a second, 61 m/s with the nose swinging between -59 and 43 drawn degrees every 3 s, and 120 m/s straight. The height is worked out anew in every frame. Median, 95th percentile and slowest frame, and `Coarseness`' figures.

### 8. Documents and pictures (main session)

- **Interface text and README** with the skill `write-docs`: features, controls, the table of keys, limits; a new picture `docs/images/flying.jpg` (the plane over a river valley).
- `docs/conventions.md`: the entries named above, and THE EYE. `IMPLEMENTATION.md`: S49c's draft gets what was decided and its new place in the order, there and in the lists of M4d. `STATUS.md`, `HISTORY.md`.

## Numerics

- Units: the flight is in true metres, m/s and radians; `chase_camera` alone turns heights into drawn ones. Pitches stay below 90 degrees at every exaggeration (40 degrees at 20x is 86.6).
- **Bit for bit the same:** `view_projection` and every picture of an orbit camera. The rows `right`, `up`, `forward * -1` and the offsets `-dot(row, eye)` are the values that `look_at` works out today.
- Far away: nothing limits the flight, so whatever takes an `EyeView` has to work 1000 km outside the map and 50 km under it.
- No simulation code changes; the second definitions are not concerned.

## Tests

Existing tests do not change, apart from calls to `detail_view`, whose parameters do. `ctest`, new files `tests/test_flight.cpp` and `tests/test_plane_shape.cpp`, the rest in `test_view3d.cpp` and `test_detail_cache.cpp`:

| # | What | Expected, and from where | Broken on purpose |
|---|---|---|---|
| 1 | An orbit camera's matrix through `EyeView`, 200 random cameras | all 16 numbers equal to `perspective_reversed * look_at * translation`, written out in the test as `view_projection` has it today | the axes normalised once more |
| 2 | A free camera with an orbit camera's eye, azimuth and minus its elevation | the same matrix to 1e-9, but for the near plane's entry | the pitch's sign |
| 3 | Level, looking north and east: a point 1000 m ahead, 200 m to the right and 100 m higher, on a screen 1.6 times as wide as high | x 0.3018 and y 0.2414 on screen, by hand: 0.2 / 1.6 / tan(22.5°) and 0.1 / tan(22.5°) | right and left exchanged |
| 4 | Axes at every 5 degrees of heading and pitch, -90 to 90 | unit length, at right angles, `right x forward = up` | a wrong sign in `up` |
| 5 | An eye 1000 km beside the map and 50 km under it | nothing throws; patches cover the mesh once; the anchor is a cell of the map; matrix and haze finite | the anchor not held in the map |
| 6 | Steady speeds after 300 s, the seven of the table | the roots, to 0.05 m/s (`model/level.py`, no code of the step) | the lift's drag left out; the weight left out of dives |
| 7 | The aim held 30 degrees to the right at full power | bank 60°, 59.34 m/s to 0.1, 16.41 degrees a second to 0.05: the root for 60° and g tan(bank) / v | `load` left out |
| 8 | A scripted minute (below) at 30, 60 and 144 frames a second | (933.41, 2514.15, -26.76) to 1 m, 54.13 m/s to 0.05: the Python model in steps of 1/3840 s | one step a frame (1.7 m off) |
| 9 | Motor off, aim up for 120 s, level and in a full turn | never below 25.0 m/s (the trial: 26.2 and 25.3) | the climb's limit by speed left out |
| 10 | An aim 30 degrees to the side | never more than 0.1 past it; within 1 degree after 4.6 to 5.0 s (the trial: 4.8) | a time of 0.5 s in place of 1.5 |
| 11 | Crashes: a dive onto flat ground; a wall 1000 m high at 500 m; no ground | stops 1 to 2 m above the ground; within 0.6 m past the wall, in frames of 0.1 s; never | the ground asked once a frame |
| 12 | `chase_camera` at exaggeration 1, 2 and 20, climbing and diving | climbing 10 degrees at 2x: pitch 19.43, by hand; the plane always at (0, -0.339) on screen, by hand: 7.3 / 52 / tan(22.5°) | the true climb used for the pitch |
| 13 | Mouse and keys | right and D turn to larger headings, up and S climb; the aim never further than 30 degrees off, climbs within -40 .. 25; D for 3 s, then let go: 9 to 11 degrees more | each sign; the 0.6 s left out |
| 14 | `place_ahead` over the land, across its edge and from 5 km outside | by hand, for 512 x 512 cells of 100 m, whose land ends at the cell centre 50,150 m: from (30000, 20000) east (31500, 20000); from (49500, 20000) east (50150, 20000); from (56000, 20000) north (50150, 21500) | not held in the land |
| 15 | The plane's shape | 11.0 m wide, the same mirrored left to right, no empty triangle, each edge used as often in one direction as in the other, a positive volume | a triangle turned round (the edges); all of them (the volume) |
| 16 | Its vertices | banked to the right, the right wing is lower. `plane_colour` of white facing up, the sun 45° high: 0.7803 without haze (0.25 + 0.75 sin 45°), (0.7502, 0.7902, 0.8302) at haze 0.5 | the bank's sign; no ambient; no haze |

Tests 8, 9, 10 and 13 take their values from a second writing of the same rules in Python: they catch a rule written down wrongly, not a rule that flies badly. That is for the user's flight. 6 and 7 come from the equation alone.

The script of test 8 (seconds: aim's heading, aim's climb in degrees, motor), from heading 0 at (0, 0, 0) and 61.1 m/s: 0: 0, 0, 0.75; 5: 40, 0, 0.75; 15: 40, -15, 0.75; 22: -20, 12, 1.0; 35: -20, 0, 0; 45: 100, -5, 0.5.

**`--smoke`**, each seen to fail once: "Fly" and `Esc` give up, and a click then pins again; a click on the sky does nothing; the start pauses a playing run, 300 m above the clicked spot, and Space leaves it paused; D, a mouse motion, W and the wheel do what they say; the other controls are gone and back afterwards; a dive ends in the message and then 300 m above the ground again; a flight across the edge goes on without a height, and ends with a target on the land; `F12` takes a picture in flight; the mouse is free after each end; the line and the corner text stand clear of each other in the smallest window.

**`--check-shading`**, the two new views, each seen to fail by its name with a fault put into `detail_view`, which only the renderer uses: the level one with a near plane 100 times as far (the ground at the bottom of the picture goes), the other with the pitch held at 0.

## Done when

- `cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure`, and the same for `release` and `tsan` (a line of `src/session` changes), pass.
- `landmotun --smoke` in debug and release and `landmotun --check-shading` pass, unseen (`run_hidden.py`).
- `landmotun --frame-times` with `run_beside.py` at 1024² and 4096² (a copy of `configs/default.toml` with other `nx` and `ny`): in flight at most 33 ms in 95 % of the frames at 4096² (D10), at most 1 % of the patches drawn coarser. The orbit cameras are no slower than on `main`, measured in turn.
- One screenshot of an orbit camera is the same file, byte for byte, as `main`'s.
- The user has flown over a mountain range and down a river valley, and accepts how it feels.

## Risks

- **How it feels** cannot be tested. So the user flies after round 1, and only the numbers of THE AIM should change then. If the kind of steering is wrong, that is a second round of this plan.
- **The mouse on the real desktop** (Wayland) may be taken or given back differently than in the unseen window. The user's first flight shows it. If relative mode fails, the flight still works with the keys, and the app says so. (Gone with round 1b: the mouse does nothing in flight.)
- **The sea that moves (S62)** is not drawn until S63, and the app refuses such worlds. The flight asks only for drawn levels, so S63 needs no change here. If S63 is built at the same time, take `main` in before the reviews.
- **Frames too slow at 4096²:** fewer tiles a frame in flight, since the plane needs 2 to 4 of 48 when it flies level and at most 23 on average in its wildest turns.
- **Heavy jobs** wait for those of other sessions: say so when it happens.

## Out of scope

Rocks, trees and shadows; sound; other planes; stall and spin; a tilting horizon; a view from inside; a map in flight; recording flights; a gamepad; playing the world in flight; choosing the numbers in the app.

## Execute notes

**Round 1 (steps 1 to 4), built 2026-12-26 in 48 minutes, 15 of them waiting for another session's tests.** Debug and release pass (935 tests), `--smoke` in both and `--check-shading`. All 21 rules broken in tests 1 to 14 were caught, and all 30 in the smoke checks after two checks were made stricter. `tsan` waits for the end of round 2.

Details that the plan left open:

- `RunState::held` is true from the click to the end of the flight; Play, Step, Space and `.` ask it.
- The first frame of a flight, and the first after a crash, does not move the plane, so it starts exactly 300 m up.
- If the window cannot take the mouse, an error says so and the keys steer.
- The help's column of keys is wider (17 for 15 font sizes), for the longer text.
- No check covers: the pause without focus, a page or a new map that ends a flight, the error about the mouse, and Space and Play while a start waits.

First frame times (a scripted flight in a throwaway copy, 1920 x 1200, unseen window, `glFinish` after each frame, not step 7's table): the 500 kyr world of 512² median 15.1 ms, 95 % 21.3; 4096² median 23.2, 95 % 32.0, against a limit of 33. No patch was coarser.

## Round 1b: flying by keyboard, and nothing changes by itself

Asked for by the user after the first flight, 2026-12-26: "its smooth. Can we make it keyboard based and not mouse based?", and, asked what the nose should do when W or S is let go: "make it realistic. No user input makes no plane change". This replaces decision 1, THE AIM and tests 6 to 10 and 13 above.
Estimated time: building 50 minutes with step 5, checks 15, waits for other sessions not counted.
Approved by user: 2026-12-26, with the sentence above in place of a nose that levels out by itself.

**Goal.** The keys alone fly the plane. Without a key its bank, its climb and its motor stay as they are, so a banked plane goes on turning until it is rolled back. The mouse does nothing in flight. Only when the plane is too slow to hold its nose or its bank do they give way, as before.

**Step 5 (the plane that is seen) is built in the same go:** the horizon stays level, so only the plane shows the bank, and without it nobody can judge this steering.

### What changes

- **THE KEYS** in `core/flight.hpp` take the place of THE AIM. `Flight` gets `bank_rate_rad_s`, `climb_rate_rad_s` and `motor`; `HeldKeys` gets `more` and `less`. `FlightAim`, `aim_by_mouse` and `aim_by_keys` go. `bool fly(Flight&, HeldKeys, double seconds, const TrueGround&)`.

```
side, up    = 1, 0 or -1 for D and A, for S and W; opposite keys are none
most_bank   = min(60 deg, acos((24 / v)^2)),  top_climb = min(25 deg, (v - 30) * 1.6 deg)
climb_speed = min(20 deg/s, 2.5 g / v)
wanted bank rate  = side * 45 deg/s,   held within (-most_bank - bank) / 0.6 s and (most_bank - bank) / 0.6 s, then within +-45 deg/s
wanted climb rate = up * climb_speed,  held within (-40 deg - climb) / 0.6 s and (top_climb - climb) / 0.6 s, then within +-climb_speed
rate  += step * (wanted rate - rate) / 0.15 s        for both
bank  += step * (old rate + new rate) / 2            and the climb in the same way
motor += step * 0.25 a second for E, less for Q, within 0 .. 1
```

  THE FLIGHT then takes the mean of the old and the new bank and climb. A key held for T seconds turns the plane by exactly rate x T, as long as it stays 0.6 s x rate away from a limit. The limits only ever slow a rate or, where they pass the plane, push it back.
- **`flight_view`:** W, A, S, D, E and Q are read in `handle_flight_keys`. The start and the time after a crash are level, without rates, at 75 %.
- **The mouse** is no longer taken, so the pointer can leave the window; over the picture it is hidden (`ImGuiMouseCursor_None`). Motion, clicks and the wheel do nothing. `take_mouse` with its error, the sums of motion in `process_events`, `motor_per_notch` and `mouse_turn_rad` go, and with them the risk about the mouse on the real desktop.
- **Texts:** the help for "Fly"; in `key_help()` and README's table `in flight: A, D` "roll left, right: a banked plane turns", `in flight: W, S` "nose down, up", `in flight: E, Q` "more, less motor".

### What was tried

`out/s49c/model/hold.py`, `hold_script.py`, a writing of these rules in Python. 1,000 random pilots over 120 s stay between 26.9 and 149 m/s, never above 60 degrees of bank or 25 of climb. After a scripted minute 30, 60 and 144 frames a second are 0.03 m from steps of 1/1920 s.

### Tests

| # | What | Expected, and from where | Broken on purpose |
|---|---|---|---|
| 6 | The seven steady speeds: the climb set, no key, 300 s | the same roots, to 0.05 m/s; the climb is the same number at the end | the lift's drag left out; the weight left out |
| 7 | D held, and A, at full motor | bank 60°, 59.34 m/s to 0.1, 16.41 degrees a second to 0.05, as before | `load` left out |
| 8 | The scripted minute (below) at 30, 60 and 144 frames a second | (516.41, 3270.81, -2.63) to 0.3 m, 59.70 m/s to 0.02: the model in steps of 1/1920 s | one step a frame (0.95 m off); the new rate in place of the mean (3.5 m off) |
| 8b | One step: way and turn, by hand from the mean of the old and the new bank and climb | see the test | the new bank, the new climb |
| 9 | S held without motor for 120 s, alone and with D | never below 25.0 m/s (the model: 26.24 and 25.28), below 30 at some time | the climb's limit by speed left out |
| 10a | No key for 60 s, from a bank of 20° and a climb of 4° at 75 % | bank, climb and motor are the same numbers | bank or climb that goes back to level |
| 10b | A key for T, then none for 1.5 s | by hand, rate x T, to 0.01°: D 0.5 s 22.5°, A 0.5 s -22.5°, S 0.5 s 10°, W 1 s -20° | signs; a rate that is not let go |
| 10c | D held | never above 60.01°; 57° after 1.7 to 1.95 s (the model: 1.83) | the easing left out |
| 13 | Both of two opposite keys; E and Q | nothing changes; by hand 0.4 s: 85 and 65 %, 5 s: 100 and 0 % | exchanged; no limit |
| 11, 12, 14 | as they are, with the climb set in place of an aim | | as before |
| 15, 16 | step 5's, as above | | |

The script of test 8, from `start_flight` at (0, 0, 0), heading 0 (from second: keys, motor set at that moment): 0: none, 0.75; 3: D; 3.5: none; 12: A; 12.5: none; 15: W; 15.5: none; 22: S, 1.0; 23: none; 30: A; 31: none; 36: D; 37: none; 40: W, 0.5; 41: none; 50: D and S; 50.5: none.

`--smoke`: each of D, A, W, S, E and Q does what it says; with the key let go, bank, climb and motor stay for 30 frames; motion of the mouse, a click and the wheel change nothing, and the window has not taken the mouse; the plane is drawn (the picture differs where it stands, and `F12` shows it). The mouse's checks go.

**Out of scope:** the arrow keys, a key that levels the plane, a choice between mouse and keys, a gamepad, looking around, a tilting horizon.

### Execute notes of round 1b

Built 2026-12-26 in 39 minutes with step 5. Debug (hook) and release pass, 942 tests; `--smoke` in both, 109 checks; `--check-shading`. 34 breaks in the tests and 36 in the smoke checks were caught, each by its own check.

- Test 8 did not catch "the new bank in place of the mean" (0.2 m off): the figure in the plan belonged to the rate. The table is corrected, and 8b was added for the bank and the climb.
- The plane has 158 triangles, not about 100. Test 15 checks the volume of each of its five parts, since one part inside out would pass a check of the total.
- `line_of_flight` in `core/flight` is used by the camera and the plane.
- The pointer shows over the message of a problem, which has a button.
- No check covers the ridge that hides the plane; `out/s49c/round1b/sheet.png` shows it.
- A scripted flight by keys in the throwaway copy (1920 x 1200, unseen, `glFinish` after each frame, not step 7's table): 512² median 11.1 ms, 95 % 16.5, slowest 22.5; 4096² median 8.6, 95 % 31.3, 99 % 33.1, slowest 52. No patch was coarser.

**The user's second flight, by keys, 2026-12-26:** "I did fly and its quite cool." The flight is accepted as it is. Better flight mechanics (yaw, roll and pitch, researched from flight simulators, with no fixed limit to the angle up and down) are a step of their own: S49d in `IMPLEMENTATION.md`.

### Execute notes of round 2 (steps 6 and 7)

Built 2026-12-26 in 60 minutes, about half of them waiting for other sessions' jobs. Debug (hook) and release pass, 942 tests; `--smoke` in both, 109 checks; `--check-shading`, where only the lines of "finer ground" changed (691,449 pixels compared in place of 564,364, largest difference 1).

- The two views are added in a function of their own (`flown_over_scene`): two coloured scenes are made from `fine_scene` and would have got them too.
- Both faults of the plan were caught, each by its own view: the near plane 100 times as far (tried with either view alone) and the pitch held at 0 (only the view that looks up sees it). Of seven more faults put into the free camera's path three were caught: the eye of the level choice 20 m off, its height 30 m off, the haze's eye 500 m too high. Not caught: the haze's eye 20 m too high (too little haze so near), a near plane 10 times as far (from 8 m up the nearest ground in the picture is about 19 m away), the sky turned level and north (the sky is never compared, `shading_check.hpp`). One more was no fault (a height that is 0 there).
- In the table the 600 m ahead are taken along the way flown, every 10 m; the nose follows a sine, 53 degrees a second at most. With 1 tile a frame in place of 48 the share drawn coarser rises from 0 to between 21 and 89 %, so the figures are not blind.
- Unseen first run at 512²: 95 % of the frames within 19.0 ms straight, 26.4 turning, 19.6 swinging, 22.4 at 120 m/s; 0 % coarser.

### Execute notes of the clean-up and the merge with S63

- `/simplify` found little: one `shown_eye` for the app and `--frame-times`, the ground under the plane kept with the flight, one take-off for the smoke checks. The picture check gave the same lines before and after it.
- S63 (the sea that falls and rises) reached `main` first. `detail_view` now takes any eye and the level of the sea. The flight itself needed nothing: it meets the drawn levels, which follow the sea.
- Two things merged without a conflict and were wrong. The plane's haze was counted from height 0 and not from the drawn sea; a test in `test_plane_shape.cpp` holds it. `moved_by` left the free camera up when it lowered a scene. The picture check did not notice, since both of its pictures used the same camera, so it now also compares the flying view with that of the lowered scene.

Reviews of 9680c2f (`/code-review` and Codex), where the code differs from the plan and stays so:

- `Esc` closes an open list before it gives up a start, as it does everywhere else, since Dear ImGui closes the list itself. The README says so.
- `ground_shown` has its own rectangle, from the same cell centres as `place_ahead`, and does not share that of `spot_at`. They can differ in the last bit of a double, at the edge itself.
- The haze on the plane follows the rule of the ground also far below the sea. Beside the map, at heights 20x and 1 km under the sea, it hides the plane; at 2x it stays under 1 %.
- `--frame-times` doesn't say when the GPU has no room for tiles, but then "tiles a frame" is 0.

Measured on ed3a6f9 (`--frame-times`, Iris Xe, 1920 x 1200, alone on the computer, the branch and `main` in turn):

- In flight, 95 % of the frames, straight / turning / nose swinging / fast: 18.8 / 26.9 / 20.0 / 23.2 ms at 1024² (the slower of two runs), 24.4 / 30.6 / 27.0 / 27.0 ms at 4096². The limit is 33 ms. The slowest single frame took 37.7 ms. No patch was drawn coarser than wanted.
- Orbit cameras, the 32 medians added up: 231.7 ms and `main` 232.3 at 1024² (the lesser of two runs each), 311.9 and 311.4 at 4096² (one run each). Four orbit pictures have the same bytes as `main`'s.
- Six rules broken on purpose after the reviews' fixes. One was missed, the ground of the cells in place of the finest, as both were equal where the flight began. The check now compares them at 199 places, and all six are caught.

Review of the whole step by the `reviewer`: no wrong result in flight, drawing or the run. Where the code differs from the plan and these notes did not say so:

- A waiting start asks only that the worker is idle, not also that `shown_steps` is `status.steps`. The worker counts as idle only when no picture is due, and after a picture that failed the plan's rule would wait for ever.
- `ground_shown` takes the level of the cells while the GPU has no room for the finer ground, since that is what is drawn then.
- `FreeCamera` has no `operator==`; nothing compares two of them.
- Codex's wording of the tooltips and keys replaced the plan's. The bar and the button Fly name the same wait differently ("finishing step...", "waiting for the time step to finish").
- Fixed after it: the help said that the wings level out when the plane is too slow, but it only tilts less (about 26 degrees are left at the slowest). The check of the crash message now has limits on both sides, 1.3 and 2.0 s, and a check sees that the run stays held while a start waits. All three rules were broken on purpose and caught.
- Still without a check: the pause while the window has no focus, and a page or a new map that ends a flight.
