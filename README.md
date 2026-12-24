# landmotun

**A terrain sandbox that grows landscapes.** Generate a map, route its water into rivers and lakes, then let hundreds of thousands of years of uplift, river erosion, deposition, soil creep and landslides carve it, and watch it happen in 2D or 3D.

Written in C++20, with its own simulation code (noise, flow routing, erosion, diffusion, 3D math) and an independent Python check of the numerics.

![3D view of an eroded landscape with mountain ridges, river valleys and the lowland plains around them](docs/images/hero-3d.jpg)

*The default map after 500 000 simulated years, in the 3D view (vertical exaggeration 2×). The sand-coloured plains are ground under sediment.*

## Before and after

| Freshly generated terrain | After 500 000 years |
|---|---|
| ![Smooth noise terrain dotted with many lakes](docs/images/map-generated.jpg) | ![The same map cut into branching river valleys](docs/images/map-eroded.jpg) |
| Smooth fractal noise. Water collects in many lakes. | Rivers have cut branching valleys through layers of hard and soft rock, and the many small lakes are gone. |

## Features

**Terrain**
- Seeded fractal gradient noise: the same config gives the same map.
- Map width and cell count are yours to choose (square cells; configs accept 2 to 16384 per side, see the memory limits below).
- Each map edge is either an outlet or closed.

**Water**
- Depression filling, so every cell drains somewhere and lakes appear where water ponds.
- D8 flow routing, drainage area and river discharge from uniform rain.
- A water ledger that checks nothing is lost or created.

**Landscape evolution**
- Tectonic uplift at a set rate, fading from the coast out to sea by an uplift map (so the shallow sea floor rises and the coast moves out).
- River incision by the stream power law, solved implicitly (slope exponent `n` from 0.5 to 4).
- River deposition (Yuan et al. 2019), off by default (`[erosion] g`, `g_sediment`). Rivers lay down their own rock and what creep and landslides bring them.
- Bedrock and sediment are kept apart: rivers and creep take sediment first, and each has its own erodibility and deposition coefficient (sediment erodes twice as readily by default).
- Hillslope soil creep (linear diffusion).
- Rivers and hillsides on separate cells (`[erosion] channel_area_m2`): rivers cut only cells that drain at least that area, creep and landslides shape only the others, and what they bring to a river is carried down it at once.
- Landslides: ground steeper than its material's limit collapses, the debris runs downhill and settles as sediment, and hard rock stands steeper than soft rock and debris (`[landslides]`).
- Layers of hard and soft rock, tilted and folded: rivers cut hard rock more slowly, and reach new layers as they cut down (`[geology]`).
- On request (`gravel_scale_m`, off by default) rivers keep a thin cover of gravel on their bed and cut the rock under it, thicker on soft rock than on hard, instead of running on bare rock wherever they cut down.
- On request (`[valley_floors]`, off by default) rivers wear back the walls of their valleys: every river of 1 km² and more keeps the width of its valley floor, wide in soft rock and narrow in hard rock or where it cuts down fast. Where a floor is wider than a cell, the ground comes down to the river ([model](docs/models/valley-floors.md)).
- Lakes fill: the sediment that rivers, creep and landslides bring to a lake stays in it, up to the lake's volume, and the rest leaves at its spill. On request (`lake_topset_slope`, off by default) rivers build sloping fans into lakes, as deltas in the sea, so that a filled lake does not leave a level bed.
- Deltas: of what rivers, creep and landslides bring to the sea, a share stays around each river mouth (`[delta] kept_share`, half by default), with a gentle top and a steeper front, and the coast moves out. The rest leaves the map, as mud does on real coasts. The new land is laid down slightly uneven (`[delta] roughness`), so rivers on it wind rather than run straight.
- A rock ledger that accounts for what goes in and out, within a stated rounding limit.
- Uplift and rain can be changed on a running world (**Apply uplift**, **Apply rain**).

