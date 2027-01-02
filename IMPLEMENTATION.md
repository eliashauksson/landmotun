# Implementation plan: getting landmotun started

Status: approved 2026-11-30. Progress is tracked in `STATUS.md` (created in S1).

## Context

`PLAN.md` holds the decided architecture (decision log at the top). This plan turns its first four milestones into one-session steps:

- **M0:** walking skeleton
- **M1:** terrain generator with 2D view
- **M1b:** basic 3D view
- **M2:** rivers and lakes on static terrain

**Claude writes the code; you review it and run it.** Each step is a task specification with:
- a goal and tasks
- the files involved
- pitfalls Claude must handle, which your review should check
- an exact "done when" check, which Claude runs and shows you

Each step is sized so you can review and check it in one 1–2 hour session.

When this plan was written, the folder held only `PLAN.md`. git and Python 3.12 are installed. CMake, Ninja, pkg-config, numpy, matplotlib and every X11, Wayland, GL and audio development package are missing. The desktop session is Wayland, with XWayland available.

**Estimate:** 22 steps including three buffer steps, so roughly 15–22 sessions. That is within PLAN.md's 13–22. Some steps will take less than a session to review. Treat it as a rough guess.

"Own" or "your own" in the steps means written in this project rather than taken from a library (decision D13).

Step 0 starts only when you say so.

---

## How every session runs

`CLAUDE.md` says which way a piece of work goes. The skill `step` in `.claude/skills/` takes a step from plan to merge ("do S48") and has the speed step and the buffer step that end a milestone. Where the drafts and records below say "plan session" and "execute session", read planning and building: from S45 to S47c a step had two sessions, planned on Fable and built on Opus.

**Each milestone ends** with a speed step, an in-depth performance optimization (since 2027-01-01), then a buffer step, a git tag (`m0`, `m1`, `m1b`, `m2`) and a short review with Claude.

## Project layout

```
landmotun/
  README.md  CMakeLists.txt  CMakePresets.json  PLAN.md  IMPLEMENTATION.md  STATUS.md  HISTORY.md  THIRD_PARTY.md
  CLAUDE.md
  .claude/          stop hook, settings and skills of Claude Code
  configs/          default.toml and test configs
  src/core/         lm_core: Field2D, RNG, hashing, math, timers, ledger  (no SDL or GL)
  src/sim/          lm_sim: noise, terrain, boundaries, routing          (core only)
  src/io/           lm_io: config reader, PGM/PNG output, snapshots      (core, stb)
  src/render/       lm_render: OpenGL views and shaders                  (core, sim, glad)
  src/session/      lm_session: the app's map and simulation thread      (core, sim, io)
  apps/lmcli/       headless command-line tool    -> links core, sim, io only
  apps/landmotun/   SDL3 + Dear ImGui sandbox app
  shaders/          GLSL files, loaded at runtime
  tests/            Catch2 tests                  -> link core, sim, io, session only
  tools/codex-*     Codex writing and review scripts, rules, fence and tests
  tools/python/     lmio.py, check scripts, plots; requirements.txt; .venv/ (gitignored)
  third_party/      glad/, stb/ (vendored, committed); SDL3, ImGui, Catch2 via FetchContent
  docs/models/      one model card per process
  docs/images/      the pictures in README.md
  docs/plans/       one plan file per step, from S45
```

**The D2 engine boundary is enforced by the build.** `lm_core`, `lm_sim`, `lm_io` and `lm_session` have no SDL or GL dependency. `lmcli` and the tests link only those libraries, so a stray GL include fails the build. All executables go to `build/<preset>/bin/`.

## Defaults I chose (say if you want otherwise)

| Area | Default |
|---|---|
| Tests | **Catch2 v3**. |
| OpenGL loader | **glad2**, with generated files committed. |
| 8-bit PNG | **stb_image_write**. |
| Library versions | Pin each to its current release tag when added. Record the tag and licence in `THIRD_PARTY.md`. |
| Config files | **A self-written reader for a strict subset of TOML**: sections, `key = number, string or bool`, comments. Python's built-in `tomllib` reads the same files. D13 didn't put a config library on the borrow list. The alternative is toml++, if you'd rather not review a self-written parser. |
| 16-bit heightmaps | **A self-written 16-bit PGM writer.** stb can't write 16-bit PNG. Scale and offset go in a small `.toml` file alongside. |
| Map definition | Width in metres plus cell counts `nx × ny`. Cells are square: `dx = width_m / nx`. |
| Naming | C++ namespace `lm`; snapshot extension `.lmsnap`. |
| Reproducibility | `-ffp-contract=off`; never `-ffast-math`; never `std::` random distributions, whose output differs between library implementations. Golden hashes are recorded per build preset. |
| Command queue (D12) | **Not in these milestones**, since nothing edits a running world yet. It arrives in M3. |
| Multithreading | One `std::thread` pool since the speed step (rules in `src/core/parallel.hpp`). Results are the same for any number of threads. |

---

## Step 0: One-time setup (about one session)

- Install the build tools and SDL3's dependencies. sudo needs your password, so run this in your own terminal. A password prompt may not work through `!` in Claude Code. git already has your name and email set, so committing will work.
  ```
  sudo apt install cmake ninja-build pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev libudev-dev libdbus-1-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libibus-1.0-dev
  ```
  - The audio packages are included now. Otherwise adding engine audio later would force an SDL rebuild.
  - Missing Wayland or audio headers do **not** cause an error. SDL quietly builds without that backend.
- **Done when:** `cmake --version` shows 4.x, `ninja --version` works, and `pkg-config --modversion wayland-client x11 egl` prints three versions.
- **Watch out for:** apt's CMake is version 4.2. If a fetched dependency fails with a `cmake_minimum_required` error, configure with `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`.

## M0: Walking skeleton (3 steps)

