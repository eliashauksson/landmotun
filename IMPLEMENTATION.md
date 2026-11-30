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

**Start**
1. Tell Claude which step to do, e.g. "do S7".
2. Claude reads `STATUS.md` and checks that `main` builds and all tests pass.
3. Claude creates a branch `step/sNN-name`.

**Claude implements**
- Writes the code and tests for that step only, with no unrequested extras.
- Runs the debug preset (with sanitizers) and the step's "done when" commands, and shows you the output.
- Where there is something to look at (window, map, 3D view), you run the app and confirm by eye. Claude can't see the window.

**You review**
- Claude summarises the change and points out what most deserves close reading: numerics, units, conservation, anything surprising.
- You read the diff (`git diff main`), run the app, ask questions and request changes.
- When you approve, Claude:
  1. updates `STATUS.md` (what's done, the next step, open questions)
  2. commits on the step branch
  3. merges into `main`
  4. pushes `main` to `origin` (the private GitHub repo), plus the new tag if the step ends a milestone. Step branches stay local.

**If a step doesn't finish:** the step branch stays unmerged, and `STATUS.md` on that branch says where it stopped. `main` always builds and passes.

**After a break:** ask Claude where things stand. Claude reads `STATUS.md` and `git log`, and runs the tests.

**Each milestone ends** with a git tag (`m0`, `m1`, `m1b`, `m2`) and a short review with Claude.

## Project layout

```
landmotun/
  CMakeLists.txt  CMakePresets.json  PLAN.md  IMPLEMENTATION.md  STATUS.md  THIRD_PARTY.md
  configs/          default.toml and test configs
  src/core/         lm_core: Field2D, RNG, hashing, math, timers, ledger  (no SDL or GL)
  src/sim/          lm_sim: noise, terrain, boundaries, routing          (core only)
  src/io/           lm_io: config reader, PGM/PNG output, snapshots      (core, stb)
  src/render/       lm_render: OpenGL views and shaders                  (core, sim, glad)
  apps/lmcli/       headless command-line tool    -> links core, sim, io only
  apps/landmotun/   SDL3 + Dear ImGui sandbox app
  shaders/          GLSL files, loaded at runtime
  tests/            Catch2 tests                  -> link core, sim, io only
  tools/python/     lmio.py, check scripts, plots; requirements.txt; .venv/ (gitignored)
  third_party/      glad/, stb/ (vendored, committed); SDL3, ImGui, Catch2 via FetchContent
  docs/models/      one model card per process
```

**The D2 engine boundary is enforced by the build.** `lm_core`, `lm_sim` and `lm_io` have no SDL or GL dependency. `lmcli` and the tests link only those libraries, so a stray GL include fails the build. All executables go to `build/<preset>/bin/`.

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
| Multithreading | Not yet. The timing results from S20 decide where it goes first. |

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
    - `debug`: `-O0 -g`, AddressSanitizer and UBSan.
    - `release`: `-O2`.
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
  - **Vertical exaggeration defaults to 1×.** When it isn't 1×, show it on screen.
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

## Later milestones (steps written when M2 is done)

PLAN.md §4 covers these:
- **M3:** command queue and time stepping; implicit stream power using the S17 stack.
- **M4:** sediment and collapse.
- **E1:** engine interface review.
- **M5:** sandbox brushes.
- **G1:** GPU benchmark.
- **M6:** climate, including your own FFT.
- **M7 and later.**

## Verification: how each milestone is confirmed

| Milestone | PLAN.md §4 check | Confirmed by |
|---|---|---|
| M0 | Clean build from scratch; one test; `STATUS.md` | S1: fresh-clone build. S2: `ctest` passes. S3: Python PGM check prints `OK`. |
| M1 | Same seed gives same map; width and cells selectable; snapshot round-trips | S6: golden-hash test. S10: UI controls. S7 and S10: round trip, including Python. |
| M1b | Orbit and zoom; 2D view still works | S13–S15 checks; FPS shown in the app. |
| M2 | Hand-made cases; water balances; no unexplained sinks; timed at 512²–4096² | S16–S18 tests. S18: ledger residual. S17: every cell reaches an outlet. S20: timing table and the independent Python comparison. |

Throughout: nothing is merged into `main` until all tests pass in the debug preset (with AddressSanitizer and UBSan) and you have approved the review.