**Viewing and tools**
- Interactive app: 2D map with pan, zoom (to 256 pixels a cell) and a cell probe; 3D view that shows every cell near the camera and fewer further away, with an orbit camera that comes as close as 50 m and stays above the ground, lighting and haze, heights drawn 2× taller by default (1× is true scale). It leaves out the outermost 1 km on each side.
- Rivers in 3D are wider and darker the more water they carry, so one is seen to grow where others join it. Two looks: **accurate**, as wide as real rivers of that discharge, so that from afar most fade out, and **scenic**, the same close up, up to 10 times wider from afar and at least a thin line. They run on smoothed lines, and from 1 km² of drainage area on each has its own channel, as wide and as deep as its discharge says, cut into the ground between the cells.
- River, lake, log drainage area, uplift factor, sediment thickness and rock hardness overlays; the 3D view tints ground under sediment sand-coloured, and the probe splits the elevation into bedrock and sediment.
- Play, pause and single-step through geological time, with the simulation on its own thread.
- Built-in help for the settings (hover `(?)`, or press `F1`).
- Snapshots are picked in the desktop's file dialog, or typed with completion.
- Headless command-line tool, `lmcli`, for scripted runs.
- Ground finer than a cell, down to points 1 m apart or less, made up from the simulated cells and the same for the same seed. Lakes and the sea are level on it and their shores follow it. The 3D view draws it near the camera and sharpens each place as its ground is made, also while a run plays, and a switch turns it off; `lmcli` writes it as heights and pictures.
- A scripted run of the app's main paths in its real window (`landmotun --smoke`).
- Checksummed snapshots (`.lmsnap`), 16-bit heightmap export and PNG previews.
- Multithreaded, with results that don't depend on the number of threads.

## Screenshots

![The app in 3D, with its settings panel](docs/images/app-3d.jpg)

*The app: view and river controls, run controls, probe and settings on the left.*

### Overlays

The 2D map's overlays, all of the same world after 500 000 years.

| **rivers** | **log drainage area** |
|---|---|
| ![Terrain map with its rivers drawn in blue](docs/images/map-eroded.jpg) | ![Map coloured by the logarithm of drainage area, showing river networks](docs/images/drainage-area.jpg) |
| Rivers draining at least 1 km², over the ground's colours. | From purple (one cell) to yellow (the largest rivers). |
| **uplift factor** | **sediment** |
| ![Map of the uplift factor, high inland and falling to zero at the first coasts](docs/images/overlay-uplift.jpg) | ![Map of sediment thickness, thick in the filled lowlands and along valley floors](docs/images/overlay-sediment.jpg) |
| Where the land rises: from 0 (purple) at the starting coast to the full rate (yellow) inland. | Thickness on a log scale, from 1 cm or less (purple) to 100 m or more (yellow). |
| **rock hardness** | |
| ![Map of hard and soft rock, showing the bands where tilted, folded layers meet the surface](docs/images/overlay-hardness.jpg) | |
| Hard (yellow) or soft (purple) rock at the surface, also under sediment and water. | |

## Install

Tested only on Linux (Wayland, Intel Iris Xe, Mesa).

**You need**
- GCC 13 or another C++20 compiler (only GCC 13 is tested)
- CMake 3.28 or newer (only 4.2 is tested), and Ninja
- For the app: a GPU and driver with OpenGL 4.6
- For the tests and analysis scripts: Python 3.12 with `venv`
- An internet connection for the first configure, which downloads SDL3, Dear ImGui and Catch2

**1. System packages** (Ubuntu-style names)

```sh
sudo apt install git g++ cmake ninja-build pkg-config python3-venv \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev \
  libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols \
  libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
  libudev-dev libdbus-1-dev libpulse-dev libasound2-dev libpipewire-0.3-dev \
  libibus-1.0-dev
```

Install these before the first configure: SDL silently leaves out a backend whose headers are missing.

**2. Get the code and build**

```sh
git clone https://github.com/eliashauksson/landmotun.git   # private repository: needs access
cd landmotun
cmake --preset release
cmake --build --preset release
```

The programs end up in `build/release/bin/`. On Linux they ask the system for transparent huge pages for large arrays, which makes a step at 4096² faster where `/sys/kernel/mm/transparent_hugepage/enabled` is `madvise` or `always`; with `never` they run as before, only slower.

## Quick start

Open the app, then press **Play** and switch to 3D with `V`:

```sh
build/release/bin/landmotun
```

Or simulate 500 000 years without a window, then open the result:

```sh
build/release/bin/lmcli run configs/default.toml --years 500000 --save out/world.lmsnap
build/release/bin/landmotun      # then press Load; out/world.lmsnap is the default path
```

## Using the app

```
landmotun [--config <file>] [--play] [--check-shading] [--smoke]
          [--frame-times] [--allow-software-renderer] [--help]
```

| Option | Does |
|---|---|
| `--config <file>` | Terrain config to show (default: `configs/default.toml`) |
| `--play` | Start stepping the map at once |
| `--check-shading` | Compare the map and 3D shaders, drawn offscreen, with the same pictures made on the CPU, and exit (status 1 if they differ) |
| `--smoke` | Run the app's main paths in its window and exit (see Development) |
| `--frame-times` | Draw the map in 3D from fixed cameras, print how long a frame takes and how fast the map plays, and exit (see Development) |
| `--allow-software-renderer` | Run even if OpenGL is drawn on the CPU |