### S1: Repository and build skeleton
- **Tasks**
  - `git init` on branch `main`. Add `.gitignore` covering `build/`, `tools/.venv/` and `out/`.
  - Top-level `CMakeLists.txt`: C++20 with `CMAKE_CXX_EXTENSIONS OFF`, `compile_commands.json` exported, executables in `build/<preset>/bin`.
  - `CMakePresets.json` with two presets:
    - `debug`: `-O1 -g` (`-O0` until 2026-12-19; the tests take a quarter of the time), AddressSanitizer and UBSan.
    - `release`: `-O2` (`-O3` since the speed step).
  - An INTERFACE target `lm_warnings`: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` and `-ffp-contract=off`.
  - `lm_core` with `lm::version_string()`, using a header CMake generates with the git commit hash.
  - `lmcli` supporting `--version`.
  - `STATUS.md` template with sections: Current step, Done, Next action, Open questions.
- **Files:** `CMakeLists.txt`, `CMakePresets.json`, `src/core/`, `apps/lmcli/`, `STATUS.md`, `.gitignore`.
- **Done when:**
  1. `cmake --preset debug && cmake --build --preset debug && ./build/debug/bin/lmcli --version` prints the version and git hash.
  2. A fresh `git clone` into a temporary folder configures and builds the same way.

### S2: Tests, grid type, random numbers
- **Tasks**
  - Catch2 v3 via FetchContent, with `catch_discover_tests` so `ctest` finds them.
  - `Field2D<T>`: `nx`, `ny`, `dx` in metres, an origin, row-major `std::vector<T>`, `index(i,j)`, `at(i,j)`, and the world coordinates of each cell centre.
  - Your own RNG: SplitMix64 for seeding and hashing, xoshiro256\*\* for random streams, and your own `uniform01()` built from the top 53 bits.
  - FNV-1a 64-bit hash over a field's bytes, used for golden tests.
- **Reference:** the reference C code at prng.di.unimi.it, for known-answer test values.
- **Done when:**
  1. `ctest --preset debug` passes, including known-answer tests for SplitMix64 and xoshiro256\*\*.
  2. A deliberately wrong expected value makes `ctest` fail. Revert it afterwards.

### S3: Image output and a Python check (closes M0)
- **Tasks**
  - Vendor `stb_image_write.h` into `third_party/stb/`. Wrap it as `lm::write_png8`.
  - Write your own `write_pgm16`: P5 format, maxval 65535, big-endian, as the Netpbm spec requires. The scale and offset go in a `.toml` file alongside.
  - Add `lmcli test-image out/`, which writes `gradient.png` and a known test pattern as `pattern.pgm`.
  - Create the Python venv: `python3 -m venv tools/.venv`, install numpy and matplotlib, and pin them in `tools/python/requirements.txt`.
  - Write `tools/python/lmio.py` with `read_pgm16()`, plus `check_pgm.py`, which asserts the exact pattern values.
- **Done when:**
  1. `./build/debug/bin/lmcli test-image out/` writes both files.
  2. `gradient.png` opens in an image viewer.
  3. `tools/.venv/bin/python tools/python/check_pgm.py out/pattern.pgm` prints `OK`.
  4. Tag `m0`.

## M1: Terrain generator with 2D view (8 steps)

### S4: Gradient noise
- **Tasks**
  - Your own 2D gradient noise in the style of Perlin's "Improving Noise" (2002).
  - Choose lattice gradients with a stateless integer hash of `(ix, iy, seed)`, using the SplitMix64 finaliser. This needs no permutation table.
  - The noise is a pure function of world coordinates in metres divided by a wavelength. That way a different cell count resamples the same terrain.
  - Add `lmcli noise-image`.
- **Watch out for:** in S6, drop or fade out fBm octaves with a wavelength below 2·dx, the Nyquist limit. Otherwise the 512² vs 1024² comparison shows aliasing differences that aren't real.
- **Tests:**
  - Same seed gives the same output.
  - Values are zero at lattice points.
  - Values stay within a bound.
  - A small step in position gives a small change in value.
  - Different seeds give different noise.
- **Done when:** the tests pass, and the single-octave PNG looks smooth, without visible grid-aligned patterns.

### S5: Config reader
- **Tasks**
  - Parse the strict TOML subset into a typed structure.
  - Report errors with line numbers.
  - **Treat unknown keys as errors**, which catches typos.
  - Put units in key names, e.g. `width_m`, `relief_m`, `wavelength_m`.
  - Write `configs/default.toml`.
- **Done when:** the parser tests pass (valid file, each error type, unknown key), and `python -c "import tomllib; tomllib.load(open('configs/default.toml','rb'))"` reads the same file.

### S6: Terrain generation command
- **Tasks**
  - fBm built from your noise, with octaves, lacunarity, gain, base wavelength in metres and relief in metres.
  - A `World` struct holding `bedrock` and `sediment` as `Field2D<double>`. Sediment stays zero for now.
  - A CPU hillshade for the PNG preview. Compute slopes with the real `dx` in metres; Horn (1981) is a good reference.
  - `lmcli generate configs/default.toml --out out/` writes:
    - a 16-bit PGM
    - hillshade and colour PNGs
    - the resolved config, including seed and program version
  - Golden test: a fixed config at 256² must give a recorded field hash.
  - Start the model card `docs/models/terrain-noise.md`.
- **Done when:**
  1. The golden test passes in both presets. If debug and release differ, investigate before accepting.
  2. The same map width at 512² and 1024² visibly shows the same landscape.

### S7: Snapshots
- **Tasks**
  - Your own `.lmsnap` format. It contains:
    - a magic word and format version
    - the program version and an endianness marker
    - the grid (`nx`, `ny`, `dx`, origin)
    - simulation time as double seconds
    - the RNG state and the embedded config text
    - a table of named fields with type, offset, length and checksum
    - the raw little-endian data
  - Because fields are named, adding fields later doesn't break old files.
  - Add `lmcli generate --save` and `lmcli info file.lmsnap`.
  - Write `read_snapshot()` in Python, returning numpy arrays, and `tools/python/inspect_snapshot.py`.
- **Done when:**
  1. The round-trip test is bit-exact.
  2. A wrong magic word, or a newer format version, gives a clear error.
  3. The Python script lists the fields and plots the bedrock.

### S8: Window, OpenGL and UI
- **Tasks**
  - SDL3 via FetchContent.
  - Dear ImGui via FetchContent. It has no CMake file of its own, so add its sources and the `sdl3` and `opengl3` backends to a target yourself.
  - Generate a GL 4.6 core loader with glad2 in the venv, into `third_party/glad/`. Record the exact command in `THIRD_PARTY.md` and check the flags against glad2's README.
  - New target `lm_render`, and the app `landmotun`.
  - Request a GL 4.6 core context. In debug builds, enable `glDebugMessageCallback`.
  - At startup, log `SDL_GetCurrentVideoDriver()`, `GL_RENDERER` and `GL_VERSION`.
  - **Exit with a clear message if the renderer is llvmpipe** (allow an override flag).
  - Show the ImGui demo window, with vsync on.
- **Done when:**
  1. `./build/debug/bin/landmotun` opens a window.
  2. The log shows the video driver (`wayland`, or `x11` through XWayland; note which) and the Iris Xe renderer.
  3. Closing the window exits with no sanitizer reports from **our** code.
- **Watch out for:** LeakSanitizer often reports leaks inside Mesa, D-Bus and other system libraries when an SDL or GL app exits. Add a suppressions file, `tools/lsan.supp`, for those libraries. Sanitizer builds of the app point to it through `__lsan_default_options()`, because `LSAN_OPTIONS` in a preset would not apply to a directly run app. Never suppress leaks from our own code.

### S9: 2D map view
- **Tasks**
  - Upload elevation as an R32F texture. This float32 copy is **for display only and never written back** to the simulation.
  - Draw a full-screen triangle using `gl_VertexID` and an empty VAO.
  - The fragment shader does a colour ramp plus hillshade from neighbouring texels, with `dx` passed in as a uniform.
  - Pan by dragging, zoom with the wheel around the cursor, keep the aspect ratio correct.
  - Show FPS in ImGui.
- **Done when:**
  1. A 2048² map runs at 30 fps or more.
  2. The shading matches the CPU hillshade PNG.
  3. Pan and zoom are smooth.

### S10: Controls, probe, save and load in the app
- **Tasks**
  - An ImGui panel with the config fields, plus buttons for Generate (shows elapsed time), Save, Load and Export.
  - A probe: hovering shows the cell `(i,j)`, x and y in km, and elevation in metres. Read elevation from the CPU's double field, not the texture.
  - The app and `lmcli` call the same `lm_sim` and `lm_io` functions.
- **Done when:**
  1. Width and cell counts can be changed in the UI.
  2. A snapshot saved in the app loads with `lmcli info` and in Python.
  3. The probe value at a cell equals what Python reads from that cell.

### S11: Buffer and M1 review
- Finish any overruns and tidy up.
- Complete the model card.
- You review the whole milestone, then tag `m1`.

## M1b: Basic 3D view (4 steps)

### S12: Your own vector and matrix math
- **Tasks**
  - `vec2`, `vec3`, `vec4` and `mat4` in `src/core/`. Store matrices column-major, to match GL.
  - `dot`, `cross`, `normalize`, multiplication, inverse, `perspective` and `look_at`.
- **Done when:** the tests pass:
  - hand-computed values
  - known points project to the expected NDC coordinates
  - `M·M⁻¹ ≈ I` within tolerance

### S13: Terrain mesh and orbit camera
- **Tasks**
  - Toggle between 2D and 3D views.
  - Generate the grid mesh in the vertex shader from `gl_VertexID` plus the height texture, so no vertex buffer needs uploading.
  - Choose a stride that keeps the mesh at about 1024² vertices or fewer (2048² maps use stride 2, 4096² use stride 4).
  - Orbit camera: azimuth, elevation, distance and target, all controlled with the mouse.
  - Depth test, with the near plane set to about 1/1000 of the camera distance.
- **Done when:** a 100 km map orbits and zooms without holes or z-fighting.
- **Watch out for:** if z-fighting shows on large maps, switch to reversed-Z: `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`, a `GL_DEPTH_COMPONENT32F` framebuffer and `glDepthFunc(GL_GREATER)`.

### S14: Lighting and true scale
- **Tasks**
  - Compute normals from height-texture differences, using the real `dx × stride`.
  - A sun light (Lambert plus ambient).
  - Colour by elevation and slope.
  - A sea plane at sea level.
  - **Vertical exaggeration defaults to 1×** (2× since 2026-12-08, see `PLAN.md`, Later decisions). When it isn't 1×, show it on screen.
- **Done when:**
  1. The light direction matches the 2D hillshade.
  2. A 2048² map runs at 30 fps or more.
  3. A 4096² map runs.

### S15: Haze, screenshot and M1b review
- **Tasks**
  - Distance haze and sky colour.
  - A camera reset key.
  - Screenshot to PNG via `glReadPixels`.
- Then tag `m1b`.
- **Done when:** PLAN.md's M1b check passes: you can orbit and zoom the M1 terrain, and the 2D view still works.

## M2: Rivers and lakes on static terrain (6 steps)

### S16: Boundaries and depression filling
- **Tasks**
  - A `[boundary]` config section setting each edge to `outlet` or `closed`, as decided in D11.
  - **Require at least one outlet edge.** A fully closed map is a config error until evaporation arrives in M6.
  - **Base level.** Outlet edge cells keep their elevation as a fixed base level. M3's erosion solver holds them fixed.
  - **Sea.** Cells at or below sea level that connect to an outlet edge count as sea and are also base-level cells. River and lake overlays are hidden there. This keeps routing consistent with the S14 sea plane.
  - Priority-Flood on doubles, from Barnes, Lehman & Mulla (2014):
    - Seed the queue with the outlet edge cells and the sea cells.
    - Use 8 neighbours.
    - Break ties deterministically: by elevation, then by index.
  - Outputs: `filled`, which is the true water surface, and `lake_depth = filled − z`.
  - Add a lake-depth overlay to the 2D view.
- **Tests** on small hand-made grids:
  - a single pit, nested pits, a pit next to an outlet, a plateau
  - closed edges send water to the open edge
  - a below-sea-level basin connected to an outlet is sea; one cut off from it is a lake
  - `filled ≥ z`
  - filling twice gives the same result as filling once
- **Done when:** the tests pass, and the overlay shows lakes on generated terrain.

### S17: Flow directions and drainage order
- **Tasks**
  - A separate routing surface built with Priority-Flood+ε, so flat areas drain. Use ε of about 1e-6 m, and report the largest height ε adds.
  - Find each cell's receiver with D8 steepest descent, measuring diagonal distances as √2·dx. Outlet edge cells are their own receivers.
  - Build donor lists and the **stack order** from Braun & Willett (2013). The implicit erosion solver in M3 needs it.
- **Reference:** Braun & Willett (2013), section 2, which is useful during review.
- **Tests:**
  - Following receivers from any cell reaches an outlet, with no cycles.
  - The stack contains each cell exactly once, and every cell comes after its receiver.
  - On a tilted plane, receivers point downhill.
- **Watch out for:** build the stack with an explicit array, not recursion. At 4096², recursion would overflow the call stack.

### S18: Drainage area, discharge and water ledger
- **Tasks**
  - Walk the stack in reverse to accumulate drainage area in m².
  - Uniform rain from `rain_m_per_yr` gives discharge in m³/s.
  - A reusable `Ledger` with inputs, outputs, storage and a residual. Use **compensated summation** (Kahan or Neumaier). Plain summation over 16 million cells can exceed the target from rounding alone.
  - **Water balance check:** total outlet discharge equals rain × map area, with a relative residual below 1e-12.
  - Add `lmcli route`, which prints the ledger.
  - Save the new fields in the snapshot.
- **Tests:**
  - On a ramp with closed sides, area grows linearly downslope.
  - A symmetric cone gives symmetric drainage.
  - The ledger closes on random terrain.
- **Done when:** the tests pass, and `lmcli route` reports a residual of 1e-12 or less.

### S19: River and lake display
- **Tasks**
  - Overlays for log drainage area or discharge, with a river threshold slider.
  - Lakes as a water surface at the `filled` height, in both 2D and 3D.
  - The probe shows area in km², discharge in m³/s, lake depth and flow direction.
- **Done when:**
  1. Rivers form branching networks that end at outlet edges.
  2. Lakes sit in basins.
  3. Probe values match Python.

### S20: Independent check and timing
- **Tasks**
  - A naive Python version of fill, D8 and area, written from the definitions rather than translated from the C++. Use the same tie-break rule.
  - Compare it exactly with the C++ results on a 64² snapshot.
  - Per-process timers (`ScopedTimer`).
  - Record timings at 512², 1024², 2048² and 4096² in `STATUS.md`.
  - If 4096² is slow, profile with `perf`.
- **Done when:** the comparison script prints `OK` and the timing table is recorded.

### S21: Buffer and M2 review
- Write the model card `docs/models/flow-routing.md`. It covers:
  - the method and units
  - D8 grid bias
  - lakes always full, since there's no evaporation yet
  - valid cell sizes
- Tag `m2`.
- Claude drafts the M3 steps for your approval.

## M3: Landscape evolution (7 steps)

Written in S21 and approved on 2026-12-01.

PLAN.md's check for M3: steady-state slope–area and knickpoint tests pass, and a time-step and resolution study is written down.

**Decided while drafting (2026-12-01)**
1. **Lakes:** the lake surface is the local base level. Lake cells don't erode and only rise with uplift. A river entering a lake cuts down no further than the water surface. Spills still erode.
2. **Uplift:** one uniform rate. Maps of uplift come later.
3. **Order:** geological mode in the app (S25) comes before hillslope diffusion (S26).
4. **Sediment:** left to M4. Eroded rock leaves the system and is recorded in the ledger. `sediment` stays zero, and the question of what the exported `bedrock.pgm` holds waits.

**Defaults, approved with the steps**
- Erosion uses **drainage area**, `E = K·A^m·S^n`, which gives the standard analytic tests. So rain does not affect erosion until M6 switches to discharge.
- **Base level** (sea and outlet cells) is neither uplifted nor eroded. The sea bed therefore stays still.
- Each step uses the fill, routing and drainage of the ground **at the start of the step**.

**Speed, from S20 (release, 51.2 km).** Fill, routing and drainage take 0.41 s at 1024² and 1.75 s at 2048², before any erosion or drawing. D10's target, a new picture at least once a second at 1024², therefore looks reachable, but with only about 2 steps per second at most. At 2048², one step alone takes longer than a second. Any speed-up must keep results bit for bit the same.

### S22: Time steps, uplift and the command queue
- **Tasks**
  - A function in `lm_sim` that advances a `World` by one step of `dt`. Time stays in seconds as double, with years of 365.25 days.
  - Config `[time] dt_yr` and `[uplift] rate_m_per_yr`. Follow the "every config key is required" convention in `STATUS.md`.
  - Uniform uplift of `bedrock` on every cell that is not base level.
  - A command queue (D12): timestamped commands, applied between steps. The first commands set the uplift rate and the rain.
  - A rock volume ledger in m³, using `lm::Ledger`: uplift in, erosion out (zero for now).
  - `lmcli run <config> [--from <file.lmsnap>] --years N --save <file.lmsnap>`.
- **Watch out for**
  - Write down what happens when `N` is not a whole number of steps, and when a command's time falls inside a step.
  - D14 says a snapshot holds the forcing. Once commands can change it, `--from` must not silently take old values from the config. Decide what is saved and which source wins.
  - The ledger's storage is a large sum, positive and negative heights cancelling, while one step's change is small. Set the residual limit from an error estimate and measurements, and write down why.
  - `world_from_snapshot` must restore everything a step needs.
  - New required keys reject older configs. Ask the user whether to leave that as before.
- **Tests:** uplift alone raises every cell that is not base level by rate × time and leaves base level unchanged; commands act at the stated time; the ledger closes; stopping, saving, loading and continuing gives bit for bit the same result as one run.
- **Done when:** the tests pass in both presets, and `lmcli run` prints a ledger within its limit.

### S23: Implicit stream power, n = 1
- **Tasks**
  - The solver of Braun & Willett (2013) along the S17 stack, downstream cells first:
    `z_new = (z_up + F·b) / (1 + F)`, with `F = K·dt·A^m / d`.
    - `z_up` is the height after uplift.
    - `b` is the receiver's base: its new height if it is dry, or its water surface from the start of the step if it is lake or sea.
    - `d` is `dx` or `√2·dx`.
  - No erosion on base-level cells, on lake cells, or where `z_up <= b`.
  - Config `[erosion]` with `k` and `m`. The unit of `K` depends on `m` (m^(1−2m) per year), so write it down.
  - Each step fills, routes and accumulates again. Eroded volume goes into the ledger.
  - Write the exact definition in the header, as for S16–S18.
- **Watch out for**
  - **Take slopes from the ground and water levels, never from the routing surface.** Its slopes on flats are made by ε (`docs/models/flow-routing.md`).
  - Receivers are chosen on the routing surface, so a dry cell may be at or below its receiver's base, e.g. on a plateau, or on a lake shore at the lake's level. Erosion must never raise a cell, so there is none where `z_up <= b`.
  - A lake's level lags the erosion of its spill by one step. Test what that does with large steps, including a river mouth left below the new lake level.
- **Tests:** a short channel computed by hand; no cell ends above `z_up`; `K = 0` gives S22's result bit for bit; base level unchanged; the lake rules on hand-made grids; very large steps stay finite and make no new low points on dry channels; the ledger closes.
- **Done when:** the tests pass, and `lmcli run` on the default map shows a closing ledger. Its hillshade is looked at by eye.

### S24: Analytic checks, then n ≠ 1
- **Tasks**
  - **Steady state.** For this scheme, a steady surface satisfies `K·A^m·(z − b)/d = U` on every eroding cell, whatever the step size. So the slopes follow `S = (U/K)^(1/n) · A^(−m/n)`. Test it on 2D terrain, with a stated test for when the run has become steady.
  - **Knickpoint speed.** On a single channel with constant area, a step in height moves upstream at `K·A^m` (n = 1). The solver must take the area as an input so a test can set it. Show that the error shrinks as `dt` and `dx` shrink. The scheme is first order, so the knickpoint smears.
  - A second version of one step in Python, written from the header, compared on a 64² snapshot as in S20. Aim for a bit-for-bit match. If `pow` or anything else prevents it, state the tolerance and the cause.
  - After those pass: config `n`, with a Newton iteration per cell and a safe fallback (for `n < 1` the derivative is unbounded at zero slope). `n = 1` keeps the direct formula, bit for bit.
- **Watch out for:** D8 receivers can keep switching between steps, so a 2D run may not settle completely. If so, report it, and don't loosen the test until it passes.
- **Done when:** the steady-state and knickpoint tests pass, and the Python comparison prints `OK`.

### S25: Geological mode in the app
- **Tasks**
  - Play, pause, single step and speed controls, with the simulated time on screen.
  - The simulation runs on a worker thread. The UI draws from its own copy of the map, and changes go through the command queue.
  - Generate and Load use the worker too, which ends the window freeze (S11, S19). This doesn't make them faster.
  - Put the thread handover in a library without SDL or GL, so tests can use it.
- **Watch out for**
  - All GL calls stay on the UI thread.
  - Save, Export, Load and quitting during a run need defined behaviour.
  - Add a ThreadSanitizer preset. It can't be combined with AddressSanitizer.
  - Measure the time each picture takes: simulation, copy and upload.
- **Done when:**
  1. A run through the handover gives bit for bit the same result as `lmcli run`.
  2. The tests are clean under ThreadSanitizer.
  3. At 1024² in release, the picture updates at least once a second (measured).
  4. The window stays responsive during a 4096² Generate (you check).

### S26: Hillslope diffusion
- **Tasks**
  - Linear diffusion, `∂z/∂t = D·∇²z`, written as fluxes between neighbouring cells, so that what one cell loses the other gains.
  - The explicit limit is `dt <= dx² / (4D)`. Choose between substeps and an implicit solver from the number of substeps at realistic `D`, `dx` and `dt`, and show the numbers.
  - No flux through closed edges. Base-level cells stay fixed, and flux into or out of them goes into the ledger.
  - Config `[hillslope]` with the diffusivity in m²/yr, also in the app's panel.
- **Decide at the start of the step**
  - What happens at lake cells. Flux into them would be deposition, which belongs to M4.
  - Diffusion raises hollows on dry land too. Until M4, that material goes into `bedrock`.
- **Tests:** `D = 0` gives the result without diffusion, bit for bit; a sine-shaped surface between fixed ends decays at the known rate; the steady hill under uniform uplift is the parabola `z = U·x·(L − x) / (2D)`; rock volume is conserved; a symmetric start stays symmetric.
- **Done when:** the tests pass and the ledger closes with uplift, erosion and diffusion together.

### S27: Time-step and resolution study
- **Tasks**
  - The same map at several time steps and at 256², 512² and 1024², compared in Python: relief, height distribution, slope–area, lake area, drainage density, eroded volume, and how much receivers change between steps.
  - Say which time steps and cell sizes give stable statistics and which don't.
  - Model card `docs/models/stream-power.md`: equations, units, valid range, tests and limits, covering diffusion too.
- **Watch out for:** stable is not the same as accurate (PLAN.md §3.3). Results that change with cell size are a finding to report (PLAN.md §5).
- **Done when:** the study and its tables are written down, and the script that makes them runs.

### S28: Buffer and M3 review
- Finish any overruns and tidy up.
- You review the whole milestone, then tag `m3`.
- Claude drafts the M4 steps for your approval.

## Speed step (between S28 and S29)

Added 2026-12-04 at the user's request, while M4 waited for approval: make generating and running terrain as fast as possible, with results bit for bit as before. What was done is in `HISTORY.md`.

## M4: Materials and sediment (9 steps, and four added between them)

Drafted in S28. Approved by the user on 2026-12-05, with the real-land comparison added to S36.

Added 2026-12-06 (drafted for the user's approval): a check-up step before S30, an app smoke run before S31 and a 3D shading check before S33. They have no step numbers, as the speed step has none.

PLAN.md's check for M4: sediment is conserved, fans or filled basins appear, and the collapse test is not grid-patterned.

**Decided while drafting (2026-12-04)**
1. **Order of the sediment work:** river deposition, then lake filling, then the sea (decided 2026-12-03). Land made by a delta stays flat at sea level unless rivers can also deposit on land.
2. **Sea bed:** uplift comes from a map that fades offshore. Until then base level stays still, as in M3.
3. **Map edges:** sediment that reaches an outlet cell on the map edge leaves the map and is counted in the rock ledger.

**Defaults, approved with the steps**
- **Where the other steps go:** the uplift map just before the sea (S31), then two materials, rock hardness and slope collapse (S33 to S35).
- Deposition uses **cell counts** (`G / N` times the upstream net erosion, `N` the cells in the catchment), as erosion uses area. Rain enters both at M6.
- **No porosity:** a volume of sediment equals the volume of rock it came from.
- **Layers:** erosion and creep take sediment first, then bedrock. Whatever they put down is sediment. Only uplift raises bedrock.
- The research notes (`out/research/`, not committed) were not re-checked. A step that takes a formula from them checks it against the paper first.
- Implement from the papers' equations: fastscapelib and goSPL are GPL-3.0.
- Every process that depends on cell size is tested at two or more cell sizes (S27: results are not converged at 200, 100 or 50 m).

### S29: River deposition and two layers
- **Tasks**
  - The deposition term of Yuan et al. (2019) in the implicit stream-power solve: Gauss-Seidel passes over the stack until the largest height change between passes is below `1e-3·U·dt`, with a pass limit and an error when it is reached. Say what the limit is when `U = 0`. (Changed in review, 2026-12-05, both decided by the user: below 1e-4 of the larger of `U·dt` and the first pass's largest change; `PASSES`, `sim/erosion.hpp`.)
  - Config `[erosion] g`, 0 in every config. `g = 0` takes one pass.
  - Deposit goes into `sediment`. Erosion and creep follow the layer rule above. `advance` no longer refuses sediment.
  - Rock ledger: bedrock plus sediment; deposited volume and volume delivered to base level. The flux at each cell comes from the **final** height change, summed down the stack, so the ledger does not depend on how well the passes converged.
  - Sea and outlet cells still take what arrives. Lake cells pass it on.
  - `check_step.py` gains its own version.
- **Watch out for**
  - The paper proves convergence only for `G` up to about 1, and nothing for `n != 1`. Test `n = 0.5`, where the usual Newton damping over-relaxes.
  - No cell's sediment may go negative, and no flux may be negative beyond a stated rounding allowance.
  - With creep on, `g = 0` puts deposits into `sediment` instead of `bedrock`, so bit-for-bit equality with M3 holds only for the total height there. Say what rounding differs.
- **Tests:** a short channel by hand; steady slopes larger by `(1 + G)^(1/n)` at n = 1 and 2, at two cell sizes; the ledger closes; split runs match single runs.
- **Done when:** `g = 0` with `D = 0` gives the pinned hashes bit for bit; the tests pass; `check_step.py` agrees at G = 0 and G > 0; pass counts and time per step are reported at G = 0.1, 1 and 2.

## Check-up step (between S29 and S30)

Added 2026-12-06 at the user's request, after reading `STATUS.md`: "Not yet checked" had grown to about 20 entries, many from S16 to S28, and `CLAUDE.md`'s buffer-step rule would first fire at S37. M4 starts with an empty list.

- **Tasks**
  - Go through every entry under "Not yet checked" in `STATUS.md`, one at a time. For each: Claude runs it if it can be run without the window; the user tries it in the app if it needs eyes or a mouse. Claude prepares a short checklist of the app items first (which key, which control, what should happen), grouped so the user can work through them in one sitting.
  - Each entry ends in one of three ways: closed with the result written down (in `HISTORY.md`, as a record); moved to Known limits with the reason it stays unchecked; deleted because it no longer applies.
  - Anything that turns out broken is listed, not fixed in this step. The user decides which findings become fixes now and which go to Open questions.
- **Watch out for:** S25, S26 and S28 entries are about keys, mouse and tooltips that no test covers. The smoke step (before S31) is meant to cover part of them, so an entry it will cover may stay open until then if the user says so, with the reason written next to it.
- **Done when:** "Not yet checked" holds only entries added by this step's own findings, or entries the user chose to leave open for the smoke step, each with its reason; the summary lists how many were closed, moved and deleted, and every finding.

### S30: Lakes fill
- **Tasks**
  - Sediment reaching a lake stays in it up to the lake's remaining volume; the rest leaves at the spill. Each lake cell rises by the same fraction of its depth.
  - Creep into lakes adds to the same volume.
- **Watch out for:** lakes in a chain, and a lake that fills within one step. The fill must never pass the water surface.
- **Tests:** a closed basin fills to its spill level and no higher; the excess leaves at the spill; a chain of lakes fills in order; the ledger closes.
- **Done when:** the tests pass, and a long run of the default map is compared with the known limit "lake cells never erode" (S23).

## App smoke run (between S30 and S31)

Added 2026-12-06 at the user's request. S31 to S34 add more app controls (the uplift map, sediment display, hardness), and each one added entries to "Not yet checked". A scripted run of the app's main paths turns part of that list into one command, like `--check-shading` does for the map shader.

- **Tasks**
  - `landmotun --smoke`, in the style of `--check-shading` (`apps/landmotun/main.cpp`): needs a GPU, so `ctest` does not run it. It opens the real window and drives the app through its own code paths:
    - Generate a small map, then Play for a few steps, Pause and Step.
    - Save, Load the saved file, Export, and check the loaded map equals the saved one and the exported files exist.
    - Key and mouse events pushed as SDL events: V (2D/3D), F1, F12, Home, wheel zoom, a drag, a right-drag against the map edge during a run.
    - Exit code 0 and a short line per check on success; a non-zero code with the failing check's name otherwise.
  - Work in a temporary folder under `out/`, never in the user's own save locations.
  - No sanitizer report from our code: the run is also done in the debug preset.
- **Decide at the start of the step:** how events reach the app's input code (SDL's event queue, so the real handlers run, versus calling the handlers directly), and what "a drag happened" can be checked by (the view's state after it).
- **Watch out for:** the check must fail when the feature breaks. Show that by breaking one thing on purpose (for example the V key's handler) and reverting. It will not see how things look, only that they run; say so in the README and in "Not yet checked".
- **Tests:** a unit test for any new helper that does not need a window (for example the checks' comparison of two maps). The smoke run itself is checked by hand, as `--check-shading` is.
- **Done when:** `landmotun --smoke` passes in the debug and release presets and reports each check, the deliberate break makes it fail, and the entries it now covers are moved out of "Not yet checked" with a pointer to `--smoke`. README's usage and limits list the new option.

### S31: Uplift map
- **Tasks**
  - Uplift per cell is the forcing's rate times a factor map, fading from 1 inland towards the sea. Sea cells are uplifted by their factor. Outlet cells that are not sea stay fixed.
  - The map is made once from the starting ground, is world state, and is saved in the snapshot. A file without it means factor 1 on land and 0 on base level.
  - Show it in the app.
- **Decide at the start of the step:** where the fade starts, its width, the offshore value (zero or slightly sinking), and the config keys.
- **Watch out for:** "Apply uplift" changes the rate, not the map. A sea cell lifted above sea level becomes land at the next step.
- **Tests:** the map without a fade gives M3's uplift bit for bit; the ledger closes with uplift on the sea bed; save, load and continue matches one run.
- **Done when:** the tests pass, and the sea area of the default map over 1 Myr is reported.

### S32: Deltas: the sea takes sediment
- **Tasks**
  - Each river mouth's volume is placed by an exact-volume fill outward from the mouth: a top rising gently inland and a steeper front below sea level, the last cell partly. Creep into the sea joins it.
  - A sea cell filled above sea level is land at the next step.
  - Volume that reaches an outlet cell on the map edge leaves the map.
- **Decide at the start of the step:** the two slopes and their config keys; the order of mouths that fill the same cells.
- **Watch out for:** D8 sends a river down one cell, so placing the load there alone builds a needle. Islands, cut-off sea (it becomes a lake) and a basin with no room left.
- **Tests:** a point source on a flat sea floor gives a fan of area close to volume over depth; turning the inflow 45 degrees changes area and shoreline length by only a few percent (set the limit from measurements); the ledger closes with export.
- **Done when:** the tests pass at two cell sizes, and a delta grows at a river mouth on the default map (you check in the app).

## 3D shading check (between S32 and S33)

Added 2026-12-06 at the user's request. Four rules exist in both C++ and GLSL and `ctest` covers only the C++ copy: the lighting normal, `drawn_level` with the water depth, the haze, and the 3D river coverage (`docs/conventions.md`, rendering). `--check-shading` covers only the 2D map shader. S33 adds sediment to the 3D view, which touches this code, so the check comes first.

- **Tasks**
  - Extend `landmotun --check-shading` to the 3D shaders: draw a small known world offscreen with the real terrain pipeline, and compare the pixels with a CPU reference built from the C++ copies (`mesh_normal`, `drawn_level`, `haze_amount`, `river_coverage`, the ramp and the sun).
  - The world has: a slope and a flat, a lake, sea, a river line (one straight and one diagonal), and ground far enough away for haze to matter.
  - Report the largest difference per rule, and a limit for each that comes from measurements (float32 against double), written down with why.
- **Decide at the start of the step:** whether the CPU reference is a function in `lm_render` or lives in the check only (it needs a second user to belong in the library); whether the river constants are passed as uniforms, which would remove those GLSL copies instead of testing them (the open question from S28).
- **Watch out for:** the check must fail when a copy drifts. Show that by changing one constant in each shader on purpose and reverting. Do not loosen a limit to make it pass; a difference you cannot explain is a finding. Screenshots are scene only (`docs/conventions.md`), so the check can read the same buffer.
- **Done when:** `landmotun --check-shading` prints OK for the map and for each 3D rule, a deliberate change of each GLSL copy makes it fail, and the Conventions' rendering group says `--check-shading` now covers the 3D shaders (and which rules it still does not). README's `--check-shading` row says what it compares.

### S33: Sediment and bedrock differ, and sediment is shown
- **Tasks**
  - Separate `K` and `G` for sediment and bedrock.
  - Sediment in the 2D map, the 3D view and the probe.
  - Decide what the exported `bedrock.pgm` holds (`docs/conventions.md`).
- **Decide at the start of the step:** the new config keys; how a cell that runs out of sediment within a step is solved.
- **Tests:** equal values give S32's result bit for bit; the steady slopes of each material.
- **Done when:** the tests pass and `--check-shading` is OK.

### S34: Rock hardness
- **Tasks:** bedrock `K` varies from cell to cell, as world state saved in the snapshot.
- **Decide at the start of the step:** where the pattern comes from (noise, bands or layers by height), and whether hardness changes with depth.
- **Tests:** uniform hardness gives S33's result bit for bit; the steady slope scales as hardness predicts; the ledger closes.
- **Done when:** the tests pass, and harder rock stands out in a run of the default map (you check).

### S35: Slope collapse
- **Tasks:** where a slope exceeds its material's limit, move material downhill until it does not, conserving volume. What lands is sediment.
- **Decide at the start of the step:** the method (talus relaxation after Musgrave et al. 1989, a nonlinear creep law after Roering et al. 1999, or landslide events), and the slope limits. A limit measured on real slopes does not carry over to 100 m cells (PLAN.md §3.3).
- **Watch out for:** grid patterns, many sweeps for large collapses (state a limit and the error), and the order of cells affecting the result.
- **Tests:** slopes below the limit stay bit for bit; volume is conserved; a collapsing pile is round to a stated tolerance and symmetric under the grid's rotations and mirrors; two cell sizes.
- **Done when:** the tests pass and the ledger closes with all processes on.

### S36: Sediment study, comparison with real land, and model card
- **Tasks**
  - S27's study with sediment: several time steps and 256, 512 and 1024 cells; delta area, lake filling, deposited and exported volume.
  - Compare with real land (added 2026-12-05 at the user's request): slope against drainage area, Hack's law (river length against area), drainage density and hypsometry, measured by the same code on a real elevation model (SRTM or Copernicus) and on our maps, side by side.
  - Model card for deposition, filling and collapse, with what the comparison shows.
- **Decide at the start of the step:** the dataset and the regions (not shaped by glaciers, which the model lacks); the cell size both are measured at; how a real height grid gets through our routing.
- **Watch out for:** the measures depend on cell size, so compare only at equal cell size. Real data comes in degrees and may include trees and buildings; lakes in it are flat. Check the data's licence; keep downloads in `out/`, not in git. This may need an extra session.
- **Done when:** the tables are written down, ours beside the real ones with the differences stated, and the scripts that make them run. There is no pass limit: the comparison reports how far off the maps are.

## Time-step step (between S36 and S37)

Added 2026-12-08 at the user's request, after S36 (`docs/studies/s36-sediment-real-land.md`). With rock layers and softer sediment, as by default, mean height at 1 Myr is 7 to 11 % lower with 1000-year steps than with 500, and about a third lower with 5000 (`g = 0`). With landslides off, one rock and one material together, 500 and 5000 years agree within 1 % (256², `g = 0`).

- **Tasks**
  - Show the cause before fixing it. The likely one, not proven: a cell keeps for the whole step the `k` and `g` of its cover (`sim/erosion.hpp`, THE TWO MATERIALS) and of its rock (`sim/geology.hpp`) at the step's start. Measure the rock layers and the cover one at a time.
  - Fix it, and write the changed definition in those headers and in `check_step.py`.
  - Rerun `study_sediment.py`, and update the study document, the model card, the README's limit and `STATUS.md`.
- **Decide at the start of the step:** the method (change `k` where a step cuts through a cover or a layer, substeps of the erosion, or another the measurements point to); how close short and long steps must come, as a number; how much slower a step may get.
- **Watch out for:** S33 tried a rule that changed material within a step: it was discontinuous, and with harder sediment the passes did not converge (`HISTORY.md`, S33). Deposition, `n != 1`, lake cells and the deltas must still work. Landslides also keep a cell's rock limit for a step. If the measurements point to another cause, stop and report it before changing numerics.
- **Tests:** uniform rock and one material give S36's results bit for bit; a step that cuts through a hard layer, and one that cuts through a cover, against many short steps; the ledger closes; `check_step.py` matches bit for bit.
- **Done when:** the tests pass, the study's 500 to 5000 year comparison meets the number set at the start, and what difference remains is written down. This changes numerics, so the review is `/code-review high`.

### S37: Buffer and M4 review
- Finish any overruns and tidy up.
- You review the whole milestone, then tag `m4`.
- Claude drafts the E1 steps for your approval (below, drafted 2026-12-09).

## E1: Engine check (2 steps)

Drafted in S37, approved 2026-12-09. PLAN.md's check for E1: a script creates, runs, edits and reads a world without the app. Decision D2 chose a simulation library with the app and `lmcli` as clients, and Python bindings "once the API settles (after about M4)". E1 is the first review of that interface: it tidies what two real clients show to be awkward and adds a script as a third client. It adds no process and no engine feature (PLAN.md §5, over-engineering: extract interfaces from working code).

**Where things stand (S37).** The clients of `lm_sim` and `lm_io` are `lmcli` (`run_command.cpp`), `lm_session`'s worker (`sim_thread.cpp`), 17 call sites in 11 test files, and Python, which only reads snapshots (`lmio.py`) and checks them (`check_*.py`). `advance` and `run` take the world, the boundary and four process configs one by one (erosion, hillslope, delta, landslides). A running world can be edited by two commands only: the uplift rate and the rain (`sim/commands.hpp`). Nothing in Python creates or steps a world.

### E1a: Interface review
- **Tasks**
  - Write down how each client creates, steps, edits, saves and reads a world, and where they repeat each other or work around the library. Output: `docs/engine-api.md`, a page per call chain, with what is stable and what is not.
  - Change what two or more clients would gain from, and nothing for a later use. The candidates the S28 and S35 reviews left: one struct for the process configs that `advance` and `run` take (two production callers and 17 test call sites); `StepReport` copied into `RunResult` field by field; `parse_stored_config`'s splices into old config text.
- **Decide at the start of the step:** which candidates are worth their churn; whether a snapshot should carry the run's process configs, so that `lmcli run --from` needs fewer arguments.
- **Decided** (user, 2026-12-09): only the one struct (`Processes`); the report copies and the splices stay (`docs/engine-api.md`, "Reviewed and left"). Snapshots do not carry the process configs.
- **Watch out for:** every change keeps results bit for bit (compare saved `lmcli run` outputs and `check_step.py`, as S37 did); a header's comments are the definitions, so move them with the code.
- **Tests:** the existing ones, edited for the new signatures; no new behaviour.
- **Done when:** `docs/engine-api.md` is written; the tests pass; saved outputs from before and after match bit for bit; `STATUS.md`'s lists of interface leftovers are cleared or kept with a reason.

### E1b: A script drives a world
- **Tasks**
  - A Python script, `tools/python/drive_world.py`, that makes a small world from a config, steps it, changes the uplift rate and the rain part-way, reads the fields and the rock ledger after each stage, and saves a snapshot; with the same config it matches `lmcli run` bit for bit.
  - Whatever `lmcli` or the library lacks for that, as small as it can be.
- **Decide at the start of the step:** the way the script reaches the library, from three:
  1. **`lmcli` as a subprocess plus `lmio`** (no new dependency; creating is `generate`, stepping is `run --from`; edits would need `lmcli run` to read commands from a file);
  2. **a C interface the script loads with `ctypes`** (PLAN.md D2 option B: no dependency, a stable surface to keep up);
  3. **a binding library** (pybind11: a dependency, a licence to record in `THIRD_PARTY.md`, and D13's rule on borrowing applies).

  Recommended: 1 first, because it needs no new library, and it shows what the API lacks; move to 2 only if the script cannot do its job through files.
- **Watch out for:** the script must not re-implement a process (`check_*.py` already do, as checks); a world saved and loaded through files must equal one stepped in memory; `lmcli run --from` takes its process configs from the config, not the snapshot (`docs/conventions.md`), so the script passes one.
- **Tests:** the script's comparison with `lmcli run` runs in `ctest` on `check-64`, like the other Python checks.
- **Done when:** the script runs and `ctest` runs it; its README section shows the calls; the decision is recorded in `PLAN.md`'s decision log.
- **Decided** (user, 2026-12-09): option 1. Edits are timed commands, `lmcli run --command <time_yr> <name> <value>`, in place of a commands file.

## M4b: Rivers and hillslopes (7 steps; S40 skipped)

Drafted 2026-12-10 at the user's request, after E1, for the user's approval. It comes before M5 (`PLAN.md`, decision log). PLAN.md's check for M4b: measured against real land before and after; fewer rivers side by side on plains; hillslope slopes within a number set at the start; the ledger closes.

**What the user sees.** After a run, once lakes have dried out and large sediment plains have formed, many rivers run side by side instead of merging into a few large ones, and they are too straight with odd angles. On real plains they merge into one large river (which then winds; that is M4c, which waits). Separately, S36 found hillslopes 1.2 to 2.6 times too steep at the median (`docs/studies/s36-sediment-real-land.md`).

**Likely cause of the rivers, not yet shown.** When M4b began, the default was `g = 0`, so rivers never deposited on land. The plains were made by two geometric rules: a filled lake was a flat bed at the spill level (S30), and a delta was a cone around its mouth rising inland at `topset_slope` (S32). Water crosses a flat along ε paths, straight and in D8's directions (`docs/models/flow-routing.md`, "Paths across lakes are much more biased"), and runs straight down a cone, radially, so rivers fan out and do not merge. Stream power barely changes ground at a slope of 0.001, and nothing moves a river sideways. On real plains, rivers build the plain themselves and are gathered along its lowest line.

**Defaults, for approval with the steps**
- Read first (S38), then measure (S39); build nothing for the rivers until the cause is shown. If it is not the lake beds and delta cones, stop and report.
- Every process that depends on cell size is tested at two or more cell sizes. The ledger closes with all processes on. A formula is checked against its paper before it is used. Implement from the papers' equations (fastscapelib and goSPL are GPL-3.0).
- The implicit solver keeps one receiver per cell (Braun & Willett 2013). Spreading flow, if chosen, feeds deposition only, never drainage area or the solve (user, 2026-12-10, after S38: split water works against one large river).
- Each step names at its start the frozen definitions and second definitions it touches (`docs/conventions.md`), and says which pinned hashes change.

### S38: Research: how others simulate plains, hillslopes and meanders
Added 2026-12-10 at the user's request. A deep research step: gather from the internet how rivers on plains, hillslopes and meanders are simulated, before any method is chosen. It covers both M4b and M4c, so that S41, S42 and M4c's design choose from what is known.
- **Tasks**
  - Search papers, model documentation and reviews, in geomorphology (landscape evolution models such as FastScape, Landlab, CHILD, CAESAR-Lisflood, goSPL, Badlands) and in graphics (terrain generation and erosion for games and film). Subagents may search in parallel (`deep-research` skill).
  - Questions, each answered with sources:
    1. How do models make rivers on low ground merge into a few large ones: depositional plains, flow routing on flats, spreading flow, avulsion, lateral erosion? What do they show, and at what cell sizes and time steps?
    2. How do filled lakes and deltas get a surface that rivers then cross: progradation from inlets, fan and topset rules, delta channels?
    3. Hillslope laws (linear and nonlinear creep, channel heads, landslide limits) and how they are solved stably at 50 to 200 m cells and 1000 yr steps; what real slopes they reproduce.
    4. Meanders at geological time steps: centreline migration (Ikeda, Parker & Sawai; Howard & Knutson), channel-belt or time-averaged forms, grid-based lateral erosion; how the line and the grid stay consistent, cut-offs, and what they cost.
    5. For each method: whether it keeps one receiver per cell for the implicit solver, what it does to the ledger, and whether it depends on cell size or time step.
  - Check every claim a later step will rely on against its paper (the notes in `out/research/` were never checked, M4). Record each source's licence where code is involved; GPL code is read for ideas only, never copied (M4).
  - Write `docs/research/m4b-m4c-methods.md` (committed, so later steps can cite it): per question, the options with sources, what each costs here, and a recommendation. Note what it means for S40 to S42 and M4c, and propose changes to their drafts.
- **Decide at the start of the step:** how wide the search goes (how many sources per question) and whether real-land data for S39 is chosen here.
- **Watch out for:** separate what a paper shows from what it claims; methods tuned for one cell size or for visuals only; a paper read through a summary is marked so.
- **Done when:** the document is written, every claim later steps use is marked as checked against its source, and the proposed changes to S39 to S49 are put to the user. No code changes.

### S39: Measure the plains and the hillslopes
**Done** (`docs/studies/s39-plains.md`). Decided at its start: three US plains in bare-earth 3DEP data; a river from 10 km²; low ground under a slope of 0.01; hillslope-only slopes added for S42. Found: the side-by-side, straight rivers are on delta ground. Current lakes hold 3 to 9 % of low-ground river cells at 1 Myr (one transient shallow lake held 16 % at 600 kyr), so S40 was the user's call: skipped.
- **Tasks**
  - Extend S36's comparison with measures of the rivers on low ground: how many rivers above a drainage-area threshold a line across a plain crosses; the share of river cells that are junctions; junction angles; how straight a river is over a set length (sinuosity); the distribution of flow directions.
  - Also (S38): on each line across a plain, the largest river's share of the drainage area crossing it; the distance between confluences; junction angles taken over several cells, each incoming branch's angle (θ1, θ2) on its own, as the published values are defined.
  - Run a default map until the plains form (S36's runs reached it by 400 to 800 kyr), saving snapshots along the way, and measure separately the rivers on ground that was lake or sea in an earlier snapshot (now lake bed or delta) and on the rest. That shows whether the side-by-side rivers sit on filled lakes and delta cones. The lake fill and the deltas have no off switch, so mark the ground in the study script from the snapshots, with no new config key or stored field.
  - Real plains not shaped by glaciers, measured through the same routing at the same cell size, so D8's staircase cancels in sinuosity and junction angles.
  - Report those rivers separately for each kind of ground, a cell taking the first class that fits (S38, `docs/research/m4b-m4c-methods.md`): current lakes; dried lake beds (including sea once cut off); former sea with sediment (delta); former sea without; the rest. The user sees weird rivers on dried lake beds and also where the sea used to be (2026-12-10). The classes matter because S40's method acts only on exact flats (current lakes). Delta sediment later eroded away reads as "without".
- **Decide at the start of the step:** the real regions (low-gradient alluvial plains; S36's regions were hilly); the thresholds; whether S36's slope measures need anything more for the hillslope step.
- **Watch out for:** real rivers on plains are flat in the data and may be lakes after the fill (S36). Measures depend on cell size, so compare only at equal cell size. Keep downloads in `out/`.
- **Done when:** the tables are written down (`docs/studies/s39-plains.md`), ours beside the real ones; the cause of the side-by-side rivers is stated with the runs that show it; the scripts that make them run. If the cause is not the lake beds and delta cones, the step ends with a report and S40 to S42 are redrafted.

### S40: Water across flats converges
**Skipped** (user, 2026-12-10, after S39): current lakes hold too few of the low-ground rivers, and the step would change the frozen routing definition and the pinned hashes. The draft below is kept in case flats come back into question.
**Only if S39 shows that a real share of the side-by-side rivers cross current lakes** (user, 2026-12-10, after S38). The method acts only on exact flats, not on dried lake beds or the former sea (`docs/research/m4b-m4c-methods.md`). Otherwise skip to S41, which then decides from S39 alone.
- **Tasks**
  - Flow directions across flats after Barnes, Lehman & Mulla (2014b), "An efficient assignment of drainage direction over flat surfaces in raster digital elevation models": toward lower ground and away from higher ground together, so paths across a flat curve toward its outlet and gather.
  - Write the new rule in `src/sim/flow.hpp` and in `check_routing.py`, and update `docs/models/flow-routing.md` and `docs/conventions.md` (the frozen routing definition).
- **Decide at the start of the step:** check in the paper whether the method replaces the ε rule (and works on an exactly flat fill) or sits on top of it. That decides how much of the frozen definition changes. Also decide which flats it applies to: lake surfaces, dry flats, or both.
- **Watch out for:** this changes the frozen routing definition, written twice (C++ and `check_routing.py`), and with it every pinned hash and `check_step.py`'s comparisons. Erosion still takes slopes from the ground, never from the routing surface. The flat-bed flicker (Known limits) may change, and with it the 0.5 m drawing cutoff (`min_drawn_depth_m`, `core/view3d.hpp`). Time the floods: they are the floor of a step's time (speed step).
- **Tests:** a flat with one outlet gives paths that gather toward it and are symmetric under the grid's rotations and mirrors; a flat with a higher edge sends water away from it; nested and touching flats; the existing routing tests that do not involve flats keep their results; `check_routing.py` matches bit for bit at n = 1, 2 and 0.5.
- **Done when:** the tests pass; S39's measures on a default run show the change on filled lakes; the step's time cost is reported.

### S41: Rivers build the plains
**Experiments done** (`docs/studies/s41-experiments.md`). Chosen (user, 2026-12-10): none of methods 1 to 3 yet; roughness on the delta surface, built in S41b. Merging rivers and the straight reaches left over have no step yet. The text below is the draft the experiments were run from.
- **Decide at the start of the step**, from S38's research and S39's numbers, one or two of (or another method S38 found):
  1. **Deposition on land by default** (`g > 0`, S29): rivers deposit as they slow, so plains slope toward their rivers. It exists, but costs several passes a step and is refused at the pass limit with long steps (Known limits).
  2. **Lakes and deltas fill from where rivers enter:** a lake fills as a fan from its inlets that grows toward the outlet, and a delta's surface follows its river rather than a cone around one cell. The new surface must drain to the outlet without new pits, and must give water somewhere to gather: it keeps a lowest line along the main river, or takes its slope from each river's water and sediment (our deposition law, which then needs its own `g`).
  3. **Spreading deposits on delta tops and plains:** the sediment a river carries spreads over several neighbours where the ground is nearly flat; the water does not. No avulsion rule (a river jumping once it has raised its bed): real switching can be faster than our step, and the published rules do not conserve volume (`docs/research/m4b-m4c-methods.md`).

  Start with two experiments, measured with S39's numbers, before building (2) or (3) (user, 2026-12-10; `docs/research/m4b-m4c-methods.md`). If more than one method is chosen, this becomes two steps.
  - (a) `g` and `g_sediment` both 0 and both 1 (`g` alone deposits nothing on sediment-covered plains), at `dt` 100, 500, 1000 and 5000 yr and two cell sizes.
  - (b) A throwaway run with volume-neutral roughness on fresh deposit, its slopes about 1 to 10 times the 0.001 topset. Not a feature.
- **Watch out for:** the ledger must close, with what spreads counted; `check_step.py` gains a version of whatever changes erosion, deposition or the fills; the time-step dependence fixed before S37 must not come back (compare 500 and 5000 yr as the time-step step did); results depend on cell size.
- **Tests:** chosen with the method; at least a hand-made plain where two rivers merge, at two cell sizes, symmetric under rotations and mirrors.
- **Done when:** S39's measures on the default run move toward the real ones by an amount set at the start; the ledger closes; `check_step.py` matches. This changes numerics, so the review is `/code-review high`.

### S41b: Rough delta surfaces
**Done.** Decided at its start: the offset is hashed from the cell index alone; `check-64.toml` has 0, with one `ctest` case at 3. At 5000 yr the straight share is 10.3 % against the 10 % asked; accepted (user, 2026-12-10).
Added 2026-12-10, after S41's experiments. Fans come to rest at their cone plus a small fixed offset per cell, so rivers on former sea floor no longer follow the cone in straight lines. At 100 m and 1 Myr the experiment cut the straight share from 39 to 6 % at 100 yr steps and from 15 to 8 % at 1000 yr. It does not make rivers merge.
- **Tasks**
  - A key `[delta] roughness`, no unit, 0 to 10, 3 by default, in every file of `configs/`, the settings panel and its help. The offset is uniform in ±`roughness * topset_slope * dx`. 0 keeps today's bits. An old snapshot's text without the key reads as 0.
  - `sim/deltas.hpp`: the offset enters the definition, which sees every cell's ground lowered by it (SHAPE, FILL, DEPOSITS), as the experiment's patch did. Lake fills stay as they are. No new world state and no snapshot version change.
  - The same offsets bit for bit in `step_fills.py`; a `check_step.py` case with roughness in `ctest`.
  - Update the model card (`sediment.md`), Conventions and the README.
- **Decide at the start of the step:** what the offset is hashed from (the cell index alone, as in the experiment, or with the terrain seed, so that worlds differ); whether `check-64.toml` has 0 or 3.
- **Watch out for:** the volume a fan places must not change, so the ledger closes as before; the offsets must not move with uplift or erosion, or they add up; find which tests pin results that deltas reach.
- **Tests:** roughness 0 gives today's bits; a hand-made delta ends at the cone plus the offsets, holding the same volume; the rule is symmetric under rotations and mirrors when the offsets are turned with the ground (the test supplies them); two cell sizes.
- **Done when:** at 100 m and 1 Myr with the config's seed, the straight share is 8 % or less at 1000 yr and 10 % or less at 100, 500 and 5000 yr, crossings do not rise at 1000 yr, and the largest river's share stays at 48 % or more; the ledger closes; `check_step.py` matches; the user looks in the app. S41's target for the mean over seeds (10 %) is not asked of this step: the experiment gave 14 %. This changes numerics, so the review is `/code-review high`.

### S42: Hillslopes
**Done.** Decided at its start: median at most 1.2 times and 95th percentile at most 1.3 times the top of the real range; mean height and relief inside it. Met by config values alone (`k`, `k_sediment`, `hard_k_factor`, `D`), so (4) and (5) were not built (`docs/studies/s42-hillslopes.md`).
- **Try in this order** (user, 2026-12-10, after S38; `docs/research/m4b-m4c-methods.md`), measuring median and 95th percentile at 100 and 200 m after each, and stopping when both targets are met:
  1. **`K`, or `U/K`,** until channel steepness (`ksn`) fits: channels are 1.6 to 2.6 times too steep.
  2. **Softer hard rock** (`hard_k_factor`) **and a lower hard-rock landslide limit** (config only; limits cut only the steepest slopes).
  3. **Stronger linear creep** (`D`), an effective value that stands in for gullies and slides the grid cannot hold.
  4. **A channel head:** stream power acts only above a drainage area (or `A·S²`) threshold. Only with stronger creep; on its own it steepens hillslopes.
  5. **Creep that speeds up near a critical slope** (Roering, Kirchner & Dietrich 1999): flux `D·S / (1 − (S/Sc)²)`. Its effective diffusivity grows without bound as `S` nears `Sc`, so cap `S/Sc` inside the flux (say at 0.95) and keep explicit substeps; no implicit solver (user, 2026-12-10). The substeps grow with `D`, the cap and `dx⁻²`: at 0.95 and `D` = 1 m²/yr about 81 at 100 m, and over the substep limit at 25 m. S35's landslides stay as they are, after creep.
- **Decide at the start of the step:** separate targets for the median and the 95th percentile; how far mean height and relief may move (they are inside the real range now, and a larger `K` lowers them).
- **Watch out for:** whatever changes diffusion or erosion changes `check_step.py`'s second definition and the pinned hashes; the substep count and time per step; results at two or more cell sizes; S36 found real slopes at 100 and 200 m cells, so a limit measured on real slopes does not carry over unchanged.
- **Tests:** for (5), the analytic steady hillslope profile at two cell sizes; for (4), a hand-made ridge where no channel forms above the threshold, and the median slope on a default run does not rise; the ledger closes; `check_step.py` matches.
- **Done when:** S36's hillslope ratios (median and 95th percentile against real land at 100 and 200 m) are within a number set at the start; the tests pass. Numerics change: `/code-review high`.

### S43: Study and model cards
**Done** (`docs/studies/s43-study.md`). Found: with today's defaults the time step and cell size matter much more than at M4, mainly because of S42's `D` and `hard_k_factor`. Rivers that do not merge are kept as a known limit; both are looked at again at S44.
- **Tasks:** rerun S36's and S39's comparisons on the default config, S27's time-step and cell-size check with the new processes, and timing at 1024² and 4096². Update the model cards (`flow-routing.md`, `sediment.md`, `stream-power.md`) and the README's limits and pictures.
- **Done when:** the tables are written down beside the M4 ones, with what moved and what did not.

### S44: Buffer and M4b review
- Finish any overruns and tidy up. You review the whole milestone, then tag `m4b`.
- Look again at M4c's draft below with what M4b found, and detail its steps for your approval.
- **Decided** (user, 2026-12-11): rivers on plains do not merge, so M4c's start condition is not met and M4c waits; its steps are not detailed. M4d goes next and its steps are drafted here, then M5. The dependence on the time step and cell size stays a known limit.

## M4d: Zoom into detail (19 steps and one that waits, and an accuracy review, three accuracy fixes and a speed step between them; drafted at S44, approved 2026-12-11; revised 2026-12-13; four steps added 2026-12-14; three fixes added 2026-12-15; S46f and S46g added 2026-12-16; the speed step split into three 2026-12-17; S49c added 2026-12-19; S47 split 2026-12-19; S47c added 2026-12-20; S47a postponed 2026-12-20; paused after S47c 2026-12-20; S49c built and S49d added 2026-12-26)

Decided 2026-12-11 (`PLAN.md`, decision log). It comes right after M4b and before M5; M4c waits, so channels follow the grid's drainage. A large map as now, which can be zoomed far into, with more detail the closer one gets, down to rocks, trees and other plants.

Revised 2026-12-13 after a review of the draft, before any of it was built: shores (S46b) are split from channels (S47) and trees and plants (S49b) from rocks (S49); two rules for all steps are new (levels, a run); the camera and depth range, the budgets and the switch that turns detail off have a step.

Split 2026-12-13 at S45's plan session: the depth range, the closer camera and the frame times are S45, the patches S45b. S45's "Decide at the start" choices were made there and are written under the two steps; the plans are `docs/plans/s45-plan.md` and `docs/plans/s45b-plan.md`.

Split 2026-12-14 at S46's plan session: the seed, the detail library and its tests are S46, drawing it S46a; S46b (shores) keeps its name. S46's "Decide at the start" choices were made there and are written under the two steps; the plans are `docs/plans/s46-plan.md` and `docs/plans/s46a-plan.md`.

Three steps added and approved 2026-12-14, from what the user found when trying S46a: detail vanishes while orbiting and zooming (S46c), is missing while a run plays (S46d), and is plainly noise (S47b). The order is the order below: S46a, S46c, S46b, S46d, S47, S47b, S48, ... Shores come before detail during a run because the bare ground beside water shows on every new map.

A fourth step added 2026-12-14, also from trying S46a: in 3D a river does not show that it carries more water after a confluence. S46e gives the painted rivers a width, in an accurate and a scenic look (`PLAN.md`, decision log), and S47 uses its width law. It comes between S46d and S47, but needs none of S46c, S46b and S46d, so it can be moved forward.

A second speed step added and approved 2026-12-14, at the user's request, between S46e and S47. It comes after S46d, so that runs are measured as the app then plays them, with detail made on the same thread pool. It needs none of the steps before it otherwise, and none needs it.

An accuracy review added and approved 2026-12-14, at the user's request, between S46e and speed step 2. It comes before the speed step, so that no code is made faster that is about to be replaced, and before S47, whose channels are cut along the simulated rivers.

Braided gravel beds added to S47 and S48 and approved 2026-12-15, at the user's request; no new step. The aim is the look of a photo the user gave, the cover of Sebastião Salgado's *Genesis* (not in the repository): a pale river of several threads that part and rejoin in a wide gravel bed, winding along a flat valley floor. The threads are made up from the world, as all of M4d's detail is; braiding that is simulated stays at M9.

Three accuracy fixes added 2026-12-15, chosen by the user in the review (`docs/studies/accuracy-review.md`, "The user's choice"; `PLAN.md`, decision log): AF1, AF2 and AF3, in that order, between the review and speed step 2. They are not part of zooming into detail; they stand here because of the order. Each has a plan session and an execute session, and its plan file is `docs/plans/af1-plan.md` and so on.

A step added and approved 2026-12-16, from what the user saw on a new map: lake shores with dead straight pieces and right-angled corners (S46f). It comes between speed step 2 and S47, whose channels are cut through the lakes' outlets, where such shores are common.

Another step added 2026-12-16 at the user's request, from what the user saw at AF3's review: the 3D view draws sand mounds on steep delta fronts that are flat in the simulation (S46g). It comes after AF3 and before speed step 2, and so before S46f, whose shores it changes.

Speed step 2 split 2026-12-17 at its plan session, which took the profile the step asks for and then, at the user's request, looked for everything that can be made faster with the same bits: speed 2a (measuring tools, huge pages, plain loops), 2b (the two floods) and 2c (the river walks, then the app's figures). All three were planned in that session and each is built, reviewed and merged on its own. The profile, the choices and the three steps are under "Speed step 2" below; the plans are `docs/plans/speed2a-plan.md`, `speed2b-plan.md` and `speed2c-plan.md`.

A step added and approved 2026-12-19, at the user's request: flying through the land in a plane (S49c). It comes between S49b and S50, when there are rocks and trees to find, and S50 then measures it too.

Split 2026-12-19 at S47's plan session: the river line, the valley bottom on the simulated bed, the channel and its water are S47, the braided gravel beds S47a, right after it and planned once the single channels have been seen. S47's "Decide at the start" choices were made there and are written under it; the plan is `docs/plans/s47-plan.md`. The session measured that the ground between the cells lies below the simulated bed along most rivers, because of the mean rule, so that rule now excepts cells near a channel (below).

A step added 2026-12-20 after the user's last look at S47: the surface near rivers needs a step of its own (S47c). It comes between S47 and S47a, since braided beds and gullies both lie on the ground it replaces. Its plan session showed four surfaces at three places; the user chose flow facets with soft rounding and gave up the cells' mean for it (the rule below; `docs/plans/s47c-plan.md`).

S47a postponed 2026-12-20 at its plan session, which measured where a river would get a braided bed before designing one: almost nowhere. On the default map the rivers with room beside them are on plains too flat to braid, and the rivers steep enough run on bare rock in V valleys with a few metres of room; both hold for about 1 % of the river cells (figures under S47a). The user chose to let S47a wait until the simulation makes gravel valley floors (`PLAN.md`, decision log). It keeps its name and its draft, has no place in the order until then, and M4d has 19 steps to build. After S47c the order is S47b, S48, ... Since 2026-12-25 its place is right after the milestone on ground that sinks.

Paused 2026-12-20, the same day, after S47c and S47a's plan session: the user chose to work on the simulation in large steps first (`PLAN.md`, decision log; "Large scale first" under Later milestones). S47b, S48, S49, S49b, S49c, S50 and S51 keep their names and drafts and wait, as S47a does. What is built stays in use: the patches, the finer ground, its shores and the channels. Not settled: whether a short buffer step closes the built part first (`STATUS.md`, Open questions).

S49c moved forward and built 2026-12-26, at the user's request, beside M4f: it needs only what is built, and no other step of M4d needs it. S50 still measures it, with rocks and trees in view. The same day the user asked for better flight mechanics as a step of its own (S49d, right after S49c), built 2026-12-28.

**Rules for all steps**
- The simulated grid is the truth. Nothing finer feeds back into it, and the ledger, probe and rock figures are unchanged.
- Finer detail is a pure function of the seed, the world and the tile's place and level. It is made on demand, may be cached, and is not saved.
- The seed is fixed with the world and does not change as it steps or is run on under another config. A `World` kept no seed before S46 (only its generator's state, `sim/world.hpp`), so S46 saves one: `World::seed`, as two snapshot scalars; a file without them has seed 0. Detail draws from a stream of its own, not the seed directly, as `make_world_rng` does.
- The refined ground follows the simulated cells and their flow directions: on a plane it is the plane, it stays within the heights of the cells around a point (before the noise, the channels and the shores), and a stream runs straight from one cell's height to the next. Until S47c a refined tile averaged over a simulated cell gave that cell's height, within a tested tolerance, but for cells held to the water beside them (S46b, S46f, S46g) and, from S47, cells near a river channel. That rule made a pit at every river cell of a valley along the cells' diagonal, and the user gave it up for land that looks natural (decided 2026-12-20; `PLAN.md`, decision log). How far the cells' means are off is a known limit with its figures.
- Neighbouring tiles agree because they share inputs: the cells' fields, river lines made once for the world, and noise hashed from world coordinates.
- Levels agree as neighbouring tiles do. A coarser level shows the average of the finer ones, within a tested tolerance, or a stand-in for what it cannot show (the painted river line for a channel, a tint on the ground for trees), so nothing appears from nowhere on the way in. Where a step cannot meet this, it says so as a known limit.
- Every picture of a run replaces the world, so all detail made from the one before is out of date. Until S46d the simulated cells alone were drawn while a run played. From S46d on a run is drawn with detail too, made anew for each picture, and each later step says what its own part costs per picture.
- The app says which of what it shows is simulated and which is made up from it. From S46a a switch draws the simulated cells alone, and the probe always reads the cells.
- Detail code is a library of its own (no GL), outside the stable surface of `docs/engine-api.md`; the renderer, `lmcli` and tests use it.
- Every step from S45 measures the frame rate at 4096², from S46 the time to make a tile and from S46a the memory the tiles take, against the budgets written under S46. S50 collects the figures; it is not where they are first seen.

Each step is timeboxed (`PLAN.md` §5, "3D rendering rabbit hole"): agree in its plan session how many execute sessions it gets, and cut scope or split it when they run out. Each names at its start the conventions it touches (`docs/conventions.md`).

### S45: Depth range, a closer camera and frame times
- **Tasks:** draw the 3D view with reversed depth on a float depth buffer, in a framebuffer of its own that is copied to the window; let the camera come as close as 2 cells (was 10, `closest_cells` in `core/view3d.cpp`: 1 km at 100 m cells); let the 2D view zoom to 256 pixels per cell (was 16); `landmotun --frame-times`, which measures the 3D view's frame time in fixed camera poses, and with it the frame times of today's mesh at 1024² and 4096².
- **Decided (2026-12-13):**
  - Reversed depth: 1 at the near plane, falling to 0 at infinity, with no far plane (`glClipControl`, compare "greater", cleared to 0). Near stays the distance / 1000. Today far / near is several 10^5 at the closest distance on a 400 km map, more than the window's 24 fixed bits resolve. `perspective` is replaced by a reversed version (`docs/conventions.md`, Matrices).
  - The window no longer asks for a depth buffer; the 3D view has a colour and a float depth attachment of its own.
  - The closest distance is 2 cells. S46a sets its own, in metres.
  - The 2D view's closest zoom is 256 pixels per cell, each cell a flat square as now.
  - The frame-rate target at 4096², for S45b and the steps after it: aim for 60 frames a second in the worst pose (16.7 ms), require 30 (D10).
- **Watch out for:** `--check-shading` tells ground from sky by depth below 1 (`shading_check.cpp`), and its CPU picture clips at the near plane and compares depths; `glClipControl` is global state, and the 2D map and ImGui are drawn after the 3D view; screenshots are read from the window before ImGui is drawn; until S45b the mesh at 4096² shows every 4th cell, also up close.
- **Tests:** `ctest` for the reversed matrix, the camera's limits and the 2D limit; a `--check-shading` scene at the closest distance on a 400 km map with ground near and far, shown to fail when the depth is broken; `--smoke` for both zooms to their limits.
- **Done when:** no flickering depth at the closest distance at 4096²; `--check-shading` and `--smoke` pass; the frame times of today's mesh are written down.

### S45b: Terrain that gets finer near the camera
- **Tasks:** draw the 3D terrain in patches that get finer towards the camera, down to every cell (today the mesh has about 1024 vertices a side, so at 4096² it shows every 4th cell).
- **Decided (2026-12-13):**
  - A quadtree of square patches of one size (32 by 32 quads). Level L shows every 2^L-th cell. The level is chosen by distance from the eye, with ranges that double from level to level and follow from the size a quad may have on screen.
  - Sliding vertices: towards the far edge of its range a patch's odd vertices slide onto those of the next coarser level, and the lighting normal, the water depth and the sediment tint blend with them. Neighbouring patches then share the same vertices and the same values there: no skirts and no jumps.
  - A patch is named (level, x, y) and starts at cell coordinate x · 32 · 2^level, counted from the first cell centre. Level 0 has one vertex per cell; S46 and S46a go on to negative levels, with 2^-level vertices per cell. Nothing below level 0 is built here.
  - A coarse level shows every 2^L-th cell, as now, not an average: a known limit against the levels rule above.
  - The heights stay in the one float texture; a patch stores nothing.
  - The size of a quad on screen (2, 3 or 4 pixels) is the finest that meets S45's frame-rate target, measured with `--frame-times`.
- **Watch out for:** `mesh_vertex_cell`, the lighting normal and the water values exist twice (C++ and shaders), and the level is in all of them; the sliding rule is new in both, and in the shading check's CPU picture. Grids need not be square or a power of two, and the mesh always has the last cell, which must not slide. The ranges must be wide enough against the patch size that a patch never meets one two levels away, also in a small viewport. Texture names change on every upload.
- **Tests:** `ctest` for the patch choice and the sliding rule (the patches cover the map once; along every edge that two patches share, both give the same vertices, normals and water depths, on grids of odd sizes and from many cameras); `--check-shading` scenes with more than one level, each shown to fail when broken; `--smoke` still passes.
- **Done when:** every cell is seen up close at 4096² with no cracks; the frame times are measured and meet the target; `--check-shading` and `--smoke` pass.

### S46: The finer ground
- **Tasks:** the world keeps its seed; a detail library without GL (`lm_detail`) that gives the ground finer than a cell, to vertices 1 m apart or less, as a function of the seed, the world and the place: the surface at a point, and tiles of 33 x 33 vertices for patches below level 0; `lmcli` writes a tile and pictures of refined ground. Nothing is drawn in the app.
- **Decided (2026-12-14):**
  - The seed is `World::seed`, saved as two scalars of 32 bits, which keeps snapshot version 2. A file without them gets seed 0, and whoever loads it says so.
  - Smoothing with an exact mean (replaced in S47c by a base that follows the flow): each cell gets a curved piece, quartic along each axis, that shares its border heights and slopes with its neighbours and whose mean is the cell's height exactly (first planned as quadratic, sharing heights only; changed 2026-12-14 while building, because the cell borders showed as creases in steep valleys). It does not pass through the cell's height at its centre (off by 3.7 m rms and 53 m at worst on a 512² map at 100 m after 990 kyr), so the vertices move by that where level 0 hands over to level -1, about 36 km from the eye. Valley floors get deeper and slopes steeper.
  - One octave of gradient noise per level from a quarter cell down, with a wavelength of two vertex spacings, on a lattice lined up with the cells. A lattice point on a cell's border keeps only the part of its gradient along the border, so every octave has a mean of exactly 0 over every cell and is 0 at the coarser level's vertices: a vertex has the same height on every level below 0.
  - An octave's size is its wavelength times a roughness, the same at all scales: 0.15 on hard rock, 0.08 on soft rock, 0.02 on sediment (blended by cover), times 0.3 on flat ground rising to 1 at a slope of 0.5. No value has a source; S50 compares with real ground.
  - Lakes, sea and shores until S46b: in a square of four cell centres with a wet corner the finer levels are exactly the cells' mesh, with no noise, and detail fades in over the next square. A dry cell within two cells of water does not keep its mean until S46b.
  - Budgets: a tile takes at most 1 ms on one thread; tile work stays near 4 ms a frame; the tiles take 142 MB on the GPU (4096 tiles); the frame rate is S45's target.
  - Detail's numbers are constants in the library's header. Detail depends on no view setting.
  - The definition is not frozen during M4d: tests hold that one build gives the same bits, without golden hashes, and S51 decides.
- **Watch out for:** new world state goes into the snapshot, `lm::world_difference` and `drive_world.py`'s comparison; tests that pin a snapshot's bytes or count its scalars; tiles made on threads follow `core/parallel.hpp`, and then the tsan preset is run; a tile made the fast way must have the bits of the surface at a point; the cells' rules (`drawn_level`, `vertex_water_depth`, `mesh_normal`) clamp at the grid's edge, not at a tile's. The curved pieces and the noise make pits that the routing knows nothing of: fine to look at, but M8 pours water onto this ground.
- **Tests:** the snapshot round trip with the seed, and a file without one; the mean of the surface over a cell is the cell's height to rounding, by exact quadrature; each octave's mean over each cell is 0, and not when the tie is broken; a tile's vertex mean within 0.05 m where vertices are 1 m apart or less; the same bits every time and for any number of threads; neighbouring tiles and levels agree along their edges; a level is the coarser one plus one bounded octave; near water the surface is the cells' mesh; `lmcli tile` writes the library's bits.
- **Done when:** the tests pass; the tile time is measured and within its budget; you have looked at hillshades of refined ground (a hillside, a valley, a shore, sediment beside rock).

### S46a: Drawing the finer ground
- **Tasks:** the 3D view draws S46's ground: patches below level 0, from tiles kept on the GPU; a switch that draws the cells alone; the cells alone while a run plays; a camera that comes to 50 m and stays above the ground; tile time, tile memory and frame times against S46's budgets. Up to two execute sessions.
- **Decided (2026-12-14):**
  - Tiles are made in the frame, by the UI thread on the thread pool: at most a fixed number a frame (48, the user's choice on 2026-12-14, which takes some 10 ms and not S46's 4), coarsest level first, then nearest. The ground is drawn down to the last level that is complete in the view, so detail arrives level by level and patches always meet by the sliding rule.
  - Tiles live only on the GPU, in a cache of 4096 that drops the one unused longest and is emptied by every upload. A view that needs more loses its finest levels.
  - While a run plays the cells alone are drawn, and the panel says so; detail returns on pause.
  - The closest distance is 50 m (or 2 cells, or the fitted distance, if less). The target sits on the ground as drawn at its own point, set when the camera is fitted or panned, a new map is shown or the switch is changed; a run's pictures do not move it. In every frame, an eye less than 2 m above the drawn ground under it lifts the whole camera for that frame.
  - The 2D map shows the cells alone at every zoom.
- **Watch out for:** between level -1 and level 0 both sides must run the same shader code, or the border cracks; the slide's range must be the same expression on both sides (`ldexp`, not `exp2`); the cull box of a patch below level 0 needs its own range of heights, since refined ground leaves the map's; the stand-in makes tiles of its own, used only until the next level is complete; a quick turn of the camera needs more tiles a frame than are made, and the finest levels then go until they are (what is left of a frame's count makes tiles just outside the view, and a turn is measured); the eye's ground is that of the level drawn, not the finest; the pool is shared with a step in progress; the five small shading scenes must keep their numbers with the floor at level 0.
- **Tests:** `ctest` for the patch choice with a floor, the no-crack test below level 0 and across -1 and 0, the frame's rule (levels complete coarsest first, never more than the count, nothing needed is dropped) and the camera; a `--check-shading` scene with levels below 0, shown to fail when broken; `--smoke` for the switch, a run and the closest distance.
- **Done when:** the tests and checks pass; tile time, the tiles a view needs, the frames until the finest level and the frame times at 4096² are measured and within the budgets; you have looked at it close up, paused and during a run.

### S46c: Detail that stays
Added 2026-12-14 after the user tried S46a; built before S46b.
- **Tasks:** a missing tile makes only its own place coarser, and everything whose tiles are there stays as sharp as it was. Today one missing tile in view takes its level from the whole view (FRAME, `detail/tile_cache.hpp`), so detail vanishes for a moment while orbiting and zooming. New ground still sharpens as it comes into view.
- **Decided** (2026-12-14, `docs/plans/s46c-plan.md`):
  - The choice goes into a square only when the tiles it needs are there, and patches that touch, also at a corner, stay at most one level apart. A vertex that touches a coarser patch is drawn fully slid (HELD BACK, FORCED and the new NO CRACKS in `core/terrain_lod.hpp`).
  - The tiles above a wanted one are needed too, and held as long as it is: about a third more, at most 2631 of 4096 at 1920 x 1200.
  - The coarsest missing tiles come first, then the nearest.
  - A place jumps to its tile when it is there.
  - 48 tiles a frame, chosen by the user at the review from measurements at 16, 32 and 48.
- **Watch out for:** the mesh vertices and the slide exist in C++, in `terrain.vert` and in the shading check's picture, and change together; keeping neighbours one level apart can make a place coarser though its own tile is there; level 0 is always there and is the last fallback, with the border between -1 and 0 as delicate as in S46a; the ground under the eye is then that of the patch drawn there, not of one floor for the view (`update_camera`); counting the frames without the finest level hid how bad the loss was, so measure what share of the picture is coarser than asked for, and by how many levels.
- **Tests:** the no-crack test with tiles missing at random, on every level and across -1 and 0; a missing tile changes no patch further away than the rule says; with every tile there the picture is S46a's, bit for bit; with none, the cells'; a `--check-shading` scene with missing tiles, shown to fail when broken; `--frame-times` with the new measure, for turns and for the wheel.
- **Done when:** the tests pass; in turns of 1 and 2 degrees a frame and in a zoom from 4 km to 50 m no place whose tiles are there is drawn coarser than the rule says; the frame times are within S46a's; you have orbited and zoomed without detail vanishing.

### S46b: Shores
- **Tasks:** lake and sea shores on the finer ground: where the water ends between a wet cell and a dry one, and the water surface seen close up.
- **Decided (2026-12-14, `docs/plans/s46b-plan.md`; the rules are SHORES in `detail/ground.hpp`):**
  - Water stays part of the ground mesh, with no surface of its own. Below level 0 the water depth is taken at every fine vertex, so the shaders do not change.
  - The ground is free, and held only where needed: the curved pieces and the noise run up to the water and under it. Water never stands further than half a cell from a wet cell, nor dry ground further than that from a dry one; where the free ground would break this it is held to the water level, and such a cell loses its mean.
  - The shallow-lake rule is the same on every level: a lake cell under 0.5 m is dry ground close up too, held at the water's level beside drawn water.
- **Watch out for:** a dry cell between two water levels; both views must still agree on what is sea (one water texture); pits in filled lake beds come and go from step to step (Known limits), and their shores with them.
- **Tests:** no water further than a stated distance into a cell that is dry in the simulation, and no dry ground further than that into a wet one; a lake's surface is level; shores continue across tiles and levels; the cell's mean still holds; a `--check-shading` scene with a shore at a refined level, shown to fail when broken.
- **Done when:** the tests pass and you have followed a lake shore and a coast close up.

### S46d: Detail while a run plays
Added 2026-12-14 after the user tried S46a. Needs S46c.
- **Tasks:** a playing run is drawn with detail too. Every picture of a run changes every cell, so all its tiles are made again: the tiles in view are made for the next picture before it is shown, and the ground and its detail change together.
- **Decided (2026-12-14; `docs/plans/s46d-plan.md`):**
  - The tiles are made on the simulation's worker as the last part of making a picture, for the camera at that moment; where the camera has moved on, S46c's rule draws the place coarser until its tiles are there.
  - What it costs is paid in rarer pictures, never in fewer levels: while the run plays, the next picture is not begun until as long has passed since the last one was made as its detail took, so detail takes at most about half of a run's time. S46a's switch still gives the fastest run.
  - One pair of textures: a picture's tiles are copied in the one frame that uploads its map. The window stands still for it; the step measures how long.
- **Watch out for:** the thread pool is shared with the step, so a run gets slower: measure steps per second with and without detail; the worker's rules (`session/sim_thread.hpp`), and the tsan preset is run; the tiles must be made from the picture's own fields, not from the world being stepped; the noise stays in its place but its height follows slope and sediment, so it moves a little from picture to picture; the camera's target still stays put during a run; from S47 on the river lines are made once per world, that is once per picture; the smoke check and the text in the panel, the help and README say today that a run draws the cells alone.
- **Tests:** a run's results are the same bytes with detail on and off; a picture is never drawn with the tiles of another; a run with the switch off draws as today; a smoke check that a playing run reaches a level below 0.
- **Done when:** the tests pass; pictures and steps per second at 512² and 4096², close up and from afar, are measured with detail on and off; you have watched a run close up.

### S46e: River widths, accurate and scenic
Added 2026-12-14 after the user tried S46a; built before S47.
- **Tasks:** the rivers painted in the 3D view get a width and a colour that follow their discharge, so that a river is seen to grow where others join it. A switch chooses between two looks: accurate, with realistic widths, and scenic, with wider ones. Today `river_coverage` (RIVERS, `core/view3d.hpp`) draws every river one cell wide, at least 1.5 pixels, in one colour; the drainage area only decides whether there is a river.
- **Decide at the start:**
  - The width law, from a source that has been read (S38 found none; `docs/research/m4b-m4c-methods.md`, C52). Expected form `w = a Q^0.5`. Check which discharge a source means: the world has only a yearly mean (area times rain), while many laws are for the bankfull flow, which is larger. Check also the range it was fitted on: the whole default map drains at most 83 m³/s. Places to start: Leopold & Maddock 1953 (USGS PP 252), Dunne & Jerolmack 2020, Erikson et al. 2024.
  - How the scenic width follows from the accurate one (recommended: the same law times one constant factor, about 10, so that rivers keep their proportions: two equal ones that join give one 1.4 times as wide in both looks). With `a = 4`, a placeholder without a source, and 1 m of rain a year:

    | Drainage area | Discharge | Accurate | Scenic, x 10 |
    |---|---|---|---|
    | 1 km² | 0.03 m³/s | 0.7 m | 7 m |
    | 100 km² | 3.2 m³/s | 7 m | 70 m |
    | 1000 km² | 32 m³/s | 23 m | 230 m |

  - What the accurate look shows where a river is thinner than a pixel, which is every river with the whole default map in view, at some 50 m a pixel (recommended: a thin line of a fixed least width, as a symbol, with the size told by the colour; the true width takes over on the way in). Whether the scenic look has the same least width.
  - The colour (recommended: light to dark blue by the logarithm of the discharge, on a fixed scale, so that a river keeps its colour when the map's largest one changes; the 2D map's scale ends at the largest area).
  - Which look the app starts with (recommended: scenic), and that the choice is a view setting like the exaggeration, not saved in configs or snapshots.
  - What else belongs to a look. Recommended: nothing in this step. The vertical exaggeration keeps its own control, and the 2D map, which colours whole cells, stays as it is.
- **Decided (2026-12-15, `docs/plans/s46e-plan.md`; the rules are WIDTH LAW and PAINT in `core/view3d.hpp`):**
  - The law is `w = 7.2 Q^0.5` with the mean annual discharge (Moody & Troutman 2002; sources and their limits in `docs/research/s46e-river-width.md`).
  - The scenic look is 10 times wider from afar and the same as the accurate one close up: the factor follows the ground a pixel covers, as its square root: 1 at 1 m, 10 at 100 m. This replaces the constant factor recommended above. (Changed in the execute session after the user tried it: a factor in proportion to the metres per pixel, 10 at 10 m, kept a river one width on screen from 10 m to 1 m a pixel.)
  - In the scenic look a river thinner than a line is drawn as that line, 1.5 px for the smallest rivers to 3 px for the largest. The accurate look draws every river at its true width, also thinner than a pixel. (Both changed in the execute session: the plan had the line in both looks, at up to 4 px; the user chose true widths for the accurate look, and 3 px for the frame times.) Its size, and the colour from light to dark blue, go by the logarithm of the discharge on a fixed scale, 0.03 to 1000 m³/s.
  - No river is drawn wider than 3.6 cells.
  - The app starts scenic. The look is a view setting, and nothing but the rivers differs between the looks in this step.
- **Watch out for:** the coverage exists twice (`core/view3d.cpp`, `terrain.frag`) and changes together, with new constants as uniforms; widths are in metres and coverage in cells, so a cell of 10 m can have a river many cells wide, while the shader's search grows with the square of the reach (`river_max_reach_cells`, 1.5 now): give the width a cap in cells, say where it bites, and measure; the shader has the drainage area but not the rain, which a run can change; a segment has one width, so where rivers join the line steps from one width to the next; a wide line is painted on the ground, also up valley sides, and covers narrower ones beside it; water lines on ground finer than a cell still follow D8 until S47; rivers on delta plains still run side by side (known limit), which the scenic width will show more; the frame must say which look is drawn when widths are not true, as it does for the exaggeration.
- **Tests:** `ctest` for the width law (values, units, rain, the cap) and for the coverage of segments of different widths; below a confluence the line is wider than each river above it, in both looks, where neither the least width nor the cap applies; a `--check-shading` scene with a confluence and rivers of different sizes, in both looks, shown to fail when broken; `--smoke` for the switch; `--frame-times` in both looks.
- **Done when:** the tests and checks pass; the frame times at 4096² are within S45's target in both looks; you have followed a river down past a confluence in both looks, from afar and close up, and accept them.

### Accuracy review (between S46e and speed step 2)
Added 2026-12-14 at the user's request. Go through the whole simulation: how accurate it is, where corners were cut, and which of them matter. The user's aim (2026-12-15): everything simulated is judged against real life, and wherever it differs the user learns the shortcut, what a more accurate simulation would cost and how hard it would be, and Claude's judgement of what to implement and what not. The studies (S27, S36, S39, S43) measured results, and `check_step.py` shows that the code follows our written rules; neither asks whether the rules are the right ones. A review: it changes no simulation code, config default or frozen definition. Its design is open, so Fable at `xhigh` (`model-workflow.md`).
- **Tasks:**
  - Go through every process: initial terrain, filling and routing, discharge, river erosion and deposition, rock layers, hillslopes, landslides, lakes, deltas, uplift and boundaries, and how a step puts them together. For each: the equations, what they assume, the numerical method, where each value comes from, and the range it holds in. Judge it against `PLAN.md` D3 (target, what to verify against, acceptable shortcut) and say where D3 itself should change.
  - List every shortcut, those in the model cards and Known limits and those written down nowhere. Read the code for this, not only the documents.
  - Check the claims that matter against their sources. A claim whose source was not read is marked so.
  - Measure where reading can't say how much a shortcut matters, by runs that change one thing at a time.
  - For every shortcut, where the result is not as in real life: what the shortcut is and how far it moves the result; what a more accurate method would be; its cost (run time and memory, at 1024² and 4096²) and its difficulty (how much code, how many steps, what it puts at risk, whether a source exists to build it from). Rank them, and recommend for each, with the reason: implement now, accept, or leave to a named later milestone.
- **Known at the start, to be ranked with the rest:** heights not converged with cell size (mean at 1 Myr 336, 438 and 564 m at 200, 100 and 50 m) and lower with longer steps (S43); rivers on plains that do not merge; values without a source (landslide limits, rock layers, `k_sediment`, delta roughness), and `k`, creep and `hard_k_factor` set to match real slopes at 100 and 200 m only; steady, uniform rain without floods; lake beds that never erode; nothing sinks under load, and the sea of the default map is nearly full at 1 Myr.
- **Decide at the start:** which results count as the measure (recommended: S36's and S39's comparisons with real land, and the change with cell size and time step); how many sessions it gets; which runs it may take, since long runs at fine cells are slow before the speed step.
- **Decided (2026-12-15, in its first session; `docs/studies/accuracy-review.md`):**
  - The measure has three kinds: the change with cell size and time step; S36's and S39's comparisons with real land; and, new, each process's rates and time spans against published figures (how fast rock leaves, lakes and the sea fill, deltas grow), marked as read, not measured.
  - Runs change config values only, up to 2048² (25 m cells), about 10 hours of machine time in all (`tools/python/study_accuracy.py`, into `out/accuracy/`). Nothing at 4096² without asking first.
  - Three sessions on Fable: (1) every process read in the code, the list of shortcuts, the runs designed and started; (2) the runs' results, the claims checked against their sources, cost and difficulty of each more accurate method; (3) the ranked table, the recommendations, the model cards, Known limits and D3, and the user's choice. Each commits to the branch `docs/accuracy-review`, which merges when the review is approved.
- **Watch out for:** agreement with real land that comes from tuning is no proof of a process; two errors can cancel, so a fix can make the comparison worse; the real squares are few, with climates and rocks of their own; runs that need new code or a changed rule go to an execute session, on a branch that is not merged.
- **Done when:** `docs/studies/accuracy-review.md` has the review of each process and the ranked table (shortcut, effect on the result, a more accurate method, its cost, its difficulty, the recommendation), with what was measured, what was only read and what was not checked; the model cards and Known limits have the shortcuts that were missing; you have chosen what to fix. Each fix becomes a step of its own for your approval. Those that change numerics are built before speed step 2, or put off on purpose.
- **Result (2026-12-15):** 45 shortcuts, 68 runs, the claims checked against their sources, and a ranking of 16 rows with a recommendation for each (`docs/studies/accuracy-review.md`). The largest error: hillside rock is laid on the rivers' beds and the river law acts on every cell, so once steady the mean height grows by 39 and 56 % with each halving of the cells. The user chose three fixes, AF1 to AF3 below; the rest is accepted or waits for a named milestone. D3 was reworded (`PLAN.md`).

### AF1: Rivers and hillsides on separate cells
Chosen 2026-12-15 (accuracy review, ranks 1 and 2; `PLAN.md`, decision log). Today creep and slides treat a river's cell like any other, so hillside rock is laid on the bed, a cell wide, and the river must cut it again; and the river law acts on every dry cell. Both make results depend on the cell size without end (`docs/studies/accuracy-review.md`, Results 4 and 5). This step builds the rule that ends both, behind a key that is off by default; AF2 sets the values and switches it on.
- **Tasks:**
  - Read first: Hergarten 2020, Campforts et al. 2017 (TTLEM) and Litwin et al. 2025, whose texts are in `out/accuracy/sources/` (`h20`, `ttlem`, `e25a`; not committed).
  - A config key for the channel area `A_c`. A dry cell that drains at least `A_c` at the step's start is a river cell, any other dry cell a hillside cell. With the key off, every step is as today, bit for bit.
  - With it on: the river law acts on river cells only; creep and slides act on hillside cells only; what creep and slides bring to a river cell is not laid on it but joins the river's load and goes down the river within the step, to the lake or mouth the river reaches, as creep and debris are handed to lakes and mouths today (`sim/fixed_cells.hpp`). The ledger counts it.
  - The Python second version follows (`check_step.py`), with a case on `check-64` that has the key on.
  - The key goes into every file in `configs/`, the panel, the stored config of older snapshots (off), the model cards and the README.
  - The ladder: the default config with the key on at a first `A_c`, at 200, 100 and 50 m to 5 Myr, and at 250 yr steps at 100 m, with `tools/python/study_accuracy.py` and `accuracy_cells.py` (about 1.5 hours of runs, in `out/`).
- **Decide at the start:**
  - The key's name and unit, and the first `A_c` for the ladder. The sources give 0.01 to 5 km²; TTLEM runs with 0.05 km².
  - What creep does where a river cell stands above a hillside cell beside it, as along a diagonal reach (recommended: nothing leaves a river cell by creep, so no rock is made; a water surface gives rock to a shore today, which is a known limit).
  - Whether a river cell can fail as a slide (recommended: no, the river alone cuts it).
  - What the hand-over does with deposition on (`g > 0`). Creep and slides run after the rivers in a step, so their rock arrives after the passes. Recommended: it passes down the river without being put down on land, which is written down as a shortcut; the alternative is to feed it into the next step's load.
  - What a step does where `A_c` is smaller than a cell: every cell is then a river and creep and slides act nowhere (recommended: allowed, and said in the card).
  - Where the ladder's tables go (recommended: a section of `docs/studies/accuracy-review.md`, since it is measured against that review's runs).
- **Watch out for:** the split is known only when the drainage is, and with both `k` at 0 no drainage is found; a cell can change kind from step to step where its area crosses `A_c`; a channel head has only hillside cells above it; delta plains and filled lake beds are mostly hillside cells; the rule exists three times (rivers, creep, slides) and in Python; nothing is published for a model with slides, rock layers and two materials, so the ladder is the evidence; D8's longer rivers on finer cells stay (the review's rank 9); the default values are S42's, tuned with the old rule, so the land with the key on can look worse than today's: that is AF2's work, and no default changes here.
- **Tests:** with the key off, snapshots, ledgers and one-step records match `main` bit for bit; a river cell between hillsides with creep on is at `K A^m S^n = U` once steady, at two cell sizes; a hillside between two river cells is at the steady parabola; debris and creep that reach a river cell arrive at its lake or mouth, and the ledger closes; `check_step.py` on `check-64` with the key on, at n = 1 and 2 and with rock layers; a split run equals a run in one piece.
- **Done when:** the tests pass; the ladder's tables are written down, with the channels' cut over their uplift, the change of the mean height with each halving and the 250 against 1000 yr step, held against D3's target for the whole model (`PLAN.md`); you have seen a 100 m map with the key on. The review is `/code-review high`.
- **Result (2026-12-15):** built by hand-over, `channel_area_m2` (off by default), first area 50 000 m². With it on, channels cut their uplift within 6 % at 200, 100 and 50 m (the mean by drainage area, over 3 to 5 Myr; corrected in AF2, since the median first given is within 5 % at 5 Myr only), the steady mean height changes by under 2 % with each halving (default 39 and 56 %), and 1000 yr steps are 1.3 % below 250 yr at 100 m. Hillslopes are too steep with today's values (median 0.53 at 100 m), which is for AF2. Tables: `docs/studies/accuracy-review.md`, "AF1: the ladder"; plan and notes: `docs/plans/af1-plan.md`.

### AF2: The values set again
Chosen 2026-12-15 with AF1. `k`, creep's `D`, `hard_k_factor` and the slide limits were set at S42 with the old rule in place: `D = 0.2` is above every published value and bought real hillslopes with channels that are too steep. This step sets them again with AF1's rule on, with `A_c`, and makes the rule the default.
- **Tasks:**
  - By S42's method (`docs/studies/s42-hillslopes.md`): runs that vary `A_c`, `k`, `D`, `hard_k_factor` and the slide limits, on three seeds, measured against the real squares at 100 and 200 m (`landform.py`) and against the cell-size ladder at 200, 100 and 50 m.
  - The new defaults in `configs/default.toml`, with the key on.
  - With the new defaults: the time-step ladder (250 to 5000 yr at 200 and 100 m), and sediment as hard as rock (`k_sediment = k`), which the review asks to be measured again (ranks 3 and 8).
  - The model cards' figures, Known limits and the README's accuracy section; the README's pictures retaken (`docs/images/README.md`).
- **Decide at the start:**
  - Which measures count when they pull apart (recommended: the channels' cut over their uplift and the change with cell size first, then `ksn`, then the hillslopes, since the hillslopes are what S42 tuned to).
  - Whether runs are judged once steady or at 1 Myr (recommended: once steady, with 1 Myr given beside it, since the README's pictures are at 1 Myr).
  - The ranges to search and the machine time it may take.
  - Whether `configs/check-64.toml` follows (recommended: no, as at S42; it is the tests' config).
- **Watch out for:** agreement by tuning is no proof of a process; the real squares are few, and how fast they erode is not known, while our land rises by 1 mm/yr, where real hillsides are slide-limited; without the river law on hillsides, slopes may stand at the slide limits, which have no source and are measured over one cell; cells of 100 m cannot hold real hillsides of 90 to 230 m, so `D` may stay above the published values, and the card says so; worlds saved before keep the values they were saved with; the study scripts read `configs/default.toml`, so their earlier numbers are not repeated by a rerun.
- **Tests:** `ctest` as before; any test that pins a result of the default config is named in the plan.
- **Done when:** you have chosen the values from the study's table; D3's target for the whole model is measured with them and written down as met or not; the cards, Known limits and the README are up to date and the pictures retaken; `PLAN.md`'s decision log has the values.
- **Decided by the user (2026-12-15 and 2026-12-16, `docs/plans/af2-plan.md`):** the order is the channels' cut and the change with cell size, then `ksn`, the hillslopes, height and relief, then the lowest `D`; runs are judged once steady; `configs/check-64.toml` keeps its values. The set is 50 000 m², `D = 0.4`, all else as before. The pictures are retaken in AF3, and AF2 merges together with AF3.
- **Result (2026-12-16):** `docs/studies/af2-values.md`. The mean height changes by at most 3.6 % with a halving of the cells, on three seeds and down to 25 m, so that half of D3's target is met. The channels' half is not (the user kept its 5 %; `PLAN.md`, D3, now says how it is measured): rivers of 1 to 30 km² are within 5 % down to 50 m, the smallest are 8 to 13 % low there, and large ones cut too much at 25 m (2 Myr). 1000 yr steps are within 1 % of 250 yr, and sediment's `k` hardly matters now. With this default river mouths beside the map's edge make towers in one step of seven, which AF3 ends.

### AF3: The sea loses a share
Chosen 2026-12-15 (accuracy review, rank 4; `PLAN.md`, decision log). Of what reaches a river mouth the fans keep all but 0.5 %, and the default map's sea is full after 0.4 to 0.8 Myr. Real coasts keep a quarter to four fifths near the mouth, and those off fast ranges of weak rock a fifth to a half. It reverses the user's choice at S32 for the default map.

**It also has to end the towers (user, 2026-12-16), and AF2 merges only together with it:** with AF2's default one step in seven ends with a cell 7 to 13 km high at a river mouth shut in beside the map's edge (`docs/plans/af2-plan.md`, Execute notes, session 2). Its branch starts from AF2's.

**And the sand mounds along the coast (user, 2026-12-16, from a run in the app at 83 kyr):** the same rule also raises whole closed bays beside the map's edge, not only single cells, and the heaps stay (`STATUS.md`, Open questions).
- **Tasks:**
  - First make a coast like the one in the user's picture again (a row of sand mounds; seed 6 of the default at 16 kyr has one like it) and show which rule makes it. Mounds on an open coast, away from the map's edge, would be another fault.
  - A rule that limits how high a fan can build when it has no sea left to spread to, whether it is shut in on one mouth cell or in a bay of many, with what is above the limit leaving the map and counted by the ledger. A share alone only makes the towers and mounds lower.
  - A config key for the share of a mouth's volume that stays; the rest leaves the map in that step and the ledger counts it as leaving. A share of 1 is today's rule, bit for bit.
  - The Python second version follows; the key goes into every file in `configs/`, the panel, the stored config of older snapshots (1), the model card and the README.
  - Measured: the sea's area over time at 200 and 100 m on three seeds, against today's; the steps with a tower, counted step by step as in AF2 (none expected); and the fans that end a step more than 20 m above the sea, on seeds 1 to 6 over the first 120 kyr (10 with AF2's default; none expected), since AF2's count sees only what is 500 m above the usual top.
- **Decide at the start:**
  - The default share, from the sources (`docs/studies/accuracy-review.md`, Results 11).
  - Whether the share applies to all that reaches a mouth or to the rivers' load only (creep and debris at a shore are coarse and stay in real life).
  - What the height limit of a shut-in fan is (the review's F3), and whether it holds with a share of 1 too. It then changes today's results there, and "bit for bit" below holds only for maps without such a fan.
- **Watch out for:** it makes the sea last longer, not for good: a third of the filling is the sea floor's own rise, and the load keeps coming; in real life the mud leaves and the sand stays, and we have one sediment; lakes are not touched (real lakes keep about 95 %); the README's pictures change again after AF2 and are retaken in this step; a limit that depends on the cell size, since the same river builds four times higher at half the cell size.
- **Tests:** with a share of 1, snapshots and ledgers match `main` bit for bit; a fan's volume is the share of what arrived, at two cell sizes; a fan shut in on one cell and one in a bay of many cells both stay under the limit, at two cell sizes; the ledger closes; `check_step.py` on `check-64` with a share below 1.
- **Done when:** the tests pass; the sea's area over time is written down for both shares; no tower or mound is counted; you have seen a default run, step by step through its first 100 kyr, and accept the coast; the card, Known limits and the README are up to date.
- **Decided by the user (2026-12-16, `docs/plans/af3-plan.md`):** the default share is 0.5; it applies to all that reaches a mouth; a shut-in fan ends where it has no sea left to spread to, with no height in metres, at every share.
- **Result (2026-12-16):** `docs/studies/af3-coast.md`. The mounds of seed 6 at 16 kyr came from shut-in fans, as did every other heap counted. No tower and no heap is left in the cells in the steps counted (the 3D view still draws mounds on steep delta fronts, a fault of the ground between the cells, which S46g mended), and with a share of 1 every step without a shut-in fan is as before, bit for bit. The default map's sea lasts until 0.6 Myr instead of 0.4.

### S46g: No mounds on steep shores (between AF3 and speed step 2)
Added 2026-12-16 after the user saw rows of sand mounds along delta fronts at AF3's review, and made the next step at the user's request. The simulated cells there are flat. The ground drawn between them makes the mounds (THE CURVED PIECES, `detail/ground.hpp`, since S46): it keeps each cell's mean height and has no step or crease at the cell borders, so where a land cell 1 m high lies beside sea 60 m deep, its seaward side falls and the rest of it bulges up to 27 m. Measured in `docs/studies/af3-coast.md`, "The mounds that are drawn". It changes only how the ground between the cells is made, not the simulation.
- **Tasks:**
  - First make such a front again (seed 1 of the default at 75 kyr, cells 212..236 x 54..72) and have a test that fails on it: low land beside deep water is drawn far above its cells.
  - Deep water beside land no longer raises the land that is drawn. Every dry cell that is not held still has its height as mean, and where no water beside land is deep the ground stays as it is, bit for bit.
  - Count the low coast cells drawn over 10 m high again, on the same six seeds at 25, 50 and 100 kyr (71 to 243 a map today), and the cells held at shores with how far their means are off (as in S46b).
- **Decided (2026-12-16, `docs/plans/s46g-plan.md`):**
  - The rule: for the curved pieces a wet cell gets a second height, the larger of its own and its water level less `shore_drop` times the cell size. Land is made from the second heights, open water from the cells' own, and the wet cells that touch land go smoothly from the one to the other, so no step or crease comes in and the fall to the true bed lies under water (DEEP WATER, `detail/ground.hpp`).
  - `shore_drop` is 0.02, so 2 m for 100 m cells, and not the draft's 0.05, which left tops of about 3 m. It has no source.
  - Deep wet cells beside land give up their height as mean; their bed is under water that hides it. This changed an approved rule (`docs/conventions.md`, Detail; THE MEAN).
- **Watch out for:** lakes follow the same rule, each with its own level; a shallow lake drawn as dry counts as dry; a steep bank above the water can still bulge by its own height, which is another matter; the bound of a tile's heights must still hold with the second heights; points have the same bits whatever box they are asked in, on every level below 0; tiles agree at their borders; the time to make a tile. The ground dips less beside deep water, so fewer shore cells may be held, and S46f's figures (15 % on a new map) must be measured after this step.
- **Tests:** the failing one above, also for a corner, a lake and two cell sizes; every dry cell that is not held keeps its mean; no step or crease at any border of a map with water; the same bits as before where the water beside land is shallower than `shore_drop` times the cell size; S46b's shore tests; `--check-shading`'s shore scenes.
- **Done when:** the tests pass; the counts above are written down before and after; the time to make a tile is within its budget; the README's 3D pictures are retaken and its limit on drawn mounds is gone; you have looked at delta fronts close up in 3D in a default run through its first 100 kyr, and accept them.

### Speed step 2 (between S46g and S46f; three steps since 2026-12-17)
Added 2026-12-14 at the user's request. Make runs faster, with results bit for bit as before (decided by the user, as in the first speed step), so no float32, GPU or approximate methods; the GPU decision stays at G1. It is compared with the `main` that has AF1 to AF3 and S46g.

Split 2026-12-17 at its plan session into speed 2a, 2b and 2c, below. The session took the profile first, with the release build of that `main` and nothing saved, and tried the floods' new rule in Python on worlds piped from `lmcli`. No C++ was written, so the times expected below are estimates from counts.

**What the profile showed** (`lmcli run`, default config, mains; the figures and how they were taken are in `docs/plans/speed2a-plan.md`):
- A step at 4096² on a new map takes 5.8 to 6.1 s: the two floods side by side 2.1 to 2.4 s, erosion 0.85, the landslides' working memory about 0.8 (outside every timer), the hand-over 0.48, other untimed work about 0.3, diffusion 0.26, drainage 0.24, deltas 0.15, landslides 0.12, uplift and layers 0.10. On a 2048² world after 1 Myr the landslides take as long as erosion. With `g = 1` erosion takes 3 times as long.
- Fresh memory costs about 0.8 to 1 s of that step: 3.6 million page faults in 5 steps. With huge pages for large blocks (an allocator setting, no code) 5 steps took 26.3 s against 30.7 and 32.0, with the same peak memory.
- Each flood takes about 110 ns a cell, alone or beside the other, so it is the queue's work and not memory that costs. Neither surface depends on the order cells are taken in: the routing surface is the one solution of its equations (`tools/python/check_routing.py` says why), and the filled surface is defined by paths (`sim/depressions.hpp`; as an equation it has several solutions, of which it is the largest). So a cell whose ground is above a finished neighbour can be set without the queue. In Python this gave `lmcli`'s two surfaces bit for bit on four worlds, with 45 % (routing) and 30 % (fill) of the cells still queued on a new map and 5 to 11 % on evolved ones.
- A root's river tree is one piece of the stack, and trees do not read each other. The largest holds 2.8 % of a new 1024² map and 32 % of an evolved one.
- Not possible with the same bits: the routing flood in tiles (its ε is added in order along a path) and threaded ledger sums (compensated sums in cell order).

**Decided (2026-12-17):**
- As fast as the same bits allow, in three steps planned together (user).
- The target: a default step at 4096² on a new map in `lmcli run` takes at most 2.7 s after 2c (about 5.9 s today), and the app's time per picture falls in the same proportion, both builds run back to back. Each step has a figure of its own, and one that misses it writes down why.
- Peak memory at most 10 % above `main`'s, in `lmcli` and in the app at 4096².
- Runs with deposition are measured and must match bit for bit, but do not count towards the target.
- Bit for bit means: all that a snapshot holds but the name of the program that wrote it (two builds of different commits differ there, so not the file's bytes), and the printed report but its "time per stage" block and its "wrote" line, error texts and exit codes included.
- Huge pages take the place of the draft's "keep working memory between steps": they remove the same cost and hold no memory.
- Sessions: 2a one execute session, 2b one, 2c up to two. Each review is `/code-review high`.

### Speed 2a: Measuring tools, huge pages and plain loops
- **Tasks:** keep `main`'s release `lmcli` and `landmotun` and two evolved worlds in `out/speed2/`; `tools/python/speed_compare.py`, which runs an old and a new `lmcli` on a fixed list of cases and compares them bit for bit, or times them in turn; a "setup" timer for the part of a step before its water that no timer covers today, and "order" for receivers, donors and stack apart from the routing flood; large blocks on huge pages (`src/core/huge_pages.cpp`, Linux, not in sanitizer builds); each per-cell loop without a sum that takes 2 % or more of a 4096² step, on the thread pool.
- **Watch out for:** `tests/test_evolution.cpp` and two study scripts name the stages; the timers must not change what a step does; a replaced `operator new` reaches third-party code too; huge pages are a request the system may not grant; the times vary by about 10 % from run to run, so old and new are run in turn.
- **Tests:** the 622 tests unchanged; the thread test reaches each newly threaded loop; a large block is on a 2 MiB boundary where the file is linked; the tsan preset.
- **Done when:** `speed_compare.py bits` finds no difference; a 4096² default step is at least 12 % faster than `main`'s; peak memory is within 10 %; `main`'s `--frame-times` figures (detail on and off, 1024² and 4096²) are written down for 2c.

### Speed 2b: Floods that queue only what needs an order
- **Tasks:** in both floods a neighbour whose ground is above the level it is reached at takes its ground as value and is grown from at once, without the queue; a grown cell is queued only if, once its surroundings are grown, a neighbour is still unset. `sim/flow.hpp` states the routing surface as the one solution of its equations, with the method below it; the filled surface keeps its definition by paths.
- **Watch out for:** the routing definition is frozen: only how the surface is found changes, not the surface, the receivers, the donors or the stack; the queue takes only levels above the last one taken; the error for heights too large for ε; a new map gains less than an evolved one.
- **Tests:** both floods against plain-queue floods kept in the tests, on terraces, pits, plateaus, one outlet edge, single rows and stepped worlds; `check_routing.py` unchanged; 1, 2, 3 and 8 threads.
- **Done when:** `speed_compare.py bits` finds no difference; "fill" and "routing" take at most 0.65 of 2a's times at 4096² on a new map and at most 0.4 on the evolved worlds. A gain under 20 % is not merged, and why is written down.

### Speed 2c: River walks across river trees, then the app
- **Tasks:** the stack remembers where trees start, and the erosion's pass, its flux walks, the hand-over's walk and the drainage counts run one piece of the stack per task; the terms of the ledger's sums are stored by the tasks and added by one thread in today's order. Then the app: both builds with `--frame-times`, detail on and off, at 1024² and 4096².
- **Watch out for:** every sum of the ledger and its rounding limit keeps its order; a lake group and its exit lie in one tree; `n = 1` stays bit for bit; RARER goes by the clock, so it is measured and changed only if the user asks.
- **Tests:** 1, 2, 3 and 8 threads with deposition and the channel area on and off, the ledger's sums included; a hand-built routing of several trees with lakes against a serial walk written in the test; `check_step.py` unchanged; the tsan preset.
- **Done when:** `speed_compare.py bits` finds no difference; erosion, hand-over and drainage together take at most half of 2b's time at 4096²; the target above is met, or why it can't be is written down; the times and peak memory of all three steps are in `HISTORY.md`, and the figures in `STATUS.md` and the README are updated.

### S46f: Shores without straight sills (between speed step 2 and S47)
Added 2026-12-16 after the user saw a lake on a new map with two straight shores that meet at a right angle, with a dark bank outside, like a dam. It is S46b's rule at work (SHORES, `detail/ground.hpp`): where the made-up ground dips below the water beside a lake, it is held at the water's level along the lines between the shore cells' centres, which are straight and follow the grid, and falls away outside at `shore_slope` 1. On a new default map 15 % of the shore cells were held (20 % at level -5 since S46g, 17 % before it). The water reaches those lines because the lake wants to be larger, not because the ground dips there: along nearly all such straight shores an end cell is a lake cell too shallow to be drawn or lies less than 0.5 m above the lake (`docs/plans/s46f-plan.md`). It changes only how the ground between the cells is made, not the simulation.
- **Tasks:**
  - First find such a lake on a new default map and show that this rule makes its straight shore.
  - The held line leaves the grid and looks like the free shores beside it, and the bank outside is no longer a straight dark edge.
- **Decided (2026-12-19):**
  - The held line is moved towards the lake only, by noise of the place, by up to a third of a cell (`shore_shift = 0.5`; THE MOVED LINE, `detail/ground.hpp`).
  - The bank on the dry side of the line falls at 0.2 (`shore_bank_slope`); the floor under water and the cap keep `shore_slope = 1`. None of them has a source.
  - Both limits stay half a cell, and a lake too shallow to be drawn stays dry ground.
  - The water depth in a tile is limited across the line to `shore_edge_slope` (0.03) times the distance from it, so that the shore drawn between the vertices follows the line on every level (THE DRAWN SHORE; second plan round). On free shores steeper than 1 in 1 it does not fit, which is accepted.
- **Watch out for:** the water must still be held back everywhere, also between two lakes of different levels and at a corner; a shore stays the same on every level below 0, bit for bit; tiles agree at their borders; more cells, or fewer, can lose their height as mean, so it is measured again; shallow lakes are held by the same rule; S47 cuts channels through outlets.
- **Tests:** S46b's shore tests with the new limits; no held shore follows a line between cell centres over a cell's length; `--check-shading`'s shore scenes pass.
- **Done when:** the tests pass; the held cells and how far their means are off are measured as in S46b, on a new map and after 100 kyr; the time to make a tile is within its budget; you have looked at lake shores on a new map and after a run, and accept them.

### S47: River channels
- **Tasks:** in 3D, rivers run on a line through the cells' centres with its corners rounded; along it the valley's bottom is moved to the simulated bed; a channel as wide and as deep as the discharge says is cut into the refined ground; the painted river is its water. Planned as two execute sessions, the line and the paint, then the ground; it took three and a second plan session (`docs/plans/s47-plan.md`).
- **Decided (2026-12-19):**
  - A river cell's height is the bed. The valley bottom is moved to it; cells near a channel no longer keep their mean (a known limit, as held shores are). As first built the valley kept its shape beside the river, which left fins and hollows in deep diagonal valleys (the user's look, 2026-12-20). Now the ground rises evenly from the bed at the channel's edge to the free ground one cell away (THE MOVE, `detail/ground.hpp`).
  - The line: each river cell has a piece from the middle of its step, round its receiver's centre, to the middle of the next step, drawn as four straight parts (THE RIVER LINE, `core/view3d.hpp`). Pieces of two cells with one receiver end at one point in one direction.
  - The water is the painted line (`river_paint`, with S46e's widths), moved onto that line in both copies, at every distance and in both looks. Nothing hands over, so no channel appears from nowhere; a channel's water is not a level surface with a depth. The scenic widening is already gone close up, so both looks end in the same channel.
  - The smallest river with a channel drains 1 km², a constant of the refined ground and not the view's threshold. A painted river below it is on the line too, on ground left as it is.
  - The channel is the water's at mean flow: S46e's width, not a second law, and Moody & Troutman's depth `d = 0.27 Q^0.39` as its mean (the coefficient read only as quoted), a parabola, banks at 0.5. No river is cut wider than the paint's 3.6 cells.
  - Level 0 and coarser keep the cells' mesh, with its hump on north-east to south-west diagonals.
  - Braided beds are S47a.
- **Measured at the plan session** (today's default, 1024², 100 m, 501 kyr, rivers from 1 km²; throwaway scripts): the ground between the cells lies a median of 3.2 m below the simulated bed along the lines (14 m at the 5th percentile, 49 m at worst; above it by 4 m at the 95th), and rises downstream on 40 % of the line's parts. With the rule as planned it rises in 0 of 24 920 steps checked. Its price: 12 % of land cells have their mean moved by over 5 cm, and cells with a river end 3.0 m higher on average, 15 m at most. Clamping the ground between a floor and a cap at the bed, as SHORES does, left rivers on raised strips in deep valleys and was dropped.
- **Measured as built** (`lmcli detail`; tables in the plan's Execute notes): on the same world the ground on the lines rises downstream in 43 of 2.14 million steps, all where a channel meets water, by 1.1 m at most. 18 % of the dry cells have their mean moved by over 5 cm, by 4.1 m rms, from -19 to +46 m: more than planned, the price of the rule that mended the deep valleys.
- **The user's look (2026-12-20):** the fault in deep valleys is gone, but the surface near rivers needs a step of its own, a base surface that follows the flow directions. It is drafted in a plan session after S47, with a prototype first (`STATUS.md`, Open questions).
- **Watch out for:** a channel must fall downstream across tile and cell borders; a smoothed line leaves the D8 cells and crosses the ones beside them; a mouth meets S46b's shore, and a lake's outflow starts at its spill, but the lake's water ends up to a third of a cell short of the spill cell's centre (THE MOVED LINE, S46f); below a lake that has filled the routing changes in most steps (Known limits), so channels there jump; rivers on plains run side by side (known limit), which will show close up; the paint exists twice (`docs/conventions.md`), and its frame time was within the target by 0.4 ms at S46e; a tile near many rivers has more to work out. M8 will pour the grid's discharge into these channels: whether one carries its discharge at its slope is written down, not built.
- **Tests:** rivers' corners are rounded and rivers join at one point; channels continue across tiles; the bed never rises downstream, on hand-made cases and on a generated map; the ground has no step; a source without routing gives the ground as before, bit for bit; the cell's mean still holds away from channels and shores; a river wider than a cell is among the cases.
- **Done when:** the tests pass, the figures above are measured again with `lmcli detail`, the frame times and the time to make a tile are within their budgets, and you have followed a river from its head to the sea.

### S47c: The ground that follows the flow (between S47 and S47a)
Added 2026-12-20 after the user's last look at S47, and planned that day (`docs/plans/s47c-plan.md`).
- **Tasks:** between the cells, a base surface that follows the flow directions takes the place of S46's curved pieces: each square of four cells is cut along the diagonal a flow link runs on, or along the higher one where none does, and the cut is rounded away from streams. S47's channels are cut into it, with their valley rule reaching 0.3 cells. Two execute sessions at most.
- **Decided (2026-12-20):**
  - The ground between the cells gives up the cells' mean everywhere (`PLAN.md`, decision log). In its place: a plane stays a plane, the base stays within the heights of the 4 x 4 cells around a point, a stream from 0.5 km² runs straight between the cells' heights, and the ground has no step.
  - The surface is the prototype's C, flow facets with soft rounding, chosen by eye from four surfaces at three places: no rounding on streams from 0.5 km², all of it (0.6 cells) from 0.7 cells away and where less than 0.05 km² drains. None of these values has a source.
  - The channels keep S47's rule, from 1 km², with a reach of 0.3 cells (proposed in the plan session, approved with the plan). A gradual start was measured and is not needed.
  - The noise, the shores and level 0 are left as they are.
  - A level -1 tile over the budget of 1 ms is reported, and the user decides at the review.
- **Measured at the plan session** (`out/s47/deep/w512.lmsnap`, 100 m cells; throwaway scripts in `out/base/`): on small diagonal rivers today's ground lies a median of 15.5 m below the cell at its centre and -13 to +24 m off the straight line between two cells; the flow facets lie on both. The exact form is within 0.4 m rms of the version the user chose from. In the deep valley the cells' means are 8.0 m rms off their heights (3.1 today) and the ground at the centres 5.4 m (7.0 today). A tile takes about 0.52 ms at levels -4 and -7 (0.38 to 0.44 today), and at level -1 about 0.83 ms in the mountains and 1.1 ms where shores are many (0.49 and 0.69 today; rough figures). Around a channel's head the ground is moved by about 2.5 m down and 5 m up at a reach of 0.3 cells (5 to 10 m and 12 to 18 m at 1 cell).
- **Measured as built (2026-12-20;** `docs/plans/s47c-plan.md`, Execute notes): on 350 591 points of streams from 0.5 km² the base is within 0.011 m of the straight line. Dry cells of the deep box, level -4: the mean off the height by 5.0 m rms, the ground at the centre by 2.9 m. A tile takes 0.51 and 0.55 ms at levels -4 and -7, and at level -1 1.00 ms in the mountains and 1.16 ms where shores are many: the second is over the budget, since the plan had not timed the links and the base for the channels' walls. Frame times are as before; the first frame after a jump chooses its patches in 8 to 19 ms (12 to 22 before); a run watched close up at 512² shows 1.2 pictures a second (1.6 before).
- **The user's looks (2026-12-20):** the land is good. Beside rivers the noise was missing, since THE MOVE faded it with the base: it now goes on to the channel and digs no hollow below the bed. Mouths on flat deltas have ragged shores, accepted as a known limit (`STATUS.md`).
- **Watch out for:** shores were not tried on the new base (DEEP WATER, held shores, mouths, outlets); near rivers the links are set up twice a tile, and once more where the patches are chosen; only 100 m cells were tried; small valleys run straight in eight directions, which S47b's gullies should hide; tests that pin heights of the old surface.
- **Tests:** a plane stays a plane; the base stays within the 4 x 4 cells around; a square without a link is cut along its higher diagonal; a stream runs straight from cell to cell; the rounding is whole away from streams and next to none on them; the ground has no step; a point has the same bits from every box; the tests of the mean go.
- **Done when:** the tests pass, `lmcli detail` gives the figures of the lines, the means and the tile time at levels -1, -4 and -7, the frame times are within their target, and you have looked at the deep valley, a hillside, a plain, shores, a river mouth and a lake's outlet.

### M4d check-up (between S47c and the large-scale work)
A short buffer step without a number, chosen by the user on 2026-12-20 when M4d paused (`docs/plans/m4d-checkup-plan.md`). It closes the built part of M4d, S45 to S47c, and is not S51: no tag, no study, no model card, and the detail's definition stays unfrozen.
- **Tasks:** the user tries the by-eye entries of "Not yet checked" in three sittings, and decides what becomes a fix and what a known limit; three refactors with the same bits (the figures of `lmcli detail` and the detail's source in files of their own, two small leftovers); Conventions and Open questions tidied; a row in `PLAN.md`'s decision log for what M4d accepted against its rules and budgets; "Fixes needed after merge" filled in for S45 to S47c.
- **Done when:** `lmcli detail` and `lmcli tile` print and write the same before and after; `ctest --preset tsan` passes without `setarch` around it; "Not yet checked" is empty or each entry left has its reason.

### S47a: Braided gravel beds (after the milestone on ground that sinks; waiting since 2026-12-20)
Split off S47 at its plan session (2026-12-19); added to S47 on 2026-12-15 at the user's request. Its own plan session (2026-12-20) measured, before any design, where a bed would lie, found next to nothing, and the user postponed the step (`PLAN.md`, decision log). No plan file was written. The draft below is as it stood, for when the step starts; two of its statements no longer hold and are marked.

**Its place** (the user, 2026-12-25, at S59; `PLAN.md`, decision log): right after the milestone on ground that sinks and a changing sea level. The plan session measures the condition below again on the worlds of that milestone and chooses the line; the bed may lie on the floors that the 3D view draws between the cells.

**Start condition** (as it stood until then): the simulation makes river reaches that are steep enough to braid, lie on sediment and have room beside them for a bed several water widths wide, in more than a handful of places on the default map. It is measured as below, and the step's plan session then also chooses the line: by the later ones the map's rivers are too small as well.

- **Measured again at S59** (2026-12-25), on S57's worlds at 500 kyr, with Leopold & Wolman's line at 5 times the mean flow, room for a bed of four water widths and 0.3 m of gravel, on river cells from 10 km². Whether the condition is met depends on what counts as room: the floor's width that the simulation stores since S56, as in part 4 of M4e's check, or the ground.

  | World | Room as stored | Room on the ground | Reaches from 1 km, as stored | From 3 km | Longest |
  |---|---|---|---|---|---|
  | Default map (512², seed 1) | 20.4 % | 0.8 % | 43 | 8 | 10.3 km |
  | 1024², seed 1 | 21.4 % | 1.0 % | 149 | 44 | 13.2 km |
  | 1024², seed 2 | 25.3 % | 0.9 % | 140 | 69 | 16.2 km |
  | 1024², seed 3 | 19.1 % | 0.8 % | 130 | 42 | 8.1 km |

  Without gravel, slope and room on the ground hold for 1.0 to 1.9 % of the cells, so the ground has hardly more room than in 2026-12-20's table; what M4e brought is the gravel and the stored floor. 90 to 93 % of the cells that qualify have a floor narrower than a cell, about 40 m in the median and 5.6 to 5.9 times the water's width. So a bed would lie on the floors that the 3D view draws between the cells since S58. By the later lines (van den Berg at 20 and 40 mm, 4 kW/m) still only 0 to 3 cells a map qualify (median bankfull flow 3.2 to 3.5 m³/s). Scripts: `out/s59/braid_start.py` and `braid_room.py` (not committed).
- **Measured at the plan session (2026-12-20;** throwaway scripts in `out/s47a/`, not committed). Worlds: the default map at 1024², 100 m cells, at 501 kyr (`out/s47/w1024.lmsnap`) and at 208 kyr; river cells with a channel piece that drain at least 10 km², 21 348 and 15 553 of them. The line: Leopold & Wolman's `S = 0.0125 Q^-0.44`, `S` the drop of the bed to the receiver over the distance, with 1, 5 and 20 times the mean discharge taken as the bankfull flow, since the line is meant for that. Room: how far to the side, at right angles to the cell's flow link, the straight line between the cells' heights stays within 1 m of the cell's bed, up to three cells out; the narrower of the two sides.

  | River cells from 10 km² (501 kyr) | Share | Median slope | Over the line at 1, 5, 20 Q | Sediment over 1 m |
  |---|---|---|---|---|
  | Room of 20 m or more (plains) | 20 % | 0.0000 | 0, 1, 2 % | 98 % |
  | Room of 8 to 20 m | 17 % | 0.0020 | 3, 14, 22 % | 78 % |
  | Room under 8 m (V valleys) | 64 % | 0.0107 | 44, 79, 88 % | 12 % |

  - Over the line at 5 Q and with room for a bed four water widths wide (the narrower side at least four half widths): 159 of 21 348 cells (0.7 %) at 501 kyr and 215 of 15 553 (1.4 %) at 208 kyr. With a bed over 20 m wide: 59 and 101 cells of a map 102 km across. With room alone it is 24 and 26 %.
  - The rivers over the line run on bare rock: sediment is 0 under 98 to 99.5 % of them at 1 and 5 Q on both worlds (at 20 Q 98 and 90 %). Their valleys leave a median of 3 m of room (2.6 to 4.1 m over the three flows and both worlds; 5 m over all river cells from 10 km²), and the ground beside them rises at 0.19 on the gentler side and 0.32 on the steeper (medians, from the bed to the next cell).
  - The rivers with room are on former sea floor and filled lakes: 36 % of them have no slope at all, and the rest lie far below the line at any of the three flows.
  - A flat floor made up in the steep valleys (four water widths wide, at most 0.8 cells) would cut 4.5 m in the median and 10 m at the 90th percentile into the steeper side, where the simulation has bare rock.
  - River deposition does not change it: with `g = g_sediment = 1` and all else as the default (512², 300 kyr), 10 million m³ are deposited of 66 000 million eroded, and 1.4 % of the cells have both the line and the room, against 0.9 % at `g = 0`.
  - Leopold & Wolman's is the most permissive line that the research found (`docs/research/s47a-braiding.md`; read by a subagent, many sources only as quoted). The later ones have a grain size, which the simulation lacks, and leave next to no braided river below a bankfull flow of 10 m³/s; ours have a median of 3.6 to 3.8 m³/s at 4 times the mean (Emmett 1975), and a quarter are above 10. With bars only up to a slope of 0.025 (Ashmore 2022), over the line are: Leopold & Wolman's 38 to 41 % of the cells; van den Berg's at a grain of 20 mm 0.8 to 1.2 %, at 40 mm 0.1 %; a total stream power of 4 kW/m 0.1 to 0.2 %. With room as well: 0 to 2 cells a map on each of the later lines. So with a criterion newer than 1957 the rivers of this map are also too small to braid, gravel floor or not.
  - Not done: other seeds, cell sizes and map sizes (a larger map has larger rivers).
- **Thought through at that session, not tried,** for painted threads: each thread is the piece's line moved sideways by an offset taken from noise at the nearest point of the line, so threads continue from piece to piece; the bed's width is carried along a piece as the bed's height is (the mean of two cells' at a piece's ends), so pieces meet with one width; a piece paints threads only between the normals to the line at its two ends, or round caps would show at every cell; the line's least width and the colour come from the whole river's discharge, so a river does not look smaller where it braids; the offsets are held so that no river is drawn wider than 3.6 cells and the search keeps its reach. A side stream ends on the main line, where no thread need be: not solved.
- **Tasks:** where a river would braid and its valley has room, a flat gravel bed wider than the water, with several shallow threads in it that part and rejoin.
- **Decide at the start:**
  - Which rivers braid. (No longer so since AF1, see above: sediment now does tell them apart, and the rivers over the line have none.) Sediment under the river does not tell them apart, nor does a line of slope against discharge. Measured 2026-12-15 with a throwaway script on the accuracy review's default world (512², 100 m, 1 Myr), on river cells that drain at least 10 km²: on land that was never sea, 98 % have more than 1 m of sediment and 98 % are steeper than `S = 0.0125 Q^-0.44`; on former sea floor 80 % and 51 %. The line is Leopold & Wolman 1957's, quoted from memory and meant for bankfull discharge: read it and its later critics first. Recommended: such a line once checked, together with the room in the valley, which is what our rivers lack.
  - What room is. In those valleys the river's downstream neighbour is typically the only one of the 8 that is not more than 2 m above it, so the grid holds no valley floor wider than a cell (E2 in `docs/studies/accuracy-review.md`). Recommended: the bed is as wide as its law says or as the ground beside it allows, whichever is less, and it never cuts into a valley side to make room; a river without room keeps its single channel. Most braided beds would then be on former sea floor and filled lakes, few in the mountains. (Measured 2026-12-20: the rivers there are too flat to braid, see above.) Wide flat valley floors like the photo's need the simulation to make them, which is for the accuracy review to rank.
  - How wide the bed is for its water, from a source that has been read. The default map's rivers are narrow: from 10 km² up the water is 6 to 8 m wide at the median, and at most 16 m on old land and 33 m on former sea floor. A bed four times as wide (a placeholder, no source) stays inside a 100 m cell everywhere on old land.
  - How many threads, and how they share the water. Recommended: shares that add up to the river's discharge, each thread with S46e's width law. Then n equal threads are together `sqrt(n)` times as wide as the single river.
  - Where the threads run. Recommended: made once for the world with the smoothed river lines, from the seed and the place along the river, not from the discharge, so that they stay where they are while a run plays; the bed narrows to the single channel as slope or room runs out, without a threshold that switches it.
  - What stands in for a braided bed from afar. Recommended: the painted line as it is, over a gravel tint as wide as the bed (S48). The scenic line is wider than a bed of four widths until a pixel covers about 16 m, so there the tint shows only closer in.
  - How the threads are drawn, now that a river's water is the painted line (S47): painted threads in both copies of the paint, or water the tiles carry.
  - Where there is room, measured on the ground as S47 leaves it: its valley bottoms keep their shape, so a narrow valley stays narrow.
- **Watch out for:** a flat bed takes more out of the cell than a channel does (cells near a channel already do not keep their mean, S47: say what the beds add); every thread falls downstream, and two that rejoin meet at one height; bars between threads stay above the water; a side stream joins at the bed's edge and must reach a thread; rivers side by side on delta plains could have beds that overlap; until S48 the beds have no gravel colour; the frame time of the paint, if the threads are painted.
- **Tests:** threads keep the river's discharge in sum, none rises downstream, and they continue across tiles; a river without room has one channel; on a run's next picture the threads are where they were, if the river is.
- **Done when:** the tests pass and you have looked at a braided river beside the photo.

### S47b: Gullies on the hillsides
Added 2026-12-14 after the user tried S46a: up close the detail is plainly noise.
- **Tasks:** on slopes, S46's noise gives way to detail that follows the way down: gullies that join and lead to S47's channels, with spurs between them. Still made up, and said to be.
- **Decide at the start:**
  - The method, after a look at what has been published (S38's research did not cover it), with every source checked. Recommended to try first: noise whose furrows run down the local slope, each finer octave also following the slopes of the coarser ones, since it stays a function of the place. The alternative, a small erosion run for each tile with a wide margin, looks more real but is slower, and neighbouring tiles agree only if the margin is wide enough.
  - How the two rules of S46 survive: each octave has a mean of exactly 0 over every cell, and is 0 at the coarser level's vertices. Both come from a lattice tied to the cells, which furrows along a slope may not keep. If the second goes, a tile must carry its parent's heights as well, in the textures, the shader and the shading check.
  - What sets depth and spacing: slope, rock, sediment, and the drainage that reaches the place. No value has a source; S50 compares.
  - What replaces it on flat ground, on sediment and near water, where there is no way down to follow.
- **Watch out for:** the direction must change smoothly across cell borders and over ridges, or the cells show; from about 6 km S46's noise shows faint lines along the cell grid (the octaves of 50 and 25 m are tied to it), which this step should remove; S47's channels keep falling downstream; the pits that M8 will have to deal with; the budget of 1 ms a tile on one thread; the 3D view's exaggeration makes gullies look deeper than they are.
- **Tests:** S46's tests, as far as the rules stay, and new ones for what replaces them; on an even slope the furrows run down it; tiles and levels agree along their edges; the direction has no jump at a cell's border.
- **Done when:** the tests pass; the tile time is within its budget; hillshades of refined hillsides beside 1 m lidar of real ones (S50's download, brought forward) have been looked at, and you accept the look.

### S48: Surface materials
- **Tasks:** outcrops on steep hard rock, sediment, gravel and sand in channels, scree below cliffs. S47a's braided beds in pale gravel, with the bars between the threads (added 2026-12-15; this part waits with S47a, as do the beds' lines below).
- **Decide at the start:** which materials, from which fields, and the thresholds; how a material looks close up (its colour alone, or a pattern made in the fragment shader, which then needs its copy in `shading_check.cpp`); what the coarser levels show for it. For the gravel beds: their colour, which has to stand out from the sediment tint around them (nearly all river cells have sediment, S47); whether higher bars are darker, as if older and grown over (recommended: not before S49b brings plants); from how far the bed's tint shows, and that it has the bed's width in both looks.
- **Watch out for:** the colour ramp exists three times and the sediment tint twice; every copy of a colour rule changes together. The gravel tint and the bed S47a cuts come from one width, not two; the tint lies under the painted line, whose coverage exists twice already.
- **Tests:** new `--check-shading` scenes that reach each material, each shown to fail when broken; one of them a braided bed, close up and from where only its tint shows.
- **Done when:** the scenes pass and you accept the look.

### S49: Rocks
- **Tasks:** rocks placed per tile from the seed, density from slope, rock hardness and S48's materials.
- **Decide at the start:** the shapes (made in code, or files with a licence in `THIRD_PARTY.md`); how far they are drawn and what stands in for them beyond; how they are lit (the 3D view has no shadows; recommended: none in M4d, written down as a known limit); whether the vertical exaggeration stretches objects.
- **Watch out for:** instance counts and memory at 4096²; nothing stands in water; the haze applies to everything drawn in the 3D view.
- **Tests:** same seed, same objects; density follows its fields; no seams between tiles.
- **Done when:** the tests pass and it runs at 30 frames a second or more on this GPU at 4096² (D10).

### S49b: Trees and plants
- **Tasks:** trees, shrubs and grass placed per tile from the seed, density from slope, height, sediment and discharge until M6 and M12 give climate and vegetation.
- **Decide at the start:** the density rule, which has no source and goes when M6 and M12 arrive; the shapes, as for rocks; how far each kind is drawn and its stand-in beyond (recommended: a tint on the ground from the same density, so a forest shows before its trees do); whether grass is objects or a colour of the ground.
- **Watch out for:** as S49; a density that crosses its threshold from step to step makes trees come and go.
- **Tests:** same seed, same objects; density follows its fields; no seams between tiles; the tint and the objects come from one density.
- **Done when:** the tests pass and it runs at 30 frames a second or more on this GPU at 4096² (D10).

### S49c: Flying through the land (moved forward; built beside M4f)
Added 2026-12-19, asked for by the user: fly through the terrain in a plane, to discover it. Accurate flight was not wanted then. Planned and built 2026-12-26 (`docs/plans/s49c-plan.md`), before the rocks and trees that it was to come after. It changes the app and the 3D camera, not the simulation.
- **Tasks:** one description of the eye for the orbit camera and a free one (THE EYE, `core/view3d.hpp`); a small plane with a motor, drag and weight (THE FLIGHT, `core/flight.hpp`), steered by keys (THE KEYS); "Fly" and what the screen shows in flight; the plane drawn ahead of the eye; checks in `--smoke` and `--check-shading` and a table in `--frame-times`.
- **Decided (the user, 2026-12-26):**
  - The keys alone steer: `A` and `D` roll, `W` and `S` move the nose, `E` and `Q` set the motor. First it was the mouse; after the first flight the user asked for keys, and for "no user input makes no plane change": without a key bank, climb and motor stay.
  - The speed follows from the motor, drag and climbing or diving, so there is no fixed speed and none that grows with the height, as the draft had it.
  - The plane can crash, and is then in the air again 300 m above the same place. The draft had it climb by itself.
  - It can fly out over the map's edge, where there is only sky. The draft had it turned back.
  - The start is a click after "Fly" or `F`, 300 m above that place. `Esc` ends the flight with the normal view of the land ahead.
  - A playing run is paused and stays paused. One line at the bottom takes the place of the controls. No map.
  - The plane is seen from behind and banks; the horizon stays level.
- **Measured at the plan session:** the ground stays as sharp as wanted up to 500 m/s straight ahead and in turns of 30 degrees a second at 200 m/s; the plane reaches 149 m/s at most.
- **Done when:** the tests pass; `--frame-times` has the flight, and it runs at 30 frames a second or more on this GPU at 4096² (D10); README has the controls and a picture; the user has flown and accepts how it feels.

### S49d: Flight mechanics like a simulator's
Added 2026-12-26 after the user's second flight in S49c: "Better flight mechanics. yaw/roll/pitch. in that step do some research how flight simulators do it. and also let the user go over a certain angle up and down." Planned 2026-12-27 and built 2026-12-28 in the cloud (`docs/plans/s49d-plan.md`).
- **Decided** (the user, 2026-12-26 to 28): real lift, drag and weight, but no full simulator with moments; the keys move a stick, the stick turns the nose, and let go, the nose stays where it is (chosen in the air among three ways of steering); the horizon tilts with the plane, without a switch; it can stall and does not spin; `Q` and `E` are the rudder, and the up and down arrows set the motor; without a key bank, climb and motor stay as they are. Loops and rolls may take up to 42 ms in 95 % of the frames, level flight and turns 33.
- **Tasks:**
  - Research first, from sources: how flight simulators work out a plane's motion, from simple to full (forces and moments with six degrees of freedom, as in JSBSim; blade elements, as in X-Plane; the simpler models of games), how they turn keys, which are only on or off, into rudder, ailerons and elevator, and what they do about stalls. It ends in two or three models to choose from, each with what it adds in the air and what it costs.
  - Yaw, roll and pitch as three controls. The plane's attitude is kept apart from its direction of flight, so that it can slip sideways and fly with its nose higher than its path.
  - No limit to the angle up or down: steep climbs and dives, loops and flying upside down, as far as the speed carries the plane. S49c holds the climb within -40 and 25 degrees and the bank within 60.
- **Watch out for:**
  - Headings have no meaning straight up, so `Flight` and `FreeCamera` hold axes and no angles. `EyeView` takes any axes, so the drawing needed no change.
  - Heights are drawn exaggerated, so angles in the picture are not the true ones. A loop is a circle in true metres and stretched on screen.
  - How fast the ground must be made: S49c measured turns of 30 degrees a second at 200 m/s as sharp and of 45 as not. Fast rolls and loops with a tilting horizon were not tried.
  - S49c's tests hold its limits and its rule for the keys; which of them go is part of the plan.
- **Tests:** steady flight and turns against values worked out by hand or by a second version in Python; the energy without motor and drag; a full loop and a full roll end in the attitude they began with; the same flight at 30 and 144 frames a second.
- **Done when:** the tests pass, a full loop and a roll can be flown by keys, the frame times keep to the limits above, and the user has flown and accepts how it feels.

### S49f: 3D models as Blender scripts, and a new plane

Added 2026-12-29 at the user's request, built and merged that day. Goal: a lasting way to make good 3D models, for the plane now and for rocks, trees and houses later. Plan and results: `docs/plans/s49f-plan.md`; how to make a model: the skill `model`.

### S49e: A fast jet to choose

Added 2026-12-29 at the user's request, built and merged that day. Goal: two planes to choose from, the small one and a much faster fighter jet, to cross the map quickly. Plan and results: `docs/plans/s49e-plan.md`.

### S50: Study and model card
- **Tasks:** frame rate, tile build time and memory at 1024² and 4096², at several distances, paused, during a run and in flight (S49c); the largest error in a cell's mean; the refined ground's roughness at 1 to 10 m against real bare-earth ground (USGS 3DEP's 1 m lidar where it exists: a new download, since S39's was the 1 arc-second one, about 30 m), with a measure chosen for that scale (`landform.py`'s were written for 100 m cells); `docs/models/detail.md`; README features, limits and pictures.
- **Done when:** the tables are written down.

### S51: Buffer and M4d review
- Finish any overruns and tidy up. You review the whole milestone, then tag `m4d`. Claude drafts M5's steps.
- Decide whether the detail definition is frozen from here on, and write down what M8 needs of the refined ground (pits, channels that carry their discharge).

**Live water is M8**, not part of M4d: a window of refined ground with real flowing water at steps of seconds, fed by the discharge of the simulated grid. Open until M8: whether what changes in the window (a channel the water cuts, a brush edit) is thrown away, or stored and its volume written back to the cells and the ledger. Writing back needs conservation between two grids, part of why D1 rejected nested grids, so choosing it means looking at D1 again.

## M4e: Rivers that build valley floors and plains (8 steps)

Drafted 2026-12-21, the first of the large-scale milestones (`PLAN.md`, decision log, 2026-12-20 and 2026-12-21). The user approved each of the four checks, the outline and the draft that day. What the draft rests on, with the trials and their pictures, is in `docs/research/valley-floors.md`; "option" below is a number of its section 6.

**What the user saw before M4e.** Every valley is a V, down to the largest rivers. Rivers cross old delta land and dried lakes in long, dead straight lines. Hardly any river has room for a braided bed, and those steep enough for one run on bare rock.

**Causes under the old defaults** (measured, research document, sections 1.1 to 1.5)
- The hillsides hand their rock to the rivers after the river law has run, so 77 % of what goes down the rivers is no part of the load that the law sees (PASSING DOWN, `sim/channels.hpp`). Rivers lay down next to nothing on land.
- A fan fills only cells that were sea at the start of the step (FILL, `sim/deltas.hpp`). New land comes up 0.2 to 0.3 m above the sea and gets nothing more, so the plains have next to no slope.
- A lake fills level (FILLING, `sim/lakes.hpp`), and its dried bed stays level for over 100 kyr.
- Sediment is always cut before rock (THE SPLIT, `sim/erosion.hpp`), so a river that cuts down keeps no gravel.
- Nothing cuts sideways.

**The check** (`PLAN.md`'s check for M4e). The default config on a 102.4 km map at 1024² (100 m cells), steps of 1000 yr, seeds 1, 2 and 3. Each part was agreed with the user:

| | Measured on | Asked | S52 | S57, the end of M4e | Real land |
|---|---|---|---|---|---|
| 1. Valley floors | rivers of 100 to 300 km² in valleys, 500 kyr | 30 to 60 % of the floors are 100 m wide or more, on each seed | 1.8, 1.9, 2.0 % | **met:** 48.8, 57.6, 46.7 % | 8 to 51 % |
| 2. Straight rivers on low ground | river cells from 10 km², water depth <0.5 m, every 50 kyr from 200 to 500 kyr | mean of at most 5 % on a dead straight reach of 1 km or more, on each seed | 10.8, 13.5, 15.7 % (500 kyr alone, all depths) | **met:** 3.2, 4.0, 3.7 % | 4 % Texas, 0 % Kansas, 14 % Yazoo; 5 % on our own hills |
| 3. Straight rivers on dried lakes | straight reaches ≥1 km among river cells draining ≥10 km² on dried lake beds, every 50 kyr from 200 to 500 kyr at which a seed has 50 km² or more of them | at most 5 % averaged over qualifying seed/time pairs | 17.4 % (9 to 55 %, 11 pairs of seed and time) | **met:** 3.1 %, 13 pairs | not found |
| 4. Rivers that could braid | river cells from 10 km², 500 kyr | at least 15 % are over Leopold & Wolman's line at 5 times the mean flow, have a floor of four water widths or more, and have 0.3 m or more of gravel, on each seed | 0.03, 0, 0 %; slope and room alone 0.8, 0.4, 0.7 % | **met:** 21.4, 25.3, 19.1 %; with the room read from the ground 1.0, 0.9, 0.8 % | slope and room alone: 5, 43, 2, 29, 9 % (gravel not known) |

- **All four parts are met** (S57, `docs/studies/s57-values.md`; written down part by part at S59). That holds at 100 m cells and steps of 1000 yr. On seed 1 it misses at 200 m cells and at steps of 500 and 5000 yr, and passes at 50 m.
- S52 gives the baseline for seeds 1, 2 and 3 (`docs/studies/s52-valleys.md`). `tools/python/study_valleys.py` prints the table with pass or fail.
- **The stored width decides from S56 on** (the user, S52): part 1 counts it, and part 4's floor of four water widths is it. The width read from the ground is printed beside it. Until S56 the ground stands in; for part 4 it has to stay within 1 m of the bed for two water widths on the narrower side.
- The crossings per 10 km are reported beside part 2 and neither pass nor fail: S39 found them the weaker measure.
- The 15 % of part 4 is a judgement, about half of what got room in the trial (28 to 34 %). The 0.3 m is a little under the 0.4 m of cover that SPACE gives with the trial values.
- The ledger closes with every new process, and `check_step.py` matches.

**Rules for all steps**
- **Trials first.** S53, S54 and S55 rest on ideas that nobody has shown to work here. Each plan session tries its idea in the program with a throwaway patch, on the check's worlds, before a plan is put to the user. If the trial misses, nothing is built, and the user decides how to go on: another idea, a check recorded as not met, or the milestone cut short.
- **The routing definition stays as it is** (`sim/flow.hpp`), with one receiver per cell. Converging routing on flats (option 4, S40's draft) is not part of the milestone.
- Every new process is tested at two or more cell sizes and at steps of 500 and 5000 yr. Every formula is checked against its paper before it is used. Papers and MIT code only; GPL code (FastScape, goSPL) is read for ideas.
- Each new rule is written out in a header and has its second version in `check_step.py`. With its keys at 0 it is off and keeps today's bits, so the pinned hashes stay. None of the frozen definitions (noise, terrain, drainage, routing, rock layers) changes. Each plan names the conventions its step touches.
- **On by default since S57.** As with AF1 before AF2, S53 to S56 used study configs for judging each rule and showing the user a world. The default changed once. The same seed now produces different terrain, and the old settings reproduce the old worlds bit for bit. Saved worlds still load with snapshot version 2 and the additional `f64` fields.
- Each step gives its cost for a default step at 4096² (2.95 s at speed 2c's final run). More than a tenth longer is put to the user.
- S57 set the values together without changing simulation rules. Earlier steps reported hillslopes, `ksn` and mean height without tuning to them. The original exception allowed changing `k` alone when the old settings prevented assessment, with reasons in the plan.

**Not in this milestone:** thick, wide valley fills like the one on the *Genesis* cover. They need sinking ground, a changing sea level, landslide dams or glaciers (Later milestones). Floors that vary along a river as much as real ones do: the rock gives a part of that (S56), and what is left becomes a known limit.

### S52: Measures and baseline
- **Goal:** one command gives the four parts of the check for a run, and today's figures are written down.
- **Tasks**
  - Move the trials' throwaway measures (`out/valley/scripts/`, not committed) into `tools/python`: the floor by cross-sections (`floor.py`), rivers with slope, room and gravel (S47a's measures), and the river's depth and width laws they use. `landform.py` holds the measures; it has the straight reaches and the classes of low ground already.
  - `tools/python/study_valleys.py` runs the check's worlds, or reads finished ones, and prints the table above with pass or fail. It also prints what is reported beside it: crossings, the floor's width by drainage area and by rock, and how much it varies along a river.
  - The same figures for the real squares of `compare_real_land.py`, where they can be had.
  - The baseline in `docs/studies/s52-valleys.md`: seeds 1 to 3 at 100 m, seed 1 at 50 and 200 m, and seed 1 with steps of 500 and 5000 yr.
- **Decided at the start** (2026-12-21; `docs/plans/s52-plan.md`)
  - Part 1 and part 4's floor count the stored width from S56 on, and the ground's is printed beside it (user). S52 builds no reading of a stored width; S56 adds it with the field.
  - Gravel is the sediment thickness as the cell stores it, 0.3 m or more, not gathered on the floor (user).
  - All snapshots are kept, one every 10 kyr. No code thins them.
  - Only the width law is copied to Python. The depth law, which no part of the check uses, is left to S56.
- **Watch out for:** the straight share depends on the cell size, so part 2 holds at 100 m only. A reach of 1 km is 5 cells at 200 m.
- **Tests:** hand-made ground for each measure: a V valley, a valley with a flat floor of known width, a river along a diagonal and one that bends.
- **Done when:** the command gives the trials' figures again (research document, sections 1.4 to 1.7) and the baseline is written. No change to the simulation.

### S53: Rivers carry the hillsides' rock
- **Goal:** rivers go on building a plain after it has become land, so that it gets a slope and rivers that bend (part 2). Option 5.
- **Known before the trial.** S41 ran a law like this before AF1, when the river law acted on every cell and the load was whole, and without delta roughness (S41b). With `g = g_sediment = 1` the straight share at 1 Myr fell from 22 to 12 % (mean of three seeds), so by half and not to 5 %. It depended strongly on the step (42, 26, 8 and 16 % at 100, 500, 1000 and 5000 yr), added crossings, and made a run about 30 % longer. So this alone will probably not do.
- **Trial,** on the check's worlds:
  1. The handed-over rock counts in `Q`, with `g` and `g_sediment` at 1 and at 2.
  2. The same with deposits that also spread over land the river built earlier (S41's method 3, delta tops). The sediment spreads, the water does not.
  3. The better of the two with trial 1's bumps of 3 km and 3 m (`out/valley/roughness-trial.patch`). They failed because new land got no more deposit and kept a tenth of them; ground that is still being built may keep them.
- **Tasks,** if a trial comes to 5 %, or the user accepts what it gives
  - The rule in `sim/channels.hpp` and `sim/erosion.hpp` (FLUX, PASSES; the exception for river cells under A DEPARTURE FROM THE PAPER goes, since `g` then no longer acts as `g R / N`), and in `sim/deltas.hpp` if deposits spread.
  - The second version in `step_erosion.py` and `step_fills.py`, with a `ctest` case that reaches it.
  - The model cards `stream-power.md` and `sediment.md`.
- **Decided** (2026-12-22; `docs/plans/s53-plan.md`, figures in `docs/studies/s53-load.md`)
  - The load alone, with `g = g_sediment = 1`; the user accepts what it gives. `g` = 2, deposits that spread and bumps were tried and dropped (user).
  - The hillsides go before the rivers in a step with `g` above 0, so no new state is saved. With `g = 0` the order and every bit stay.
  - S53 and S54 doubled `k` and `k_sediment` to preserve steepness at `n = 1`. See `docs/studies/s53-load.md` and later studies for their settings. S57 removed `--rules` and `RULES` from `study_valleys.py`.
  - S53 is judged on low ground that was never a lake, level ground left out: 3.6, 2.8 and 3.2 % at 500 kyr on seeds 1, 2 and 3 (3.5, 8.0 and 6.1 without the load). Beside it, on seed 1: 5.2 and 1.7 % at steps of 500 and 5000 yr (3.3 and 9.9 without), 0.7 and 20.4 % at 50 and 200 m cells (8.6 and 16.7 without). Part 2 as a whole is not met (8.3, 11.9 and 19.1 %) and is judged after S54, as most of the rest lies on lake beds (user).
  - The straight dams that rivers now build on level lake beds are left to S54 (user, after being pointed to the worlds).
- **Watch out for:** the passes can fail to converge with a large `g` and a long step, and such a step is refused. Without gravel, steady rivers get steeper by `(1 + g)^(1/n)`, raising land at fixed `k`. Runs with `g > 0` and river cells changed results in S53, pinned ones too if there are any. At 100 m pre-S53 `g = 1` acted as 0.2, so old figures with `g > 0` do not carry over.
- **Tests:** a river that is steady under a known supply from its hillsides has the slope of Yuan's Eq. 24, at two cell sizes; a hand-made plain below a mountain front gains height and slope; the ledger closes; symmetric under rotations and mirrors.
- **Done when:** part 2 is met, or the user has accepted the figure; the share at 500 and 5000 yr is reported beside it. Numerics change, so the review is `/code-review high`.

### S54: Lakes fill from their inlets
- **Goal:** a dried lake has a bed that slopes, with low lines that rivers follow (part 3). Option 2. And no straight dams on lake beds (next point).
- **Known from S53: dams.** With the rivers' load on, a river that crosses a level lake bed lays its rock on its own cells, one cell wide and dead straight. That gives straight dams, mostly under half a metre high and some over 10 km long, with shallow water between them: 90, 221 and 323 km² of ground under water at 500 kyr on seeds 1, 2 and 3, against 22, 107 and 27 without the load (`docs/studies/s53-load.md`). S53 was accepted with this left to S54 (the user, 2026-12-22). A bed that slopes should take the dams' cause away; that is not shown. So the trial also counts the strips between water and the area of water less than 0.5 m deep, and draws the worlds, before the plan is written.
- **Trial:** each river that enters a lake builds its own fan into it by the delta's SHAPE, with the lake's surface in the place of the sea. Only what the fans leave open fills level. No model that was read makes a lowest line for its own sake; the only ones that come free are the creases where two fans meet, so look at those first.
- **Tasks,** if the trial works
  - Inlets as sources in `sim/lakes.hpp`: for each, what its river and the hand-over bring. FILLING by fans, with a config key for their topset slope (0 is today's level fill).
  - The second version in `step_fills.py`, and `check_step.py` cases with one and with several inlets.
  - Update "a lake never rises above its water surface" wherever it is stated.
- **Decided** (2026-12-23; `docs/plans/s54-plan.md`, figures in `docs/studies/s54-lakes.md`)
  - Plain fans, without the deltas' roughness: with it more small pools stay (user).
  - In one step a lake keeps at most the room under its water, as before. Fans may stand above the water, without a limit on their height.
  - Nothing special at the exit: fans slope away from the inlets, so small shallow pools stay in far corners (accepted by the user).
  - No spreading of a river's deposit to level cells beside it: no dam of 1 km or more is left without it.
  - One key, `[delta] lake_topset_slope`, formerly 0, now 0.001 by default; fans only in a step that carries S53's load.
  - Part 3 is met (1.7 % over 12 pairs). Part 2 is 2.4, 2.4 and 5.6 % at 500 kyr; seed 3's miss, on a strait that is still filling, is accepted (user). Beside it, on seed 1: parts 2 and 3 are 4.9 and 5.0 % at steps of 500 yr, 5.1 and 2.0 % at 5000 yr, 0.1 and 0.1 % at 50 m cells, 20.2 and 18.4 % at 200 m.
- **Watch out for:** a lake with two exits is two groups. Small lakes come and go in one step, and fans for each could be slow at 4096². The flat-bed flicker and the 0.5 m drawing cutoff (Known limits) may change.
- **Tests:** a round lake with one inlet gives a fan that is symmetric about it; two equal inlets give a crease halfway; a full lake drains to its exit with no new pit; what goes in equals what is kept and what leaves, at two cell sizes.
- **Done when:** part 3 is met, or the user has accepted the figure; no straight dams are left on lake beds, or the user has accepted what is; part 2 is judged, with S53's load on; the ledger closes; the user has looked at a dried lake in the app. The review is `/code-review high`.

### S55: Gravel on the river bed
- **Goal:** a river that cuts down keeps a thin cover of gravel (part 4). Option 6, after SPACE (Shobe et al. 2017): rock is cut under the sediment, by a share `exp(-H / H*)`, instead of only once the sediment is gone.
- **Known before the trial:** the steady cover is `H = H* ln(1 + (V/r) K_r / K_s)`, 0.41 m in soft rock with our `k_sediment = 2 k`, `V/r = 1` and `H*` = 1 m, the same at every drainage area. In hard rock (`hard_k_factor` 0.5) it is 0.22 m, under the 0.3 m of part 4; with `V/r = 2` it is 0.69 and 0.41 m. SPACE needs the sediment that S53 puts into the load. Every implementation found is explicit in the slope; none is implicit, as ours must be for steps of 1000 yr and more.
- **Trial:** the law on one river in Python first, solved implicitly, against SPACE's steady slope and cover (their Eqs. 20 and 21) at steps of 100 to 5000 yr. Then as a patch on the check's worlds.
- **Tasks,** if the trial works
  - THE COLUMN and THE SPLIT in `sim/erosion.hpp` for a river cell with cover, with layers of rock below; a config key for `H*` (0 is today's rule).
  - The second version in `step_erosion.py`; `check_step.py` cases with cover on soft and on hard rock.
  - The model card, with the steady state it was tested against.
- **Decided** (2026-12-24; `docs/plans/s55-plan.md`, figures in `docs/studies/s55-gravel.md`)
  - `H*` is 1 m, the value of the published tests (user). Rivers in hard rock then carry 0.25 to 0.29 m, under part 4's 0.3 m; 1.5 m, which brings most of them over it, was turned down.
  - `V/r` is our `g`: checked in the paper (their Eqs. 11 and 31).
  - Only river cells change, and only in a step that carries S53's load. One key, `[erosion] gravel_scale_m`, formerly 0, now 1 m by default.
  - S55 and S56 used `k` = 1.875e-5 and `k_sediment` = 3.75e-5, three quarters of S54's, which keeps the steepness of rivers in soft rock.
  - A step at 4096² that takes 15 to 19 % longer, part 3 at its limit and part 2 missed on seed 3 were accepted with the plan (user).
- **Watch out for:** THE HELD COEFFICIENT keeps passes from being refused where a softer material lies below, and a cover that thins during the step brings that case back. A river may no longer cut a hard layer as fast as a soft one just because both are covered. Results must not depend more on the step than today.
- **Tests:** the steady slope and cover above, at two cell sizes and at 500 and 5000 yr; no cover on a river that gets no sediment; the ledger closes for each layer.
- **Done when:** the tests pass, and rivers from 10 km² that are over the line have a median cover of 0.3 m or more on the check's worlds. Part 4 itself needs S56. The review is `/code-review high`.

### S56: Valley floors
- **Goal:** each river cell keeps the width of its valley floor, wide in weak rock and narrow in hard rock (parts 1 and 4). Option 7.
- **Known from the trials** (research document, sections 1.6 and 1.7). Turowski et al. 2024's settled width (Eq. 15 with `q_H = 0`), approached as in Turowski et al. 2025, Eq. 11. By rock at the bed: `a` = 3.4 e-10 per year and `W_0 - W_C` = 1000 m in soft rock, 1.2 e-10 and 300 m in hard rock (pair A, chosen by the user over wide floors everywhere and over a wider pair). That gave 45 to 59 % for part 1, on ground that the floors did not change. The hard setting is an assumption: the paper's rivers are all in weak rock.
- **Tasks**
  - `docs/models/valley-floors.md` as a draft before the code: the law, the constants with their sources, and what is our own.
  - The rule in a new header of `src/sim`: the floor's width as a field of the world, in metres, from 1 km² of drainage area; relaxed exactly over a step; at least the river's width. It is saved in the snapshot. An older snapshot starts at the river's width.
  - Where a floor is wider than its cell, the ground beside the river comes down, and that rock joins the river's load in the same step.
  - Config keys for the constants, soft and hard, in every file of `configs/`, the settings panel and its help. The probe shows the width.
  - The width law is used by the simulation now, so it moves out of `core/view3d.hpp` to a header both can use.
  - `study_valleys.py` reads the stored width for parts 1 and 4, and prints the ground's beside it (decided at S52).
  - The second version in `check_step.py`.
- **Decided** (2026-12-24; `docs/plans/s56-plan.md`, figures in `docs/studies/s56-floors.md`)
  - The belt `W_0 - W_C` is 321 depths of each river, in any rock (user, after a comparison page), in place of the trials' 1000 and 300 m: with one fixed belt every brook on a plain got a floor a kilometre wide.
  - The wall is read 200 m beyond the floor's edge on both sides, so the width no longer depends on the cell size.
  - How fast the river cuts down is a running mean over 10 kyr, saved as a second field.
  - The ground beside comes down by whole cells: a cell whose centre lies under the floor is a river cell of the big river for that step. The recommended share of each cell was not taken; the plan has the reasons.
  - A river that cuts into hard rock narrows its floor at once and leaves the ground beside it as a terrace.
  - Cells that are given back so that no covered cell drains to a hillside cell keep the floor's width and cut (user).
  - It acts only in a step that carries S53's load. Section `[valley_floors]`, formerly both 0, now 3.0e-10/yr soft and 1.2e-10/yr hard by default; the belt is at most 5000 depths.
  - A step at 4096² that takes 12 to 18 % longer (12 % as built) and part 2 missed on seed 3 were accepted with the plan (user).
- **Watch out for:** creep and slides refill the floor's cells within the next steps, so the river must be able to clear them. Floors of rivers side by side on plains can overlap. A lowered cell can become a pit, or a river cell of its own. Nothing may favour the grid's directions: a floor along a diagonal must be as wide as one along a row.
- **Tests:** the settled width against Eq. 15, and the approach to it against its exact solution, at any split of the time; the same widths at two cell sizes; a straight valley along a row, a column and a diagonal; a river from soft into hard rock and back; the rock taken out equals what the river gets.
- **Done when:** parts 1 and 4 are met, or put to the user with what is missing; the ledger closes; the user has looked at a hilly valley in the app. The review is `/code-review high`.

### S57: The values set again
- **Goal:** all four parts together, with hillslopes and river steepness still near real land.
- **Tasks**
  - Compare erosion and widening rates and `hard_k_factor` against AF2’s targets (`docs/studies/af2-values.md`) and M4e’s four parts. The planned search also listed `g`, creep and other constants. See the study for exclusions.
  - Run `study_values.py --stage s57` at 50, 100 and 200 m on seeds 1 to 3 with 1000 yr steps. Compare 500 and 5000 yr on seed 1 at 100 and 200 m.
  - `docs/studies/s57-values.md`; `configs/default.toml` with the new rules on (`check-64.toml` keeps them off, with `ctest` cases that turn them on); the model cards; Known limits; the README.
- **Decided at the start** (2026-12-24, user, `docs/plans/s57-plan.md`)
  - AF2 also missed targets. Give up hillslope agreement at 200 m first, then river steepness and mean height. Keep all four M4e targets.
  - Average part 2 per seed because the share fluctuates. Keep shallow water and exclude depths ≥0.5 m where lakes hide the river. A large bay closes late on seed 3.
- **Found** ([study](docs/studies/s57-values.md), M4e grids above, real land on 51.2 km maps). With `k = 1.5e-5` and `k_sediment = 3.75e-5`, reducing the soft rate to 3.0e-10/yr brought seed 2’s floor share under 60 %. The user chose the set on 2026-12-24 after comparing the default maps. Slower rock erosion steepened hills without changing sediment plains. Slowing both materials straightened lowland rivers. All four parts pass. On seed 2 watch parts 1 (57.6 %, ceiling 60 %) and 2 (4.0 %, ceiling 5 %). Rivers still fail to merge. At 2 Myr only 200 m hillsides miss AF2’s targets with 1000 yr steps after accounting for gravel in steady incision. At 100 m, 5000 yr steps miss the incision target on seed 1.
- **Watch out for:** `g` makes rivers steeper, so `k` has to rise with it, and the slide limits and creep act on what that leaves. The new default changes the terrain in the pictures of `docs/images/`, so they are retaken in this step.
- **Done when:** the study is written, the user has chosen the set, and `study_valleys.py` gives the check's table for it.

### S58: Floors and gravel in the 3D view
- **Goal:** the floors can be seen. Most are narrower than a 100 m cell, so the cells alone do not show them.
- **Tasks**
  - The finer ground has a flat floor as wide as the stored width along the river line, with the channel in it (CHANNELS, `detail/ground.hpp`). From its edge the ground rises to the free ground.
  - A pale gravel tint on the floor where there is gravel, also from afar.
  - A 2D overlay of the floor's width, if the user wants one.
  - The pictures in `docs/images/` that show rivers up close, again, and the README's features, limits and roadmap.
- **Decided** (2026-12-25, user, after a look page; `docs/plans/s58-plan.md`)
  - The river wanders in its floor: its line stays, and the floor is moved sideways around it by slow noise of the place. In the middle it looked like a road.
  - The gravel lies in patches, densest at the river and frayed towards the floor's edge.
  - No 2D overlay of the width; the probe prints it.
  - Accepted with the plan: bluffs where a floor cuts into a steep side (up to 66 m), and floors drawn at most 10 cells wide.
- **Found:** a floor that swings quickly from side to side comes out up to a third too wide, so it swings once in about 12 cells. A level -1 tile in valleys takes 1.36 ms, 1.06 before (budget 1 ms).
- **Watch out for:** the rules of M4d still hold (finer ground is a function of the world and its place, no seams, budgets). The sediment tint exists twice. No river may rise downstream. S47a's beds will lie on this floor, so its width and the tint come from one place.
- **Tests:** the floor's width measured in the finer ground equals the stored one; no seams between tiles or levels; `--check-shading` covers the tint.
- **Done when:** the user has looked at a valley in weak rock, one in hard rock, a plain and a dried lake; the frame times are within the target.

### S59: Buffer and M4e review
- The skill `step`, "Buffer step". Finish any overruns and tidy up.
- The check's table, part by part: met, or not met and recorded with the reason.
- The start conditions of the two waiting pieces of work are measured, and the user decides:
  - **S47a** (braided beds): part 4.
  - **M4c** (meanders): rivers on the plains that merge into single large ones. None of the four parts asks for that. The crossings and the largest river's share, reported beside them, tell.
- You review the whole milestone, then tag `m4e`. Next in the order: ground that sinks and a sea level that changes.
- **Found:** the check is met on all three seeds (table above). S47a comes after the next milestone (its section), M4c goes on waiting (its start condition below).

## M4f: Ground that sinks, and a sea level that changes (8 steps)

Drafted 2026-12-25, the second of the large-scale milestones (`PLAN.md`, decision log, 2026-12-20 and 2026-12-25). The user made each decision below that day, on worlds from a throwaway patch, and approved the draft. What the draft rests on, with the trials, is in `docs/research/sinking-ground.md`; the notes, scripts, worlds and pictures are in `out/sinking/` (not committed; `RESUME.md` there says what is where).

**What the user saw before M4f.** The sea and the lakes fill up and disappear. At 500 kyr 5 to 9 % of the map is sea, 46 to 56 % at the start.

**Causes**
- The uplift map has factors from 0 to 1 only (UPLIFT MAP, `sim/uplift.hpp`), and a saved world with one below 0 is refused (`sim/world.cpp`). So no ground sinks, and the sea floor near the coast rises. Two thirds of the filling is sediment, one third that rise (`STATUS.md`, Known limits).
- The height of the sea is a constant of the program (`core/sea_level.hpp`). The simulation, the finer ground, both views and the shaders use it, and the 3D view asks for 0 when it is compiled (`core/view3d.hpp`).

**Decided for the draft** (the user, 2026-12-25)
1. **Both parts belong to it.** Sea at 500 kyr on seed 1 (200 m cells): 5 % today; 31 % with the sinking below alone, still falling slowly (39 % at 100 kyr); 15 % with a changing sea alone; 41 % with both as below, and nearly the same at every high sea.
2. **Where ground sinks: a broad pattern.** The starting ground is smoothed over 6 km. Where that is 100 m or higher the ground rises in full, at 0 m it stays, and from 200 m under the sea down it sinks in full, by 0.5 mm a year. The speed is a setting. Not chosen: a pattern that follows the starting coast, which brings the same coast back at every high sea, and 1 mm a year, by which the deepest sea floor goes down 400 m in 400 kyr (75 m with 0.5).
3. **The sea level** falls by 120 m over 80 kyr, rises again in 10 kyr, stays high for 10 kyr, and starts over. A run begins at high sea.
4. **The map's edge** sinks with the ground beside it and still does not rise. Under today's rule it stays behind as a wall, up to 390 m high at 500 kyr. Hills on the edge that no river wears down stay a known limit.
5. **On by default at the end** (S64), off until then. Saved worlds go on without sinking and with a fixed sea.
6. **The hills beside the coast do not sink.** Four trials with sinking hills gave 0 or 1 arms of the sea of 5 km or longer (Marlborough has 7 at the same 200 m cells), a sea that grows, and in two of them one more rule.
7. **The coast is reported beside a real place, not asked for** (Marlborough Sounds, New Zealand). Our valleys are too narrow to drown into long bays: 20 m above the river they are 200 m wide in the median at 100 m cells, the least such cells can show, and 1000 m there.
8. **M4e's check holds for the new default too,** all four parts, with its numbers and times.

**The check** (`PLAN.md`'s check for M4f). The default config on a 102.4 km map at 1024² (100 m cells), steps of 1000 yr, seeds 1, 2 and 3. High sea means 7 kyr after the sea has stopped rising, about as long as the real sea has stood high by now: 97, 197, 297, 397 and 497 kyr.

| | Measured on | Asked | Before M4f | Trial |
|---|---|---|---|---|
| 1. The sea lasts | the sea's share of the map at each high sea | from 197 kyr on 80 to 120 % of the share at 97 kyr, on each seed | 18, 26 and 34 % at 497 kyr, the lowest of each seed (S60) | 95, 102 and 102 % at 497 kyr (seed 1 at 200 m cells) |
| 2. M4e's check | as in M4e's table | all four parts, as in M4e's table | met | with floors that widen twice as fast, seeds 2 and 3 at 500 kyr: part 1 42 and 44 %, part 4 25 and 20 %. Part 2 about 5.2 and 4.6 % (5 asked), close to the limit; part 3 not measured |
| 3. The ledger | every run of the check | closes, and `check_step.py` matches | met | not looked at |

Reported beside Marlborough (41.3 S, 174.0 E, the same measures and cells), neither pass nor fail:

| At high sea, 100 m cells | Marlborough | Trial, seeds 2 and 3 |
|---|---|---|
| Sea, % of the square | 52 | 50 and 55 |
| Crook: the coast's length in steps of 200 m over that in steps of 6.4 km | 3.0 | 1.48 and 1.45 |
| Arms of the sea, 5 km or longer | 7 | 0 and 1 |
| River cells from 10 km² with slope and room to braid on the ground | 27 % | 0.3 and 0.5 % (5 % halfway down) |
| Rivers per 10 km of low ground | 3.7 | 4.3 and 3.0 |

- The 80 to 120 % is a judgement: a sea that keeps its size, with room for one bay that closes or opens. Part 1 hardly depends on the step: 41.1, 41.2, 41.4 and 40.8 % at 497 kyr with steps of 500, 1000, 2000 and 5000 yr (seed 1, 200 m; the last two read at 496 and 495 kyr).
- M4e's end time, 500 kyr, is at high sea. That is the hardest moment for its floors, since the flat lower rivers are drowned. Its figures at low sea are printed beside it.
- Also reported: the sea at low sea, the deepest ground, and land with more than 10 m of sediment.

**What the user will notice.** The coast moves by kilometres during a run, and what a world looks like depends on when it is stopped: wide plains with rivers at low sea, a coast against the hills at high sea. At high sea the coast is about as smooth as before M4f.

**Rules for all steps**
- With the speed of sinking and the fall of the sea at 0, every bit stays as it is, so the pinned hashes stay. None of the frozen definitions changes.
- Each new rule is written out in a header and has its second version in `check_step.py`. It is tested at two or more cell sizes and at steps of 500 and 5000 yr. Lengths in the pattern are metres, never cells.
- GPL code (FastScape, goSPL, Badlands) is read for ideas only.
- The routing definition stays as it is (`sim/flow.hpp`), with one receiver per cell.
- Each step gives its cost for a default step at 4096² (10.3 s at S57). More than a tenth longer is put to the user.
- The UI refactor is merged since 2026-12-26. S61 to S63 change files that it changed too, so a branch cut before it takes `main` in first.

**Not in this milestone:** valleys wide enough for the sea to flood (an open question of its own); faults that move, half-grabens and a pattern that changes during a run; bending of the crust and compaction; waves, cliffs and beaches (M10); slides under water; a measured sea-level curve; glaciers.

### S60: Measures and baseline
- **Goal:** one command gives the check and the table beside Marlborough for a run, and today's figures are written down.
- **Tasks**
  - Move the trials' throwaway measures (`out/sinking/scripts/`: `measure_worlds.py` with the parts it takes from `q4_coast.py` and `q4_ground.py`, `crossings.py`, `valley_width.py`) into `tools/python`.
  - A study script that runs the check's worlds, or reads finished ones, and prints both tables with pass or fail. M4e's four parts come from `study_valleys.py`, whose part 3 needs a snapshot every 10 kyr.
  - Marlborough as a square of the study script's own, not among those of `compare_real_land.py`: that table's squares are 51.2 km wide and set the "real range" of earlier studies. Its four tiles are in `out/sinking/real/`.
  - The baseline in `docs/studies/s60-sea.md`: seeds 1 to 3 at 100 m, seed 1 at 50 and 200 m, seed 1 at steps of 500 and 5000 yr.
- **Watch out for:** crook grows as cells get smaller (Marlborough 2.7 at 200 m and 3.0 at 100 m), so it is compared at equal cells only. S57's worlds can serve as the baseline if their snapshots are close enough in time.
- **Tests:** hand-made ground for each measure: a straight coast, a round bay, an arm of known length, a basin under the sea that land cuts off.
- **Done when:** the command gives the trials' figures again, and the baseline is written. No change to the simulation.

### S61: Ground that sinks
- **Goal:** part of the map sinks by the broad pattern, off by default.
- **Tasks**
  - UPLIFT MAP: the broad pattern as a second way to make the map, with config keys for the speed, the smoothing and the two heights. Today's fade stays for a speed of 0.
  - RISE: an outlet cell on dry land sinks where the map sinks and does not rise where it rises.
  - The check of a loaded world's map, and PASSES' tolerance (`sim/erosion.hpp`), which takes `rise_m` as the most that any cell moves.
  - The ledger books rise and sinking on their own lines.
  - The second version in `step_case.py` and `check_step.py`, with a `ctest` case that has a sinking edge on dry land.
  - The overlay of the uplift map and its help text, for values below 0. A model card for what moves the ground.
- **For the plan session:** whether the speed of sinking is a rate of its own or follows the uplift rate, which the app can change during a run; and what an older program should do with a world whose map goes below 0 (today's refuses it).
- **Watch out for:** a mirrored or transposed map must give the mirrored or transposed factors bit for bit, so the smoothing's sums need a fixed order. Sinking alone leaves shallow lakes on 2 to 4 % of the map and a ragged coast. S62 takes them away while the sea falls and at low sea, but not at high sea: S63a works on them, not this step.
- **Tests:** ground without rivers sinks by speed times time; the ledger closes; save and load; symmetric under rotations and mirrors; the edge sinks with the ground beside it.
- **Done when:** the trial's world comes out again (seed 1 at 200 m, fixed sea: 30.6 % sea at 500 kyr), and the user has seen one in the app. The review is `/code-review high`.

### S62: The sea level in the simulation
- **Goal:** the height of the sea is part of the world and follows a curve, off by default.
- **Tasks**
  - The level and the place in the cycle become world state, saved with the world. Everything in `sim/` that reads `sea_level_m` takes the world's: SEA and the flood (`depressions`), `flow`, `neighbours`, the fans of deltas (`fan`).
  - The curve, written out in a header: fall, length of the fall, of the rise and of the pause. Config keys, with a fall of 0 for a fixed sea.
  - The second versions in `check_step.py` and `check_routing.py`, with a level that is not 0.
- **For the plan session:** whether the level moves and heights stay, or the ground moves the other way as in the trial. My recommendation is the first: saved heights keep their meaning, and a step adds no rounding to every cell. Also which moment of a step's level counts, and how an older program is kept from reading such a world as if the sea were at 0 (a new snapshot version, or a refusal).
- **Watch out for:** a step of 5000 yr has to meet the curve's corners. A falling sea leaves thin terraces, a rising one drowned flats and walls of 20 to 40 m under water, as deltas leave some today. By the reader's estimate steps of 1000 yr lose 28 % of a fall's signal on its way up the rivers, steps of 5000 yr 67 %. Until S63 the views draw the sea at 0, so S63 follows at once and nobody is shown such a world in the app before it.
- **Tests:** a level that is moved together with all the ground gives the same world to rounding; a sea that falls and rises over ground without rivers gives the starting sea again; a delta's front follows the level; the ledger closes over a full cycle; a run stopped and gone on with equals one in one go.
- **Done when:** the trial's shares come out again within a few points (seeds 1, 2 and 3: 41, 50 and 55 % at 497 kyr with S61's sinking). The review is `/code-review high`.
- **Done** 2026-12-26: 41.1, 49.6 and 55.5 %.

### S63: The sea level in the views
- **Goal:** the app, the pictures and `lmcli` show the sea where it is.
- **Tasks**
  - The 2D map, the 3D view and its shaders, the finer ground with its shores and river mouths (`detail/tile.cpp`, HELD, THE MOVED LINE), and the shading reference and scenes.
  - The level and the part of the cycle where the app shows the time, and in `lmcli info`. Interface text by Codex.
  - What S62 left for it: take out `refuse_moving_sea` (`sim/world.hpp`) with its calls and the line in `load_map` that sets a fixed sea, and put rows for the four keys of `[sea]` on the New map page. The level of a picture is `sea_level_at(world.sea, world.time_s)`.
- **For the plan session:** whether the views count heights from the sea of the moment, which keeps `shown_height`'s rule that the sea is at 0, or take the level as a number of its own; and whether the probe gives heights over today's 0 or over the sea.
- **Watch out for:** the rules that exist twice (colour ramp, mesh vertices, haze). A coast that moves by kilometres remakes tiles over a large area at once, so the frame times are measured while the sea rises. While the sea moves, a picture's water can't serve the next step, which uses the level at its own end: about 2.3 s more for each picture at 4096², where one took about 12 s at S59.
- **Tests:** `--check-shading` with a sea that is not at 0; the same world with level and ground moved together gives the same picture; no seams at shores.
- **Done when:** the user has watched a full cycle in the app, in 2D and 3D, and the frame times are within the target.
- **Decided** (the user, 2026-12-26): the land stays and the sea moves, with heights counted from 0 m and the level as a number of its own; the heights' colours are fixed for the whole run and start at the lowest level the sea will reach; the level and the part of the cycle stand beside the clock; the card keeps the height over 0 m and gets a row "over the sea"; the four settings are under "more settings".
- **Found:** a rising sea costs a quarter of the pictures a second from afar and hardly any close up. The slowest view at the lowest sea takes 22 ms (1024², halfway out, scenic, with detail), over the 16.7 ms that `STATUS.md` counts by and within the 30 pictures a second of `PLAN.md` D10. S64 measures it again with the default that switches the moving sea on.
- **Done** 2026-12-26. The user watched the sea move in the app; no finer ground was drawn in that run (`STATUS.md`, Not yet checked).

### S63a: The coast of plains that sink (between S63 and S64)
Drafted 2026-12-26, after the user's look at S61's world: "the coast looks a bit weird". The user chose to finish S61 as built and to have this step before S64, which switches the sinking on.

- **Goal:** a sand plain that sinks ends in a coast about as closed as one that does not.
- **What is wrong:** the plain lies within decimetres of the sea and sinks by up to 0.5 m in a step of 1000 yr. The likely cause of the holes is that a river leaves its sediment only in its own line of cells, so the cells beside it go under (`docs/research/sinking-ground.md`, 5.10; not proven). Ponds of at most 1 km² within 2 km of the sea, for every 100 km of coast:

| | Ponds | Islands of at most 1 km² |
|---|---|---|
| Seed 1, 200 m, no sinking, 500 kyr | 1.7 | 2.0 |
| Sinking, fixed sea (S61), 500 kyr | 38.9 | 22.1 |
| Sinking and changing sea (trial), falling and low sea, 440 and 480 kyr | 1.2 and 0.8 | 1.7 and 1.1 |
| The same, high sea, 497 and 500 kyr | 12.6 and 16.6 | 9.7 and 12.2 |
| Seeds 2 and 3, 100 m, changing sea, wider valley floors, 497 kyr | 35.6 and 24.2 | 22.4 and 19.3 |

- **Tasks**
  - A trial first, with a throwaway patch: does the cause hold, and does the first idea below help? If not, the step stops and the user chooses again.
  - The first idea: where a river leaves sediment, part of it goes to the lower cells beside it, up to the river's own level. The water keeps its one receiver (decided 2026-12-10, after S38). This is S41's method 3, which was never tried.
  - The count above moves from `out/s61/coast/coast.py` into `tools/python`, beside `study_sea.py`'s measures.
  - The rule in a header, its second version in `check_step.py`, and the ledger.
- **For the plan session:** whether the rule holds on all low ground or only near the sea; what is asked at high sea on seeds 1 to 3 (my suggestion: at most 5 ponds for every 100 km of coast); whether it also applies where nothing sinks, which would change today's worlds and their pinned hashes, or only where the uplift map is below 0.
- **Watch out for:** the result must not depend on the order of the cells or on a mirrored map; no new pits; rivers that lose sediment to their sides build less further down, so M4e's check and the crossings are measured again; steps of 500 and 5000 yr; the ragged river mouths on flat deltas accepted on 2026-12-20 may change too.
- **Tests:** a river along a plain that sinks keeps the cells beside it over the water; the ledger closes; symmetric under rotations and mirrors; without a deposit nothing changes.
- **Done when:** the number that was asked is met on seeds 1 to 3 at high sea, and the user has looked at the coast in the app. The review is `/code-review high`.
- **Decided** (the user, 2026-12-26, after the trial): marshes in place of the first idea. In each step the mud that the deltas let go raises low ground by what it sank, to at most 0.5 m above the sea. The rule acts where ground sinks and nowhere else, and is asked for at most 15 ponds for every 100 km of coast.
- **Found:** the first idea can't reach the half of the plain that no river crosses (13.2 ponds became 12.5 on seed 1 at 200 m cells). Of the ponds that a rising sea leaves, rivers and deltas fill nearly all within 7000 years, with marshes or without; marshes prevent the new ones on the land that is built after that.
- **Done**, approved 2026-12-27: 12.5, 12.3 and 10.5 ponds on seeds 1, 2 and 3 (36.8, 36.2 and 30.0 before). S64 has to deal with M4e's part 2 on seed 2: 5.15 % with marshes, 5.80 without, 5 asked.

### S64: The values set again, both on by default
- **Goal:** the check is met with one set of values, and new worlds use it.
- **Tasks**
  - Start from the trials' values and from valley floors that widen twice as fast (`soft_rate_per_yr` and `hard_rate_per_yr` times 2). At 497 kyr that brought part 1 of M4e's check (30 to 60 % asked) from 3 to 39 % on seed 2 and from 8 to 35 % on seed 3 at 100 m, and part 4 (15 % asked) from 13 to 24 % and from 9 to 19 %, with the same sea. Times 4 is too much (80 % for part 1 on seed 1 at 200 m).
  - Seeds 1 to 3 at 50, 100 and 200 m, steps of 500 and 5000 yr on seed 1, and one run to 2 Myr, since a sea that deepens or shrinks slowly shows only then. AF2's targets for hillsides, steepness and mean height beside them, as in S57.
  - `docs/studies/s64-values.md`, `configs/default.toml`, the model cards, Known limits, and the pictures and text of the README. `check-64.toml` keeps both off.
  - The time to make a new map: the smoothing of S61 adds 10 s once at 4096² on 51.2 km and 4 s on 102.4 km, and more on a smaller map with the same cells (one to two minutes on 10 km, scaled). Measure it before the sinking goes on.
  - The time of a default step at 4096² with the sea moving: 11 to 17 % longer in S62's trial and 12 % in its finished program, where the sea had just dropped 72 m, all of it in the rivers' passes.
- **Why the floors need it:** a falling sea makes rivers cut about twice as fast (median 0.9 to 1.15 against 0.5 mm a year on seed 1), and a river that cuts fast has a narrow floor (THE NEW WIDTHS, `sim/floors.hpp`).
- **Watch out for:** part 2 of M4e's check, the straight rivers. The mean over time was about 5.2 % on seed 2 and 4.6 % on seed 3 with the wider floors, 4.3 and 4.0 % without, against 5 % asked (100 m; read at 240, 340 and 440 kyr in place of 250, 350 and 450). It is 2 to 5 % at high sea and 5 to 8 % while the sea is low. Part 3 was not measured.
- **Done when:** the study is written, the check is met or the user has accepted what is missed, and the user has chosen the set on a look page.
- **Done**, approved 2026-12-29: `docs/studies/s64-values.md`. The check is met on seeds 1 to 3 at 100 m and 1000 yr, part 2 with little room on seeds 2 and 3. A new map at 4096² takes about 3 s again, and a step at 60 kyr 4.6 s (4.4 with the program and default before).

### S64a: Hollows inland don't sink (between S64 and S65)
- **Goal:** ground that starts at or below 0 m, but isn't sea, doesn't sink (THE HOLLOWS, `sim/uplift.hpp`; `docs/plans/s64a-plan.md`). Decided by the user on 2026-12-28, the rule chosen on 2026-12-29 out of four that were tried.
- **Done when:** seed 6 has under 50 km² of lake left in its hollows at 497 kyr (384 before), M4f's check still passes on seeds 1, 2 and 3, and the user has looked at the filled plain.

### S65: Buffer and M4f review
- The skill `step`, "Buffer step". Finish any overruns and tidy up.
- The check's table, part by part: met, or not met and recorded with the reason.
- The start conditions of the waiting pieces are measured on the new worlds: **S47a** (braided beds; judged at high sea, the user, 2026-12-29) and **M4c** (rivers that merge).
- **The check, met** (S64a's worlds, 102.4 km, 100 m cells, 1000 yr; nothing in the simulation has changed since):

  | Part | Asked | Seeds 1 / 2 / 3 | |
  |---|---|---|---|
  | 1. Sea at each later high sea, of its share at 97 kyr | 80 to 120 % | 95 to 98 / 101 to 103 / 101 to 102 | met |
  | 2. M4e's 1, wide valley floors | 30 to 60 % | 31.4 / 53.7 / 49.0 | met, seed 1 just |
  | 2. M4e's 2, straight rivers | at most 5 % | 3.6 / 4.9 / 4.5 | met, seed 2 just |
  | 2. M4e's 3, the same on dried lakes | at most 5 % | 3.1 over all | met |
  | 2. M4e's 4, could braid | at least 15 % | 16.7 / 21.1 / 16.2 | met |
  | 3. The ledger closes, `check_step.py` matches | | residual at most 0.033 of its limit | met |

  Beside it: seeds 6, 7, 8 and 52 miss parts, straight rivers over whole cycles are above 5 % on seeds 2 and 3, and the default map of 51.2 km keeps 77 % of its sea at 497 kyr (`docs/known-limits.md`).
- **M4c can't start:** 3.4, 3.5 and 3.2 rivers cross every 10 km of plain at 500 kyr, where real plains have 1.0 to 1.9.
- **S47a stands as at S59:** with room as the simulation stores it, 16 to 21 % of the river cells from 10 km² could braid (29 to 37 % at the lowest sea; the default map 16 and 39 %); with room on the ground 0.4 to 0.5 % (3 %). In reaches, room as stored (`docs/plans/s65-trial/braid_reaches.py`; no reach of 1 km has room on the ground at high sea, 3 to 9 have it at the lowest):

  | World | At high sea, 500 kyr: from 1 km, from 3 km, longest | At the lowest sea, 480 kyr |
  |---|---|---|
  | 1024², seed 1 | 59, 20, 14.3 km | 164, 58, 14.3 km |
  | 1024², seed 2 | 69, 15, 7.8 km | 147, 59, 12.4 km |
  | 1024², seed 3 | 41, 8, 4.7 km | 139, 47, 19.2 km |
  | Default map (512², seed 1) | 20, 9, 8.9 km | 52, 21, 11.1 km |

  On the three maps of 1024² that is about half of S59's reaches or fewer, perhaps because high sea drowns the flat lower rivers (a guess); the default map has 20 instead of 43 from 1 km, but 9 instead of 8 from 3 km. So a bed would still lie on the floors drawn between the cells; S47a's plan session decides if that is enough.
- You review the whole milestone, then tag `m4f`. Next in the order: S65a, then S47a.

### S65a: Ponds behind deltas while the sea rises (done, 2027-01-01)
- Decided by the user on 2026-12-31, after the look at S65's worlds. A small step.
- **Goal:** the small ponds that last one step while the sea rises no longer flicker in 2D. Their cause was not the one S65 gave: deltas stopped at the new shoreline and dammed the valley behind. Now they fill it too (`docs/plans/s65a-plan.md`; `docs/models/stream-power.md`, Deltas).

### Speed 3: Steps in about half the time (the user, 2027-01-01; merged after S65a)
Plan with all measurements: `docs/plans/speed3-plan.md`, approved 2027-01-01. Four parts, each built, reviewed and merged on its own: **3a** faster steps with the same land, bit for bit; **3b** fewer passes in the rivers' erosion, which changes the land a little; **3c** the app's waits (a new picture, opening and saving); **3d** drawing in 3D, planned after a measurement on the laptop. **3a is done** (2027-01-01): 64 % of the time at 4096² on the laptop, so half is missed. **3b is done** (2027-01-02): 8 to 9 % less again (`docs/plans/speed3b-plan.md`).

## M4c: Meanders (waiting; 5 coarse drafts)

Drafted coarsely 2026-12-10, with M4b, for the user's approval; to be detailed when it starts, with what S38's research found on meanders. It waits since S44 (`PLAN.md`, decision log, 2026-12-11), and has no place in the order and no step numbers until then. PLAN.md's check for M4c: small bends grow as the linear theory says; sinuosity and bend wavelength against real rivers; the ledger closes; the views draw the line.

**Start condition:** rivers on the plains merge into single large ones. M4b did not give this (S43). **Not met at M4e's end either** (S59): 4.28, 4.17 and 3.32 rivers cross every 10 km of plain on seeds 1, 2 and 3 (3.47, 3.33 and 3.03 at S52), where real plains have 1.0 to 1.9. **Nor at M4f's** (S65): 3.4, 3.5 and 3.2. The largest river's share (at S59) of a crossing, 65 to 71 %, is inside the real range (47 to 83 %), as it was before. So M4c goes on waiting.

**At its start:** decide proposals 9 to 13 of `docs/research/m4b-m4c-methods.md` (river widths first, centreline or channel belt, C1's defaults and growth test, two steps for C2). The research also found that `PLAN.md` §3.4, cited below, lists grid lateral erosion as one approach and names no fallback.

**Why a centreline.** A bend's wavelength is about 10 to 14 river widths, so a 100 m wide river makes bends 1 to 1.5 km long: 10 to 15 cells at 100 m. Small rivers cannot show bends at these cell sizes, and D8 cannot draw a smooth one. A line with its own points, for rivers above a discharge threshold, migrates by bank erosion from its curvature (Ikeda, Parker & Sawai 1981; Howard & Knutson 1984), cuts off loops into oxbow lakes and is written into the grid. Grid-only lateral erosion (Langston & Tucker 2018) is the fallback (`PLAN.md` §3.4).

**Two problems the design step must solve before anything is built**
- **Time scale.** Large rivers migrate metres a year and cut off loops in decades to centuries. A 1000 yr step is kilometres of migration and many cut-offs, so the line needs substeps of its own, or a form averaged over time (a channel belt that sweeps the plain). Say which, and what it costs at 4096².
- **The tree.** The implicit solver needs one receiver per cell, so the line must still give a valid receiver tree: the cells under it pass water along it, and tributaries join it where they meet it.

### C1: Design and the line on its own
- From S38's research, choose the migration law, how a river becomes a line (threshold, smoothing, resampling), cut-offs, substeps, and how the line and the grid stay consistent. Write `docs/models/meanders.md` as a draft.
- Build the line alone, with no world: migration, resampling, cut-offs. Tests: a small sine bend grows at the rate the linear theory gives; the result does not depend on the point spacing or on rotating the line; cut-offs leave a closed loop.

### C2: The line and the grid
- The line carves its channel and builds its inner bank; an abandoned loop becomes a lake; the receivers follow the line; tributaries join it. The ledger closes with what bank erosion moves. `check_step.py` gains what changes erosion or routing. The line is saved with the world (snapshot version bump).

### C3: The line in the app
- Both views draw the line instead of D8 segments where a river has one (the river drawing exists twice: `shaders/map.frag` and `river_link_byte` in `core/view3d.cpp`; `docs/conventions.md`). The probe shows a river's sinuosity. `landmotun --check-shading` and `--smoke` cover it.

### C4: Study and model card
- Sinuosity, bend wavelength against width, and how fast bends move, against real rivers; dependence on `dt`, cell size and the point spacing; timing. Finish `docs/models/meanders.md`.

### C5: Buffer and M4c review
- Finish any overruns and tidy up. You review the whole milestone, then tag `m4c`.

## Later milestones (steps written when the milestone before is done)

**Large scale first** (decided by the user, 2026-12-20; `PLAN.md`, decision log). M4d is paused after S47c. The simulation in steps of about 1000 years comes next, in this order. The first is M4e above. The second is M4f. The third has no name, check or steps yet: it is drafted in a plan session of its own when its turn comes.
1. **Rivers that build valley floors and plains:** M4e, drafted 2026-12-21. M4c (meanders) waits on rivers that merge, which it did not give.
2. **Ground that sinks, and a sea level that changes:** M4f, drafted 2026-12-25. **S47a** (braided gravel beds) comes right after it (the user, 2026-12-25).
3. **More kinds of rock, faults and granite bodies** (asked 2026-12-19). What it must do was settled with the user on 2026-12-26 (`PLAN.md`, decision log), and `docs/research/rock-kinds.md` has the research, a proposal and five tests to run first. `STATUS.md`, Open questions, says what is not decided. It was to be M4d steps between S47 and S47b.
4. **Climate, then snow and glaciers:** M6, M7 and M7b, as `PLAN.md` §4 has them. `docs/research/climate.md` (2026-12-26) has the research and trials for M6 and the decisions it needs; no check or steps yet.

M5 (the sandbox) and G1 are not placed in this order. The UI refactor below ran beside it and is done.

PLAN.md §4 covers these:
- **M5:** sandbox brushes.
- **G1:** GPU benchmark.
- **M6:** climate, including your own FFT.
- **M7:** seasons and snow.
- **M7b:** glaciers.
- **M8 and later.**

**UI refactor, eight steps UI 1 to UI 8** (asked for by the user on 2026-12-20, drafted and approved 2026-12-25): the app's one long panel is taken apart into a bar with the time controls, groups with fixed places over the land, and pages of their own for a new map and the saved worlds. The draft with the 13 decisions behind it is `docs/plans/ui-refactor-draft.md`, its mockups are in `docs/plans/ui/`; each step has a plan of its own (`ui1-plan.md` and so on). It changes neither the simulation nor `lmcli`, and ran beside the large-scale work. All eight steps are built (2026-12-25 and 26), approved and merged (2026-12-26); the draft's last part says what came out differently. M5 comes after UI 8: its play, pause and speed are UI 1, and its brushes need the places.

Later sediment work with no step yet: depth-dependent marine diffusion, sea level change, and sinking under a delta's weight. Rivers that widen their valleys, floor them with gravel and go on building plains are M4e. Waves are M10.

## Verification: how each milestone is confirmed

| Milestone | PLAN.md §4 check | Confirmed by |
|---|---|---|
| M0 | Clean build from scratch; one test; `STATUS.md` | S1: fresh-clone build. S2: `ctest` passes. S3: Python PGM check prints `OK`. |
| M1 | Same seed gives same map; width and cells selectable; snapshot round-trips | S6: golden-hash test. S10: UI controls. S7 and S10: round trip, including Python. |
| M1b | Orbit and zoom; 2D view still works | S13–S15 checks; FPS shown in the app. |
| M2 | Hand-made cases; water balances; no unexplained sinks; timed at 512²–4096² | S16–S18 tests. S18: ledger residual. S17: every cell reaches an outlet. S20: timing table and the independent Python comparison. |
| M3 | Steady-state slope–area and knickpoint tests pass; time-step and resolution study written down | S24: both tests and the Python comparison. S27: the study and model card. S22–S26: ledger. |
| M4 | Sediment conserved; fans or filled basins appear; collapse test is not grid-patterned | S29 to S35: ledger. S30 and S32: filled basins and deltas. S35: roundness and symmetry tests. |
| E1 | A script creates, runs, edits and reads a world without the app | E1b: `drive_world.py`, in `ctest`. Edits are to the forcing; the ground is edited from M5. |
| M4b | Measured against real land before and after; fewer rivers side by side on plains; hillslope slopes within a number set at the start; ledger closes | S39 and S43: the tables. S41b and S42: ledger and `check_step.py`. S42: the number. **Not met:** fewer rivers side by side on plains (S43); closed without it (S44). |
| M4d | Every cell seen up close at 4096²; refined ground follows the cells and their flow directions (S47c: a plane stays a plane, it stays within the heights around, streams run straight between the cells' heights; the mean is not kept); same seed, same detail, no seams; 30 frames a second or more | S45b: every cell. S47c: the rules of the base, with how far the cells' means are off as a known limit (until S47c: the mean, in S46, S46b and S47). S46 (S46a and S46c as drawn), S47b, S49 and S49b: same seed, no seams. S45 to S49c: frame rate, measured in each; S50: the table. |
| M4e | On seeds 1, 2 and 3 at 500 kyr for floors and braiding: 30 to 60 % of the floors under rivers of 100 to 300 km² are 100 m wide or more; straight shares (≥10 km² drainage, ≥1 km reaches, every 50 kyr from 200 to 500 kyr) average ≤5 % per seed on low ground excluding water ≥0.5 m deep and ≤5 % across qualifying dried lake pairs; at least 15 % of the river cells from 10 km² have the slope, room and gravel to braid; ledger closes | S52: the measures and baseline. S53: straight rivers. S54: dried lakes. S55 and S56: gravel and floors. S57: all four passed together, ledger closed. S53 to S56: ledger and `check_step.py`. |
| M4f | On seeds 1, 2 and 3: at each high sea from 197 to 497 kyr the sea has 80 to 120 % of its share at 97 kyr; M4e's four parts still hold; ledger closes | S60: the command and the baseline. S61 and S62: ledger and `check_step.py`. S64: the check with the new default. |
| M4c | Small bends grow as the linear theory says; sinuosity and bend wavelength against real rivers; ledger closes; the views draw the line | Waiting. C1: linear growth test. C4: the comparison. C2: ledger. C3: the views. |

Throughout: nothing is merged into `main` until all tests pass in the debug preset (with AddressSanitizer and UBSan) and you have approved the review.