| Control | Action |
|---|---|
| `V` | Switch between 2D and 3D |
| `Home` | Fit the map to the window |
| `F12` | Save a screenshot, without the panel, to `out/screenshots/` |
| `F1` | Open or close the settings help |
| 2D: drag, wheel, hover | Pan, zoom, probe a cell |
| 3D: drag, right-drag, wheel | Orbit, pan, zoom |

The panel also has **Generate** (make a new map from the settings), **Save**, **Load**, **Browse...** and **Export**. **Browse...** opens the desktop's file dialog and loads the snapshot picked there; it needs an XDG desktop portal, or `zenity`. While typing in the **snapshot** field, a list shows the folders and `.lmsnap` files that fit: `Tab` completes as far as they agree, and a click takes one. Relative paths are from the folder the app was started in, and `~` is not expanded. Changing the uplift or rain field does not affect an existing world until you press **Apply uplift** or **Apply rain**; the two fade settings shape the uplift map of a *new* world only, and Apply uplift changes the rate, not the map. The overlay combo's **uplift factor** shows the map in 2D, and the probe gives the factor and the rate of the cell; **sediment** shows the thickness of the sediment, from 1 cm to 100 m on a log scale; **rock hardness** shows in 2D where the rock at the surface is hard (yellow) or soft (purple), also under sediment and water, and the probe gives the cell's rock and its factor on `k`. The geology settings shape a *new* world only. In 3D, **Detail between cells** chooses between the made-up ground finer than a cell and the simulated cells alone, and the line above it says how fine the ground on screen is. The **look** buttons choose how wide 3D draws rivers: **scenic**, with which the app starts, or **accurate**. The lower right corner says when heights are exaggerated or rivers scenic, and so does a screenshot's file name (`-ve2.0`, `-scenic`); the scenic look's least line that stands for a thin river (Accuracy and limits) is not announced. **Play** and **Step** are refused while any settings section is invalid.

## Using the command line

| Command | Does |
|---|---|
| `lmcli generate <config> --out <dir> [--save]` | Generate terrain; write a 16-bit heightmap (`ground.pgm`), `hillshade.png`, `colour.png` and the config; `--save` adds a snapshot |
| `lmcli route <config> [--heights <file>] [--save <file> [--routing]]` | Generate, route the water and print the water ledger and timings; `--heights` routes a ground from a file instead (raw float64 metres, `nx × ny`, south row first) |
| `lmcli run <config> [--from <file>] --years N --save <file> [--command <time_yr> <name> <value>]... [--routing]` | Step a world `N` years on and print the rock ledger |
| `lmcli tile <config> [--from <file>] --level L --x X --y Y --out <file>` | Write one tile of 33 × 33 points of the ground between the cells (raw float64 metres, south row first). Level `L` (-1 to -14) has `2^-L` points per cell |
| `lmcli detail <config> [--from <file>] --level L --cells I0 J0 I1 J1 --out <dir>` | Pictures of that ground between two cells' centres (`ground.pgm`, `hillshade.png`, `colour.png`), how far it is off the cells' heights, figures of its shores and river channels, and the time a tile takes |
| `lmcli info <file.lmsnap>` | Verify a snapshot and list its contents |

Give the options in the order shown. `N` must be a whole number of `[time] dt_yr` steps. With `--from`, the ground, time, uplift, rain and the uplift map come from the snapshot, as do the rock layers, and `[terrain]`, `[climate]`, `[uplift]` and `[geology]` in the config do not change them. `--routing` also saves the routing fields.

`--command` changes the uplift rate or the rain during a run (`<name>` is `uplift_m_per_yr` or `rain_m_per_yr`), and may be repeated. `<time_yr>` is the world's own time, which a snapshot carries, not counted from the start of this run. The change acts from the step boundary nearest to that time (the later one if half way), or at once if that time has passed. One that no step of the run reaches is an error, and nothing is saved. Commands are not saved in snapshots.

`lmcli --help` describes every command and option. Examples:

```sh
build/release/bin/lmcli generate configs/default.toml --out out/export
build/release/bin/lmcli run configs/default.toml --years 100000 --save out/a.lmsnap
build/release/bin/lmcli run configs/default.toml --from out/a.lmsnap --years 100000 --save out/b.lmsnap
build/release/bin/lmcli detail configs/default.toml --from out/b.lmsnap --level -3 --cells 200 200 264 264 --out out/detail
build/release/bin/lmcli info out/b.lmsnap
```

## Driving a world from Python

There are no Python bindings: a script starts `lmcli` and reads the snapshot files with `tools/python/lmio.py`. `tools/python/drive_world.py` does this from start to end. It makes a world, steps it in three parts of five steps, doubles the uplift rate and then halves the rain, prints the fields and rock ledger after each part, and checks that the result is, byte for byte, that of one `lmcli run` with the same changes. After a release build:

```sh
tools/.venv/bin/python tools/python/drive_world.py   # files go to out/drive/
```

Its calls, for a config with `dt_yr = 1000`, uplift of 0.001 m/yr and 1 m/yr of rain:

```sh
lmcli generate configs/default.toml --out out/drive/t0 --save
lmcli run configs/default.toml --from out/drive/t0/world.lmsnap --years 5000 --save out/drive/t1.lmsnap
lmcli run configs/default.toml --from out/drive/t1.lmsnap --years 5000 --save out/drive/t2.lmsnap --command 5000 uplift_m_per_yr 0.002
lmcli run configs/default.toml --from out/drive/t2.lmsnap --years 5000 --save out/drive/t3.lmsnap --command 10000 rain_m_per_yr 0.5
```

```python
import lmio  # in tools/python

world = lmio.read_snapshot("out/drive/t3.lmsnap")
ground = world.fields["bedrock"] + world.fields["sediment"]  # [j, i], south row first
rain = world.scalars["rain_m_per_yr"]
```

The ground cannot be edited yet. The rock ledger is read from what `lmcli run` prints.

## Configuration

A map and its processes are described by a small TOML file. Copy [`configs/default.toml`](configs/default.toml), which has comments explaining the settings, and edit it. Every key is required and unknown keys are errors, so an older config needs what it lacks added from the default: a `[delta]` section if written before deltas, `[erosion] k_sediment` and `g_sediment` if written before sediment had its own, a `[geology]` section if written before rock layers, a `[landslides]` section if written before landslides, `[delta] roughness` if written before rough deltas, `[erosion] channel_area_m2` (0 is off) if written before rivers had their own cells, `[delta] kept_share` (1 keeps all, as before) if written before the sea let a share go, and `[delta] lake_topset_slope` and `[erosion] gravel_scale_m` (0 is off for both) if written before fans in lakes and gravel on river beds, and a `[valley_floors]` section (both rates 0 is off) if written before valley floors. **Export** writes the same files as `lmcli generate`, and `sediment.pgm` (the sediment's thickness) once there is sediment. The height map was `bedrock.pgm` before; an old one left in the export folder is not updated.

| Section | Sets |
|---|---|
| `[map]` | Width and cell counts |
| `[terrain]` | Seed, wavelength, relief and noise octaves |
| `[boundary]` | `outlet` or `closed` for each edge; at least one outlet |
| `[climate]` | Rain |
| `[time]` | Length of a time step |
| `[uplift]` | Uplift rate, and the widths of the fade of the uplift map (inland and offshore of the coast) |
| `[erosion]` | Stream power `m` and `n`; erodibility `k` and deposition `g` of bedrock, `k_sediment` and `g_sediment` of sediment; `channel_area_m2`, the drainage area from which a cell is a river's (0 for no such split); `gravel_scale_m`, how thick the gravel on river beds gets (0 for none; it needs river cells and `g` or `g_sediment` above 0) |
| `[valley_floors]` | How fast rivers widen their valley floors in soft and in hard rock (both 0 for no floors; they need river cells and `g` or `g_sediment` above 0), and how wide a floor gets on open ground |
| `[hillslope]` | Soil creep diffusivity |
| `[delta]` | The slopes of a delta's top and front, how uneven it is laid down (`roughness = 0` for smooth), the share of a river's load that stays at its mouth (`kept_share`), and the slope of the fans that rivers build into lakes (`lake_topset_slope = 0` fills lakes level; it needs river cells and `g` or `g_sediment` above 0) |
| `[landslides]` | The steepest slope that sediment, soft rock and hard rock stand at (`sediment_slope = 0` for no landslides) |
| `[geology]` | Layers of hard and soft rock: thickness, share that is hard, its factor on `k`, dip and folds (`hard_fraction = 0` for uniform rock) |

## Development

```sh
python3 -m venv tools/.venv
tools/.venv/bin/pip install -r tools/python/requirements.txt

cmake --preset debug            # AddressSanitizer and UBSan, warnings are errors
cmake --build --preset debug
ctest --preset debug            # C++ tests and the Python checks
```

There is also a `tsan` preset (ThreadSanitizer).

`landmotun --smoke` is a check of the app itself, which `ctest` does not run because it needs a window and a GPU. It opens the window and drives it with the app's own code: it generates a small map, plays, pauses, steps, saves, loads (and compares the loaded world with the saved one bit for bit), exports, completes the snapshot path with `Tab` and a click in its list, loads a file as if picked in the file dialog (which is not opened), and pushes keys (`V`, `F1`, `F12`, `Home`), the wheel and left and right drags into SDL's event queue, so the app's real input handling runs. It prints a line per check and exits with status 1 and the failing check's name if one fails. Its files go to `out/smoke/`. Run it after changing the app's input, panel or worker thread. It sees only that things run and that the views are what the view functions give, not how anything looks, and it does not click the panel's buttons (their actions are called directly). Keep the real mouse pointer out of the window while it runs; the run fails and says so if the pointer interferes.

On KDE Plasma 6, `python3 tools/python/run_beside.py build/release/bin/landmotun --smoke` opens the window on the workspace of the terminal it is started from, whichever workspace is shown, and leaves the keyboard where it was. It works for any program and option; on other desktops the program runs as usual, with a warning.

`landmotun --frame-times` measures how fast the 3D view is drawn, from eight fixed cameras at 1920 × 1200 pixels, whatever the window's size, each with the cells alone and with the ground between them. Use the release build. It times the drawing alone, so a frame of the app takes longer. It also prints how many ground patches each camera draws, how many tiles of finer ground it needs and how long they take to arrive, and, for 16, 32 and 48 tiles a frame, how much of the ground is drawn coarser while the camera turns or zooms. Last it plays the map from two of the cameras, with and without the ground between the cells, for 12 pictures or a minute each, and prints the steps and pictures a second and how long the window stands still for a picture. On an Intel Iris Xe the slowest camera takes about 15 ms at 1024² and 21 ms at 4096², and 2 to 14 ms with the cells alone.

`tools/python/speed_compare.py` compares two builds of `lmcli`: `bits` runs 16 cases with both and requires the same snapshots, reports and errors, and `times` runs both in turn and prints the median time of each stage, the peak memory and the page faults. `times` starts two of its cases from evolved worlds, which `worlds` makes once (about 25 minutes). Keep the older program somewhere first, such as `out/speed2/main/lmcli`:

```sh
tools/.venv/bin/python tools/python/speed_compare.py bits --old out/speed2/main/lmcli --new build/release/bin/lmcli
```

Plot a snapshot with:

```sh
tools/.venv/bin/python tools/python/inspect_snapshot.py out/world.lmsnap --plot out/bedrock.png
```

The [sediment study, comparison with real land and river measures](docs/studies/s43-study.md) are made by (after a release build):

```sh
tools/.venv/bin/python tools/python/study_sediment.py --out out/s43/sediment   # many long runs
tools/.venv/bin/python -I tools/python/compare_real_land.py --ours out/s43/sediment --out out/s43
tools/.venv/bin/python -I tools/python/study_plains.py --out out/s43/plains
```

The last two download elevation tiles to `out/`.

The [study of hillslopes](docs/studies/s42-hillslopes.md) is made by `tools/.venv/bin/python -I tools/python/study_hillslopes.py --config <the default before AF2, from git show 94551e7:configs/default.toml>` (needs the elevation tiles of the comparison; about 8 GB under `out/`).

The [study of today's default values](docs/studies/af2-values.md) is made by `tools/.venv/bin/python -I tools/python/study_values.py` (the same tiles; about 30 GB under `out/`; its text has the commands).

The [study of rivers on plains](docs/studies/s39-plains.md) is made by `tools/.venv/bin/python -I tools/python/study_plains.py`, which downloads USGS elevation tiles and writes about 12 GB under `out/`.

The [baseline for valley floors](docs/studies/s52-valleys.md), M4e's check with pass or fail, is made by `tools/.venv/bin/python -I tools/python/study_valleys.py` (three worlds, 13 GB under `out/`; `--spread` adds other cell sizes and time steps, 27 GB more, and `--real` the elevation tiles of real land).

| Path | Holds |
|---|---|
| `src/core`, `src/sim`, `src/io` | Engine libraries, with no window or graphics dependency |
| `src/detail` | The ground finer than a cell, also with no graphics dependency |
| `src/session` | The app's map and simulation thread, also with no graphics dependency |
| `src/render` | OpenGL views |
| `apps/` | `landmotun` (app) and `lmcli` (command line) |
| `tests/`, `tools/python/` | Tests, independent checks and analysis scripts |
| `docs/models/` | One model card per process |
| `docs/engine-api.md` | How the programs use the library, and what is stable |

## Accuracy and limits

- Results depend a little on cell size and time step ([study](docs/studies/af2-values.md)). Once the land is steady, the mean height changes by 1 to 4 % when the cells are halved, from 200 down to 25 m, where another seed changes it by about 10 %. But the smallest rivers cut less than they should on finer cells, about 10 % less at 50 m, and at 25 m large rivers have short steep steps. Cells of 224 m or more are too large for the split between rivers and hillsides: every cell is then a river's, and creep and landslides do nothing unless `channel_area_m2` is raised or set to 0. Steps of 2000 and 5000 years give land 3 to 4 % lower than 250 to 1000 years. A run of 1 Myr is nearly steady: it balances uplift from about 1.5 Myr. With deposition (`g` above 0) rivers deposit less than `g` says, and that was not studied with these values.
- A world saved before the sea let a share go can hold towers, up to kilometres high, or rows of sand mounds at river mouths beside the map's edge. New steps make none, but landslides and creep take time to lower the mounds that are there.
- The default erosion, creep and channel values were set so that river steepness and hillslopes come near real land at 100 and 200 m cells, and so that results change little with the cell size ([study](docs/studies/af2-values.md)). River channels are as steep as the gentlest real ones measured, hillslopes match at 100 m and are too steep at 200 m, and real land has many more closed depressions. Soil creep is far stronger than measured in the field, standing in for gullies and slides the cells cannot hold. A world saved earlier keeps the rock it was made with; loaded in the app it also keeps the erosion and creep values it was saved with.
- On the plains where deltas filled the sea, rivers run side by side, unlike on the real plains measured ([study](docs/studies/s39-plains.md)). `[delta] roughness` breaks up most of their long straight lines, not all, and does not make them merge ([experiments](docs/studies/s41-experiments.md)).
- Deposition by rivers (`g`) is on dry land; lakes keep what reaches them up to their volume, and the sea keeps a share of it as deltas. What reaches the map's edge is gone.
- With `g` above 0 rivers go on building the plains they cross. On low ground that was never a lake, 3.6, 2.8 and 3.2 % of the river cells then lie on dead straight reaches in the three worlds measured at 100 m cells, against 3.5, 8.0 and 6.1 % without, so one of the three does not improve. At 50 m cells it helps more, at 200 m cells it does not help ([study](docs/studies/s53-load.md)). But on the level bed of a filled lake they build straight dams, one cell wide and mostly under half a metre high, with shallow water between them, unless `lake_topset_slope` is above 0. `g` makes rivers steeper, by `(1 + g)^(1/n)`; to keep today's steepness at `g = 1` and `n = 1`, double `k` and `k_sediment`.
- Deltas are a geometric fill, with no waves, currents or compaction. Half of what reaches a river mouth leaves the map by default (`[delta] kept_share`; real coasts keep a quarter to four fifths), and so does what a delta puts on the cells of the map's edge or has no sea left for. The sea still fills, later: of the default map it is 20 % after 100 000 years, 3 % after 500 000 and nearly gone after 600 000 ([study](docs/studies/af3-coast.md)). Real coasts also sink, and ours do not. The foreset slope's default has no source.
- The uplift map is made once, from the starting coast, and does not follow a coast that moves; the sea floor rises (by the map) where no river brings sediment, so coasts move out slowly and there is nowhere that sinks. The map is drawn in 2D only. A file saved before the map existed has none: its ground that is not base level rises at the rate and its sea does not. The map takes 8 more bytes a cell in a snapshot and in each copy of the world (the app keeps several), and 4 on the GPU; in the app it is uploaded to the GPU again with every picture of a run.
- The 3D view does not show the outermost 1 km of the map (less on small maps: at most 1/32 of the shorter side). Dry land on an outlet edge never rises, so the land beside it ends in a steep wall. The 2D map and the files have all of it, and within a few kilometres of an edge the land is still somewhat lower and steeper than it would be without one.
- The 3D view shows every cell near the camera (at 1200 pixels high and 100 m cells, within about 50 km) and every 2nd, 4th, 8th and so on further away, so that a step is about 2 to 4 pixels. Those are single cells, not averages, so small islands and peaks can be missing from a distance.
- While a run plays, the ground between the cells is made anew for every picture, so in 3D close to the ground there are fewer pictures, the run is slower and the window stands still a little longer for each picture. On an Intel Iris Xe, low over the ground at 512², a run on a laptop on mains makes 7 steps a second and shows 1.2 pictures, against 12 of each with the cells alone, and stands still for 0.15 s a picture against 0.02 s; at 4096² a step and its water take so long that it matters less (a picture every 5.5 s against 4.8). From far away it costs nothing, and the switch gives the fastest run. If the camera moves while a picture is made, the ground that has come into view is coarser at first.
- The ground between the cells is otherwise made while you look, in coarse steps first: after a jump the last of it takes about a second to arrive. Close to the ground a turn of up to 1 degree a frame keeps all of it. In faster turns and in a zoom the ground that comes into view is coarser until it is made, and so is some ground beside it: about a fifth of the ground patches at 2 degrees a frame, by one or two levels on average. Frames that make it take about 20 ms close to the ground. It takes 143 MB of graphics memory.
- The ground between the cells is made up, not simulated: a smooth surface near the cells' heights that follows the simulated flow, with noise on top whose roughness has no source. Where water collects (from about 0.05 to 0.5 km² up) it runs straight from cell to cell, so small valleys run in eight directions only; elsewhere it is rounded over about a cell. No cell keeps its height as the mean of the ground drawn in it: after 100 000 years of the default map the mean is off by 3 m on average and up to 32 m, the most in deep valleys and on ridges. Under water beside land the bed is drawn shallower than it is in the simulation, where the water hides it, so that flat land beside deep water is drawn flat; land there can still be drawn up to about 3 m above the cells around it. A shore runs where that ground meets the water, but water stands at most half a cell outside the wet cells, and dry ground at most half a cell outside the dry ones. Where the ground alone would break that it is raised or lowered to the water: in 8 % of the dry cells beside water on a new default map and 7 % after 100 000 years, by a few centimetres on average over a cell. Where a river reaches the sea over flat land the coast is ragged, with small islands, some of them square-cornered, and a strip of dry land can lie across the mouth. There the shore runs on a line made up with noise, and the lake is drawn slightly smaller than its cells; from afar such a shore is angular. On very steep shores the water can end a little too early, by less than the distance between two points of the ground drawn. A snapshot from before the seed was saved gets the detail of seed 0.
- The width of a river in 3D is 7.2 m times the square root of its mean discharge in m³/s ([sources](docs/research/s46e-river-width.md)). Real rivers scatter by about a factor of 2 around that, and below about 1 m³/s, where most rivers on these maps are, it is an extrapolation. In the accurate look a river thinner than a pixel only tints it, by the share of the pixel it covers, so from afar most rivers fade out. In the scenic look a river thinner than a line of 1.5 to 3 pixels is drawn as that line, so from afar its width is a symbol. None is drawn wider than 3.6 cells (360 m at 100 m cells, reached in the scenic look from 25 m³/s). The width steps from cell to cell. The river's water is this painted line, not a surface with a depth. Lines are painted on the ground, so a wide one also covers the foot of a valley's sides and narrower rivers beside it.
- River channels are drawn, not simulated. Along each river of 1 km² and more the ground between the cells is moved to the river bed of the simulation, so that the river falls all the way down, and rises from there to the valley's sides within about a third of a cell. The curves of the line and the shape of the valley beside it are made up. A channel ends at a low sill where it meets a lake or the sea. From afar, and with **detail** off, there are no channels.
- On the largest maps (4096²) two to five of the eight measured camera positions in the scenic look draw slower than 60 pictures a second on an Intel Iris Xe (17 to 21 ms).
- Typing in the snapshot field reads that folder, so a very large folder or a hung network mount would stall the app.
- A lake with two spills of exactly the same height fills as two lakes, each with its own cells and volume.
- A filled lake leaves a flat bed in which small pits come and go, so the river below a vanished lake can switch course from step to step. Lakes shallower than 0.5 m are not drawn. Deltas do not change this.
- With `lake_topset_slope` above 0 (0.001 in the study) rivers build sloping fans into lakes, and the straight dams are gone. Of the rivers on dried lakes 0.7 to 1.9 % are then dead straight in the three worlds measured at 100 m cells, against 6.1 to 16.0 % with level lakes; at 200 m cells it is still 18 %. Small shallow pools stay between the fans, and a wide lake that is still filling is crossed in straight lines ([study](docs/studies/s54-lakes.md)).
- With `gravel_scale_m` above 0 (1 m in the study) rivers steep enough to braid carry a median of 0.35 to 0.42 m of gravel in the three worlds measured, about 0.5 m on soft and 0.25 to 0.29 m on hard rock. The scale is that of published model tests; no measured one was found. It is one thickness for a whole cell, however narrow the river. Dead straight rivers on low ground get more frequent, and a step on a 4096² map takes about 15 % longer ([study](docs/studies/s55-gravel.md)).
- With `[valley_floors]` on, 45 to 58 % of the rivers of 100 to 300 km² have a floor of 100 m or more in the three worlds measured, near real land's share. That hard rock has the narrow floors is an assumption. The ground shows a floor only where it is wider than about two cells; below that the width is only a number, which the probe shows. Floors are more even along a river than real ones, steps of 5000 years make them about a quarter narrower, and a step on a 4096² map takes about 12 % longer ([study](docs/studies/s56-floors.md)).
- Creep from a lake's shore down into the lake fills it; creep out of a lake's cells onto its shore is not taken from the lake.
- A cell's deposition coefficient is fixed for a step by the sediment it starts with (bedrock's when bare, sediment's from 1 m, in proportion between). Its erodibility is not: rivers cut the cover and each rock layer at their own, within one step too. With `g` above 0, how far a step cuts into the next material is reckoned once, as if nothing were deposited meanwhile, and erosion needs 8 more bytes a cell while it runs.
- With `g` above 0 a step takes longer (at `g = 1` about 11 % on an evolved 4096² map, and `lmcli` then peaks at 3.4 GiB instead of 3.2), and a large `g` with a long time step can be refused.
- Rain does not affect erosion, which uses drainage area.
- Rock has two kinds, hard and soft, in layers of our own making, with no faults. Landslides take a cell's rock at the start of the step. The layers take 8 more bytes a cell in a snapshot and in each copy of the world, and a step with landslides needs 8 more while it runs; the rock hardness overlay takes 4 on the GPU, found again with every picture of a run. The overlay is 2D only. A snapshot from before the layers has uniform rock.
- Landslides are a threshold on the slope between neighbouring cells, with no trigger such as rain or earthquakes, and no dependence on a face's height. The default slopes have no source and are far gentler than real rock faces, since a slope over 100 m cells hides the cliffs within them; the same slopes do less on larger cells, and debris runs a number of cells rather than a distance. Slopes under the sea and under lakes are not limited, and creep still wears cliffs down. Landslides move little of the rock at 100 m cells, and more on finer ones. With landslides a 4096² run in `lmcli` takes about 10 % longer and peaks about 0.7 GiB higher; the app's memory with them has not been measured.
- Lake cells never erode while they are water; a lake that fills to its spill is dry land at the next step and erodes then. Maps with lakes no longer give the heights of milestone 3.
- Large maps need a lot of memory and disk. At 4096² the app peaks at about 6.5 GiB while playing in 3D (a picture every 3 to 4 s) and `lmcli run` at about 3.2 GiB; a snapshot from `generate --save` is 537 MB (8.6 GB at 16384²). Valley floors add 16 bytes a cell to the world and its snapshots (268 MB at 4096²), and `lmcli run` then peaks at about 3.6 GiB. `generate` at 16384² works (18 GiB, 4 minutes), but loading and stepping that map would need about 45 GiB and the app about 78 GiB (estimates), more than 31 GB; so 16384² cannot be stepped on a machine of that size.

How each process works: [terrain noise](docs/models/terrain-noise.md), [flow routing](docs/models/flow-routing.md), [landscape evolution](docs/models/stream-power.md), [sediment](docs/models/sediment.md).

## Roadmap

Done: the materials and sediment milestone (M4): river deposition, filling lakes, the uplift map, deltas, rock hardness and slope collapse, studied against real land, with the dependence on the time step fixed (later values brought some of it back; see [Accuracy and limits](#accuracy-and-limits)). So is the engine check (E1): the [library interface](docs/engine-api.md) was reviewed, and a Python script drives a world without the app. So is rivers and hillslopes (M4b): the hillslopes were brought close to real ones, but rivers on plains still do not merge into a few large ones. Paused: zooming far into the map (M4d), with ground, rocks, trees and plants finer than a cell, made from the simulated world. The finer ground, its shores and rivers as wide as their discharge are drawn. An [accuracy review](docs/studies/accuracy-review.md) of the whole simulation came next; three fixes from it are done: rivers and hillsides on separate cells, the tuned values set again, and a sea that loses part of what rivers bring. The 3D view no longer draws mounds on delta fronts that are flat in the simulation. A step on a large map takes about half the time it took, with the same results. Lake shores lost their straight edges, and rivers got channels in the finer ground. The ground between the cells now follows the valleys, so that the land near rivers looks right. Braided gravel beds wait: the simulated rivers that are steep enough to braid run on bare rock in narrow valleys, and the plains are too flat. Gullies, surface materials, rocks, trees and plants wait too: the simulation in large steps comes first, since detail made from the world can only be as good as the world. Next, in this order: rivers that build valley floors and plains (M4e, eight steps, of which five are built: the measures, rivers that carry the hillsides' rock, lakes that fill from their inlets, gravel on river beds, and valley floors; the new rules are off by default until the values are set again); ground that sinks and a sea level that changes; more kinds of rock, faults and granite bodies; then climate, snow and glaciers. Large rivers that meander (M4c) wait until rivers merge. Later milestones include editing brushes and flowing water in a local window.

Current state: [`STATUS.md`](STATUS.md) · Steps: [`IMPLEMENTATION.md`](IMPLEMENTATION.md) · Decisions: [`PLAN.md`](PLAN.md) · Third-party code: [`THIRD_PARTY.md`](THIRD_PARTY.md)
