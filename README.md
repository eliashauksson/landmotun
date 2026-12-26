# landmotun

Start with a smooth landscape dotted with lakes. Give it rain and let the land rise. Over hundreds of thousands of simulated years, rivers cut through the ridges, lakes fill with sediment and new plains grow out into the sea. Watch it happen in 2D or 3D, or run the same simulation from a script.

![Mountain ridges and branching valleys above sand-coloured plains](docs/images/hero-3d.jpg)

*The default map after 500 000 years. Heights are exaggerated 2×. The sand colour marks ground covered by sediment.*

## Before and after

| At generation | After 500 000 years |
|---|---|
| ![Smooth hills with water pooled in depressions](docs/images/map-generated.jpg) | ![A network of blue rivers cutting through the hills](docs/images/map-eroded.jpg) |
| Fractal noise sets the initial heights. | Rivers have cut valleys through layers of hard and soft rock. The many small lakes have disappeared. |

[Install](#install) · [Quick start](#quick-start) · [Features](#features) · [App](#using-the-app) · [Command line](#using-the-command-line) · [Python](#driving-a-world-from-python) · [Configuration](#configuration) · [Accuracy and limits](#accuracy-and-limits) · [Development](#development) · [Roadmap](#roadmap)

## Install

Testing has been limited to Linux with Wayland, Intel Iris Xe graphics and Mesa. The default world uses seed 1 and has 512 × 512 cells, each 100 m across. For bigger worlds, [check memory and disk use](#memory-and-disk) before choosing a grid.

- Build with a C++20 compiler, CMake 3.28 or newer and Ninja. Only GCC 13 and CMake 4.2 have been tested.
- The interactive app needs a GPU and driver supporting OpenGL 4.6. `lmcli` runs without a window.
- Tests and analysis scripts use Python 3.12 with `venv`.
- The first configure needs internet access to fetch SDL3, Dear ImGui and Catch2. Install the development headers first. SDL silently omits backends whose headers it can't find.

On Ubuntu-style distributions, install these packages.

```sh
sudo apt install git g++ cmake ninja-build pkg-config python3-venv \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev \
  libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols \
  libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
  libudev-dev libdbus-1-dev libpulse-dev libasound2-dev libpipewire-0.3-dev \
  libibus-1.0-dev
```

Clone the private repository with an account that has access, then build both programs.

```sh
git clone https://github.com/eliashauksson/landmotun.git
cd landmotun
cmake --preset release
cmake --build --preset release
```

## Quick start

Run these examples from the project root. For a first look, start the app, press **Play** in the bar at the bottom (or `Space`), then press `V` to see the valleys in 3D. **Pause** stops the run and **Step** advances it by one time step, 1000 years by default. The button at the top right with the world’s name opens your worlds, and the [first tile](#making-a-new-map) there makes a landscape of your own.

```sh
build/release/bin/landmotun
```

To reach the age shown above in one run, simulate without a window and save into the app’s folder. Then start the app, click the world’s name at the top right and choose the tile of the saved world.

```sh
build/release/bin/lmcli run configs/default.toml --years 500000 --save out/worlds/seed-1-500kyr.lmsnap
build/release/bin/landmotun
```

## Features

**Follow the water.** Choose the map width, cell counts and which edges drain. The same settings and seed give the same terrain. The model fills depressions to their spills and routes water across the filled surface to the sea or an outlet. Each flowing cell sends its water to one of eight neighbours (D8). Its drainage area includes the cell itself and every cell upstream. Multiply that area by the uniform rainfall rate to get discharge, the volume of water passing through per unit time. A water ledger checks the balance.

**Follow the rock.** Uplift raises the land and some shallow seabed. Rivers cut down through tilted, folded layers, more slowly in hard rock. The model solves the stream power law implicitly, using drainage area and slope. On hillsides, soil creeps downhill by linear diffusion. Hillsides above their material's slope limit collapse and debris runs downhill and settles as sediment. Hard rock can stand steeper than soft rock or loose debris.

Drainage area normally separates river cells from hillsides. Wide floors can add neighbouring cells to a river. In the same step, rivers carry away the rock that creep and landslides deliver to them. Lakes trap material and deltas grow around river mouths. A rock ledger accounts for inputs and losses within a stated rounding limit.

**Watch rivers build valley floors.** River deposition on land, sloping fans in lakes, gravel cover and widening valley floors are all **on by default**. Close up, the 3D view shows the floors and the gravel on them. See [Configuration](#configuration) for how they work together and [Accuracy and limits](#accuracy-and-limits) for what changed in the measured worlds.

**Repeat a run.** The multithreaded C++20 engine implements its own noise, routing, erosion, diffusion and 3D maths. Results are independent of thread count. The app runs the simulation on a separate thread. Both programs use checksummed `.lmsnap` files, and independent Python implementations check the numerics.

## Using the app

```text
landmotun [--config <file>] [--play] [--check-shading] [--smoke]
          [--frame-times] [--allow-software-renderer] [--help]
```

| Option | Effect |
|---|---|
| `--config <file>` | Start from this terrain config. The default is `configs/default.toml`. |
| `--play` | Start the simulation immediately. |
| `--allow-software-renderer` | Allow OpenGL rendering on the CPU. |
| `--check-shading` | Compare offscreen map and 3D shader images with CPU references, allowing a difference of 1 per colour channel on a 0–255 scale. Exit with status 1 on failure. |
| `--smoke` | Exercise the app in its window and exit. Incompatible with `--play`, `--check-shading` and `--frame-times`. |
| `--frame-times` | Measure 3D drawing and playback from fixed cameras and exit. See [Development](#development) for both performance and smoke checks. |
| `--help` | Print usage and exit. |

### Screenshots

![3D landscape with Step, Play, the time, pace, step size, uplift and rain in a bar at the bottom; at the right the buttons Processes, the world (“seed 1, not saved” or its name) and Help, and below them a compass, 2D and 3D, and whole map; in the lower right corner the button “heights 2x, rivers wider”; and at the top left the ground colour button and its legend; on the land a red pin, and beside it the card with the values of that spot](docs/images/app-3d.jpg)

### Controls

| Input | Action |
|---|---|
| `V` | Switch between 2D and 3D. Both show the same place at the same size. |
| `Home` | Show the whole map, in 2D or 3D. In 3D it also turns north up. |
| `N` | Turn the 3D view so that you look north. Place, height and distance stay. |
| `Space` | Play or pause, even when a button has the keyboard's focus. `Enter` presses that button. |
| `.` (full stop) | Take one step. |
| `Ctrl+S` | Save the world in `out/worlds/` under a new name. |
| `+`, `-` | Play faster or slower, by one place in the pace list. |
| `H` | Hide or restore all controls. Scale warnings and problems stay visible. |
| `Esc` | Close one thing at a time: an open list, then the message, then the card, then an open panel, then the question about an unsaved world and finally the New map or Worlds page. |
| `F12` | Save the view without the controls in `out/screenshots/` |
| `F1` | Open or close the help. If the controls are hidden, it brings them back. Hover over a control in the bar, in a panel or on a page, or over a button at the top, for its explanation. |
| `F3` | Show or hide the technical numbers at the left, such as drawing speed and step times. |
| Click the land | Pin a card with the values of that cell, in 2D or 3D. |
| 2D drag, wheel | Drag to pan. Use the wheel to zoom to the mouse, up to 256 pixels per cell. |
| 3D drag, right-drag, wheel | Drag to orbit or right-drag to pan. Use the wheel to zoom to the mouse. |

While typing in a field, only `F1`, `F3`, `F12` and `Ctrl+S` still work as app shortcuts. The full stop, `+` and `-` follow the typed character on every layout, including number pad `+` and `-`.

The bar at the bottom has two lists, **pace** and **step size**, and you can change both while playing. Pace sets how many simulated years pass in a second (5,000 at first). Below the time you see the actual pace whenever the computer falls behind or you choose “as fast as it can”. The button at the right end shows the current uplift and rain and opens the panel **Uplift and rain**.

Step size sets years per step from the next step. At a given pace, longer steps require fewer calculations so slower computers can get further, but rivers lose accuracy.

Above the bar, success messages disappear after 4 seconds. Problems stay until dismissed with × or Esc. A refused step pauses play and brings advice.

Click the land to pin a card to that spot. It says how high the ground is, what it is made of and how much water passes, and it stays up to date during a run, so you can watch one place change. The values are those of the simulated cell, without the detail that 3D adds between cells. When a hill hides the spot, only the white ring of the pin is drawn. **copy exact values** puts every value of the cell on the clipboard with all its digits.

The app lifts the 3D camera to keep it above ground. Lighting and haze help show depth. The button in the lower right corner says what is not to scale and opens the panel **3D look**. There, set the heights to 1× with **true scale** or leave them at 2×. **Detail between cells** starts on. It adds an invented surface near the camera, reproducible from the world and seed, with points down to 1 m apart or less. Press `F3` to see the current spacing. Turn the detail off to see just the simulation grid.

In the same panel, choose the river width: **true** for estimated widths, or **wider from afar** (the default) to see distant streams. Rivers grow wider and darker as tributaries join. Screenshot names record what is not to scale: `-scenic` for wider rivers, `-ve2.0` for doubled heights. The [minimum line width for distant rivers](#river-widths-and-channels) has no separate warning.

### Overlays

These views show the same world at 500 000 years. The button at the top left chooses what colours the ground, in 2D and in 3D, and the legend beside it gives the values. The same list has boxes for **Rivers** and for **Sea and lakes**. What you cannot choose is grey and says why. A world may lack a colour, **Drainage area** already shows the rivers in yellow, and 3D always shows sea and lakes.

| Rivers | Drainage area |
|---|---|
| ![Blue rivers over terrain colours](docs/images/map-eroded.jpg) | ![Yellow drainage branches on purple ground](docs/images/drainage-area.jpg) |
| Blue lines mark rivers draining at least 1 km². | Purple marks one cell (0.01 km²), yellow the largest rivers (340 km²). |
| **Uplift** | **Sediment** |
| ![Uplift fading from yellow inland to purple offshore](docs/images/overlay-uplift.jpg) | ![Sediment concentrated on plains and valley floors](docs/images/overlay-sediment.jpg) |
| Yellow is the full uplift of 1 mm a year, purple zero. The fade crosses the original coast. | Logarithmic scale from 1 cm or less (purple) to 100 m or more (yellow). |
| **Rock hardness** | **In 3D** |
| ![Folded bands of hard and soft rock](docs/images/overlay-hardness.jpg) | ![3D landscape coloured by sediment with rivers and the sea over it](docs/images/overlay-3d.jpg) |
| Yellow marks hard rock and purple soft rock at the top of the bedrock, even under sediment or water. | The same colours for sediment, with rivers and the sea over them. |

### Making a new map

![Settings appear on the left. On the right, coloured land and sea have a button on each edge. Back and Create are at the bottom right.](docs/images/new-map.jpg)

The first tile on **Worlds** opens this page with the settings of your world. The preview follows every change. It uses the map’s formula on up to 200 × 200 of its cells and shows the land before rivers cut into it, without the hard rock. The buttons around it say where water leaves the map, and at least one edge has to stay open. **more settings** has the exact cell counts, the rock layers and folds, and how uplift fades at the coast. A red border marks a value you must fix before you can create the map.

**default values** restores this page’s settings from `configs/default.toml`, but not the values under **Processes**. **Back**, × or `Esc` keeps your world. **Create** replaces it and asks first if it isn’t saved. The new map keeps your values under **Processes** too. With the same seed and settings, you get the same world as with `lmcli generate`.

### Changing a world

- You can set the rock layers and how uplift fades at the coast only when making a new map.
- **Play** and **Step** check the settings against the world on screen. Changing the step size or a value under **Processes** while playing keeps the other settings that the run was started with.
- To change the uplift and rain of the world on screen, use the panel **Uplift and rain**. A slider counts when you let it go, a number when you press `Enter` or leave the field. Changes take effect from the next step, even while playing. Until then a new value is yellow, with the old one beside it. The uplift map stays fixed. The two values on the New map page only set the initial uplift and rain.
- **Processes**, at the top right, changes how rivers, valley floors, hillsides, landslides and deltas work, also from the next step. Each process has one main slider, and a button such as “7 more” shows the rest. Values that differ from `configs/default.toml` are yellow; “reset” and “all defaults” bring them back. A value that isn't allowed stays in its field with a red border and the reason, and the world keeps the old one. The help gives the config key for each name, such as `[erosion] k` for “cut rock”. A snapshot keeps the values that the last step used, not a change still waiting.

### Your worlds

![The page Worlds: a name field and Save at the top, then tiles with pictures of saved worlds, the first one “New map...”; at the bottom Picture, Export heights, a path field, Open and Browse...](docs/images/worlds.jpg)

The button with the world’s name opens this page and pauses the run. **Save** stores the world on screen in `out/worlds/`, with a small picture beside it. The name is made from the seed and the age, such as `seed-1-400kyr`, and you can change it. If the name is taken, `-2` or a higher number is added, so a save never replaces a file. `Ctrl+S` does the same without opening the page.

Click a tile to open that world. The newest save comes first, and worlds you opened from other folders since the start of the app come last. A grey tile has no picture, as with worlds saved by `lmcli`, or its file cannot be read. In that case the tile cannot be clicked, and holding the mouse over it shows the reason. If the world on screen isn’t saved, the page asks before replacing it: **Save first**, **Don’t save** or **Cancel**. Closing the app doesn’t ask.

To open a file from elsewhere, such as an older save at `out/world.lmsnap`, type its path at the bottom and press `Enter` or **Open**. Relative paths start in the launch directory and `~` stays literal. As you type, matching folders and `.lmsnap` files are listed. `Tab` completes the common prefix, or click a match. Listing a huge directory or a stalled network mount can freeze the app. **Browse...** opens the file you pick in the desktop dialog, which needs an XDG desktop portal or `zenity`.

**Export heights** writes the same files as `lmcli generate` to a new folder in `out/export/`, named like the save. If sediment is present, it also writes its thickness to `sediment.pgm` with `sediment.toml`. **Picture** does the same as `F12`: it saves the land without the controls in `out/screenshots/`.

## Using the command line

The release build puts both programs in `build/release/bin/`. Run `build/release/bin/lmcli --help` for the full command list. Give options in the order shown.

```text
lmcli generate <config> --out <dir> [--save]
lmcli route <config> [--heights <file>] [--save <file> [--routing]]
lmcli run <config> [--from <file>] --years N --save <file> [--command <time_yr> <name> <value>]... [--routing]
lmcli info <file.lmsnap>
lmcli tile <config> [--from <file>] --level L --x X --y Y --out <file>
lmcli detail <config> [--from <file>] --level L --cells I0 J0 I1 J1 --out <dir>
```

| Command | Result |
|---|---|
| `generate` | Initial terrain as a 16-bit `ground.pgm` with `ground.toml`, PNG previews (`hillshade.png` and `colour.png`) and `config.toml`. Add `--save` for `world.lmsnap`. |
| `route` | Water ledger and stage timings for generated terrain or an `nx × ny` grid supplied with `--heights`. A saved snapshot includes drainage area, discharge and lake depth. |
| `run` | Snapshot and rock ledger after another `N` years. Choose a whole number of `[time] dt_yr` steps. |
| `info` | Check the snapshot checksums and list its contents. |
| `tile` | One raw tile of 33 × 33 ground heights. Tile (0, 0) starts at the southwest cell centre. |
| `detail` | `ground.pgm`, `ground.toml`, `hillshade.png` and `colour.png` from cell centre (I0, J0) to (I1, J1), with water at its surface level. Reports height deviations, shore and channel measurements and time per tile. |

`--routing` adds the filled surface, routing surface and receivers. On `run` it also adds the drainage and lake fields for the final terrain.

Both `tile` and `detail` sample the invented ground between cells. Levels −1 to −14 give `2^(-L)` intervals per cell. For `detail` both indices must increase and the image must fit within 4096 points per side. Raw `tile` output and `route --heights` input use little-endian float64 metres without a header, south row first, west to east.

### Resume or change a run

With `--from`, match `[map]` to the snapshot. The snapshot supplies terrain, time, layers, uplift map, uplift rate and rain. Editing `[terrain]`, `[geology]`, `[uplift]` or `[climate]` won't replace those values. The config supplies the boundaries and, for `run`, time step and process settings. See [Older snapshots](#older-snapshots) for exceptions.

Repeat `--command` for each change. Set `<name>` to `uplift_m_per_yr` or `rain_m_per_yr` and give a nonnegative rate in m/yr. Give the year on the world's clock, including time elapsed before the snapshot. The change takes effect at the nearest step boundary, rounding a halfway time forward. Past changes apply immediately. If the chosen boundary falls at or beyond the end of the run, the run fails without saving. Snapshots store the resulting rates but no commands.

Generate previews, run two successive segments, then inspect a patch and the final snapshot.

```sh
build/release/bin/lmcli generate configs/default.toml --out out/export
build/release/bin/lmcli run configs/default.toml --years 100000 --save out/a.lmsnap
build/release/bin/lmcli run configs/default.toml --from out/a.lmsnap --years 100000 --save out/b.lmsnap
build/release/bin/lmcli detail configs/default.toml --from out/b.lmsnap --level -3 --cells 200 200 264 264 --out out/detail
build/release/bin/lmcli info out/b.lmsnap
```

## Driving a world from Python

After a release build, set up the Python environment.

```sh
python3 -m venv tools/.venv
tools/.venv/bin/pip install -r tools/python/requirements.txt
```

Run the example from the project root.

```sh
tools/.venv/bin/python tools/python/drive_world.py
```

There are no Python bindings or ground editing controls. `tools/python/drive_world.py` starts `lmcli` and reads snapshots with `tools/python/lmio.py`. It runs three segments of five steps, doubling uplift for the second and halving rain for the third. It writes files in `out/drive/`. After each segment it summarises the snapshot fields and reports uplift and export from the rock ledger printed by `lmcli run`. It checks the final snapshot byte for byte against a single run with the same commands.

These equivalent commands use the defaults of `dt_yr = 1000`, 0.001 m/yr uplift and 1 m/yr rain.

```sh
build/release/bin/lmcli generate configs/default.toml --out out/drive/t0 --save
build/release/bin/lmcli run configs/default.toml --from out/drive/t0/world.lmsnap --years 5000 --save out/drive/t1.lmsnap
build/release/bin/lmcli run configs/default.toml --from out/drive/t1.lmsnap --years 5000 --save out/drive/t2.lmsnap --command 5000 uplift_m_per_yr 0.002
build/release/bin/lmcli run configs/default.toml --from out/drive/t2.lmsnap --years 5000 --save out/drive/t3.lmsnap --command 10000 rain_m_per_yr 0.5
```

Read the last world from the project root with the virtual environment's Python.

```python
import sys
sys.path.insert(0, "tools/python")
import lmio

world = lmio.read_snapshot("out/drive/t3.lmsnap")
ground = world.fields["bedrock"] + world.fields["sediment"]  # [j, i], south row first
rain = world.scalars["rain_m_per_yr"]
```

## Configuration

Copy the annotated [default TOML file](configs/default.toml) and edit it. Every key is required. Unknown keys are errors.

| Section | What to set |
|---|---|
| `[map]` | `width_m` and cell counts `nx` and `ny`, 2 to 16384 per side. Square cells have side `width_m / nx`. |
| `[terrain]` | `seed`, `base_wavelength_m`, `relief_m` and `octaves` of fractal gradient noise. `lacunarity` and `gain` control how wavelength and amplitude change between octaves. |
| `[boundary]` | `outlet` or `closed` for `west`, `east`, `south` and `north`. Leave at least one outlet. |
| `[climate]` | Uniform `rain_m_per_yr`. All rain runs off. |
| `[time]` | Years per step (`dt_yr`). |
| `[uplift]` | `rate_m_per_yr`, `fade_inland_m` and `fade_offshore_m` relative to the initial coast. |
| `[geology]` | `layer_thickness_m`, the hard rock multiplier on `k` (`hard_k_factor`), `dip_deg`, `dip_direction_deg`, `fold_amplitude_m` and `fold_wavelength_m`. Set the hard share `hard_fraction` to 0 for uniform rock. |
| `[erosion]` | Area exponent `m` and slope exponent `n` (0.5 to 4), material coefficients, river threshold and gravel scale. |
| `[hillslope]` | Soil creep diffusivity in `diffusivity_m2_per_yr`. |
| `[landslides]` | Limiting slopes `sediment_slope`, `soft_rock_slope` and `hard_rock_slope`. `sediment_slope = 0` disables slides. |
| `[delta]` | `topset_slope` for the gentle top, `foreset_slope` for the steeper front, `roughness` (0 for smooth), `kept_share` at river mouths and `lake_topset_slope` for lake fans. |
| `[valley_floors]` | Widening rates in soft and hard rock and the open-ground width in full river depths (`belt_depths`). |

### River settings that work together

In `[erosion]`, `k` and `g` control how easily bedrock erodes and how much rivers deposit on land (Yuan et al. 2019). Sediment has its own `k_sediment` and `g_sediment`. Its default erodibility is 2.5 times the soft rock value. Both deposition coefficients default to 1.

With erosion active and `channel_area_m2` positive, dry cells outside the outlets become river cells when their drainage area reaches that threshold. Only rivers cut there. Creep and landslides shape the remaining hillsides. Set the threshold to 0 to let all three processes act on the same dry cells. The slider under **Rivers** in the app only controls which rivers you see.

For rivers to deposit material from hillsides as well as material they erode themselves, use **a positive river threshold, at least one positive erodibility and at least one positive deposition coefficient**. These are also prerequisites for all three options below.

| Option | When it acts |
|---|---|
| Lake fans | `[delta] lake_topset_slope` of at least `1e-6` builds sloping fans from inlets. Smaller values, including 0, leave a level bed on filling. |
| Gravel | `[erosion] gravel_scale_m` of at least 0.01 m lets a downcutting river retain a thin sediment cover and erode rock beneath it. It requires positive `k_sediment`. Smaller scales count as 0. |
| [Valley floors](docs/models/valley-floors.md) | Set `soft_rate_per_yr` and `hard_rate_per_yr` both positive to widen floors, both zero to disable widening. Each river cell draining at least 1 km² tracks floor width as the river wears back its valley walls. Fast downcutting limits the width. When the stored width exceeds one cell, the river can lower neighbouring cells in the next step even if they drain less than `channel_area_m2`. Disabling floors preserves existing widths. |

**Upgrading a config.** To reproduce old worlds bit for bit, keep the old values (`git show 33a1ba7:configs/default.toml`). Copy missing sections from the default, including `[delta]`, `[geology]`, `[landslides]` and `[valley_floors]`. Check older `[erosion]` sections for `k_sediment`, `g_sediment`, `channel_area_m2` and `gravel_scale_m`, and older `[delta]` sections for `roughness`, `kept_share` and `lake_topset_slope`. Use `kept_share = 1` for the former behaviour of sending the entire load to the delta.

## Accuracy and limits

For heights and sediment, read the pinned card or the snapshot. For valley width, check whether you're measuring the ground or reading the stored width. A narrow floor can exist in the model before it changes a single neighbouring height. With **Detail between cells** on, 3D shows every stored floor, even those narrower than a cell. In 2D you see only cells. In the default world (seed 1, 500 000 years), about nine in ten floors along rivers draining at least 10 km² are narrower than one 100 m cell. Zooming in adds visual detail without increasing simulation resolution.

### Choosing a cell size and time step

Start with **100 m cells and 1000-year steps**. [S57](docs/studies/s57-values.md) retained [AF2’s](docs/studies/af2-values.md) creep, channel area and landslide settings. At 2 million years (2 Myr) on 51.2 km maps (seeds 1–3, 1000-year steps), river steepness fell within the measured range at 100 and 200 m. Hillsides matched at 100 m but exceeded the median slope limit by 18 to 25 % at 200 m. Real terrain has many more closed depressions.

- **Height.** Halving cell size from 200 to 50 m raised average height 1.2 to 3.7 % per halving. Rock export reached 0.99 to 1.02 times uplift.
- **Local slopes.** At 50 m even rivers draining 0.1–0.3 km² cut within 10 % of the steady rate.
- **Coarse grids.** At ≥224 m, one cell exceeds the default 50 000 m² channel threshold. All eligible dry cells become river cells, disabling creep and landslides. Raise `channel_area_m2` or set it to 0. Zero disables river deposition of hillside material, lake fans, gravel cover and valley widening, all on by default.
- **Time.** On seed 1 at 200 and 100 m, 500-year steps kept average heights within 0.4 %. At 5000 years heights changed −0.4 % and +1.3 % respectively, but at 100 m rivers draining 30–100 km² cut 1.26 times the steady rate.

[AF2](docs/models/stream-power.md#valid-range) found roughly 10 % height variation between seeds and near-steady terrain at 1 Myr, balancing uplift around 1.5 Myr. Its smallest rivers lagged at 50 m and large ones developed steep steps at 25 m. S57 didn’t repeat the 25 m or 250- and 2000-year trials.

### What controls erosion

The river law uses drainage area. Rain changes discharge without directly changing that law. With valley floors enabled, discharge also sets river width and depth, so rain can change which neighbouring cells rivers erode.

Bedrock and sediment remain separate. Creep removes sediment first. Rivers cut gravel and rock together by default, sediment first without gravel. A river can cut through several materials in one step at their individual erodibilities. Its deposition coefficient stays fixed for the step, interpolated from the initial cover between bare bedrock and 1 m of sediment, then held at the sediment value. The 1 m transition and the default 2.5:1 erodibility ratio have no source.

With deposition and no gravel rule, the solver estimates how far it cuts into successive materials once, ignoring deposition during that estimate. Large `g` with long steps can cause the solver to refuse a run. Before S53, hillside material bypassed river deposition, so `g` had less effect than intended. AF2 didn't test deposition with the revised load. The [later experiments](#rivers-on-plains-and-valley-floors) changed erodibilities too.

Rock consists of synthetic hard and soft layers without faults. Landslides use the rock exposed at the start of the step. They respond to slopes between neighbours, regardless of face height, with no rainfall or earthquake trigger. The default limits have no source and are much gentler than real rock faces because a 100 m cell hides individual cliffs.

Larger cells make the same limits less effective. Debris runout depends on the number of cells crossed, so the distance varies with grid size. Slides move little rock at 100 m and more on finer grids. Underwater slopes in lakes and seas have no limit. Creep still wears down cliffs. Its strength far exceeds field measurements because it also represents unresolved gullies and slides.

### Lakes, coasts and boundaries

**Lakes.** A lake retains river sediment, creep and landslide debris up to its remaining volume. Excess river load continues through the spill. Excess material delivered directly by creep or slides leaves the system. Creep from shore into a lake fills it, but creep from lake cells onto shore doesn't subtract from the lake. Two spills at exactly the same height can divide a lake into two groups, each filling within its own cells and volume.

Submerged lake cells never erode. With level filling and an unchanged spill, the bed becomes dry and eligible for erosion on the step after it fills. Changes to the spill during the step can delay that transition. Fans can also leave a rounding error's worth of water for another step. Small pits can appear and disappear on the flat bed, diverting the downstream river from step to step. Deltas don't fix this. The views hide lake depths below 0.5 m. Maps with lakes give different heights from milestone 3.

**Deltas.** The model places sediment geometrically, with no waves, currents or compaction. The default front slope has no source. By default half the incoming material bypasses each mouth and leaves the map, as fine mud can on real coasts. Real coasts retain a quarter to four fifths. Material reaching an outlet edge, landing there during delta formation or left over when a delta runs out of sea also leaves.

The [sea still fills](docs/studies/af3-coast.md), though more slowly. On the default map it covers 20.1 % after 100 000 years, 3.1 % after 500 000 and 0.2 % (edges only) after 600 000. Real coasts can subside. No ground here undergoes tectonic subsidence.

**Uplift.** The initial coastline fixes the uplift map for the entire run. By default uplift fades from full strength 2000 m inland to zero 5000 m offshore. Shallow seabed can rise even without incoming sediment, slowly extending the coast beyond the original line.

**Edges.** Dry outlet cells never rise. A steep wall can develop beside them, and land within a few kilometres of an edge remains somewhat lower and steeper than it would be inland. The 3D view hides the outermost 1 km on each side, capped at 1/32 of the shorter side. The 2D map and files include the full grid.

### Rivers on plains and valley floors

**[Today’s defaults](docs/studies/s57-values.md)** pass all four checks, defined for 100 m cells and 1000-year steps. On 102.4 km maps (seeds 1/2/3), 48.8/57.6/46.7 % of river cells draining 100–300 km² have stored valley floors ≥100 m wide (target 30–60 %). Straight reaches include 3.2/4.0/3.7 % of lowland river cells (water <0.5 m) and 3.1 % across qualifying dried lakes (limit 5 % each), averaged every 50 kyr from 200 to 500 kyr. Of river cells draining ≥10 km², 21.4/25.3/19.1 % have the slope, room and gravel to braid.

[Seed 1, one change](docs/studies/s57-values.md#other-cells-and-steps). Shares on straight reaches (low ground/dried lakes) average 18/21 % with 200 m cells and 5.5/9.1 % with 500-year steps. With 5000-year steps, 28 % of floors span ≥100 m and just under 15 % could braid. At 50 m all pass (55.2/0.8/0.3/18.4 %).

On plains built by deltas, [rivers run side by side](docs/studies/s39-plains.md) much more than on measured plains. Uneven deposits make rivers wind. In the [roughness experiments](docs/studies/s41-experiments.md), `[delta] roughness` broke up most long straight lines. Some remain and the rivers still fail to merge.

The following studies added one rule at a time. Each used 1024² cells of 100 m (102.4 km across), seeds 1, 2 and 3, and 1000-year steps to 500 000 years. Other grids and step lengths below use seed 1. The straightness measure counts river cells draining at least 10 km² on straight runs of 1 km or more.

**[River deposition](docs/studies/s53-load.md).** Rivers can keep building the plains they cross. Without gravel, steady river slopes increase by a factor of `(1 + g)^(1/n)` where the hillsides deliver all their uplift to the rivers. At `g = 1`, `g_sediment = 1` and `n = 1`, the study preserved steepness by doubling `k` and `k_sediment` to `2.5e-5` and `5e-5`.

| River cells on dead straight reaches of low ground that was never a lake, excluding level ground | Seed 1 | Seed 2 | Seed 3 |
|---|---|---|---|
| Pre-S57 default | 3.5 % | 8.0 % | 6.1 % |
| With deposition and doubled erodibilities | 3.6 % | 2.8 % | 3.2 % |

Two worlds improved. The benefit was larger at 50 m and disappeared at 200 m. On level beds of filled lakes the rivers built straight dams one cell wide, mostly under half a metre high, with shallow water between them.

**[Fans at lake inlets](docs/studies/s54-lakes.md).** Adding `lake_topset_slope = 0.001` eliminated straight dams of 1 km or more in these runs. On dried lake beds the share of river cells on straight reaches averaged 0.7 to 1.9 % over time across the three seeds, down from 6.1 to 16.0 % with level filling. At 200 m it was still 18 %. Shallow pools persist between fans. Rivers still cross wide, partly filled lakes in straight lines.

**[Gravel](docs/studies/s55-gravel.md).** The next study added `gravel_scale_m = 1` m and set `k = 1.875e-5` and `k_sediment = 3.75e-5`. Rivers draining at least 10 km² and steep enough to braid had median gravel thicknesses of 0.35 to 0.42 m, about 0.5 m over soft rock and 0.25 to 0.29 m over hard rock. Published model tests supplied the scale. No field measurement was found. One thickness represents the entire cell however narrow the river. Straight reaches became more common on low ground.

**[Valley floors](docs/studies/s56-floors.md).** The S56 study added `soft_rate_per_yr = 3.4e-10`, `hard_rate_per_yr = 1.2e-10` and `belt_depths = 321`. Among river cells in valleys draining 100 to 300 km², 45 to 58 % had a stored floor width of at least 100 m, close to the share on real land. Assigning narrower floors to hard rock is an assumption. Widths vary too little along rivers. Steps of 5000 years narrowed floors by about a quarter. The ground generally shows a floor only beyond about two cells in width. Use the probe for narrower floors.

### Reading the 3D surface

**Distance.** With 100 m cells and a 1200-pixel-high view, the renderer shows every cell within about 50 km. Farther out it samples every second cell, then every fourth and so on to keep the spacing around 2 to 4 pixels. It takes individual heights without averaging, so small islands and peaks can disappear.

**Between cells.** The renderer fits a smooth surface near the cell heights. It follows simulated flow and adds noise whose roughness has no source. As drainage area increases through roughly 0.05 to 0.5 km², valleys increasingly follow straight links between cell centres. That leaves small valleys with just eight directions. Elsewhere the surface rounds off over about a cell.

A cell's mean drawn height needn't equal its simulated height. In today’s default world (seed 1, 500 000 years), at detail level −3 (points 12.5 m apart), the root-mean-square difference for dry cells without shoreline adjustments was 4.9 m. Extremes ranged from 48 m too low to 51 m too high. Ridges and deep valleys showed the largest differences. Valley floors cutting into steep slopes gave the lowest values. Beside land, water hides an artificially shallow bed that keeps flat land beside deep water looking flat. In the shoreline study, land still appeared up to about 3 m above surrounding dry cells (level −3, six seeds with an earlier default at 25 000, 50 000 and 100 000 years). In today’s default world (seed 1, 500 000 years), that rise was under 0.5 m.

**Shores.** Lakes and sea have level surfaces. Their shores follow the finer ground, with water extending at most half a cell beyond wet cells and land at most half a cell beyond dry cells. To enforce this the renderer raises or lowers terrain to water level. In that same world at level −3, the renderer adjusted 8 % of dry shoreline cells by at most 3 cm averaged over a cell.

Flat river mouths can show ragged coasts, small square-cornered islands and even a dry strip across the mouth. Where the renderer holds terrain at water level, noise shapes the shoreline. Lakes can look slightly smaller than their cells there and distant shores angular. On steep banks the water can stop short by less than one interval between drawn points.

### River widths and channels

Estimated width in metres is `7.2 × √Q` for mean discharge `Q` in m³/s. [Real widths](docs/research/s46e-river-width.md) scatter by about a factor of 2 around this law. Below about 1 m³/s, which includes most rivers here, the estimate is an extrapolation.

- With **true**, a pixel is tinted in proportion to the fraction that a narrow stream covers. Most streams fade out at a distance.
- With **wider from afar** (`scenic` in screenshot names), rivers have the same width close up and up to 10 times as much at a distance. Thin rivers get a symbolic line of 1.5 to 3 pixels until the view exceeds 1.2 cells per pixel. Farther out even that line shrinks and can break up.
- Both cap width at 3.6 cells (360 m for 100 m cells, reached with **wider from afar** at full enlargement from 25 m³/s). Width changes in steps between cells. The renderer paints water directly onto the terrain. The line has no water surface or depth of its own. A broad line can cover valley sides at their foot and obscure smaller rivers.

With detail on, nearby rivers draining at least 1 km² get channels along smoothed lines on dry ground. Discharge determines width and depth. The flat valley floor beside each channel matches the simulated bed height and stored floor width. Valley sides rise within 0.3 to 1 cell of its edge, farther out beside wide floors. Pale gravel patches appear where sediment occurs, fullest at 0.3 m or more.

The simulation supplies the river’s course between cells, bed height, floor width and sediment amount. The renderer invents the curves, channel cross section, floor edges, valley slopes and gravel pattern. Along the river it shifts the floor gradually from side to side, so the river seldom runs down its middle.

Floors are drawn up to 10 cells wide (4.3 at most in the default world) and look a few metres too wide, more where another floor lies beside them. Floors cut bluffs into steep slopes, up to 66 m high in the default world. Each river has one channel, without braids. The bed can rise at the low sill where a channel meets a lake or the sea. At a distance or with detail off, gravel tint without patches replaces channels and floors, in proportion to each cell’s stored floor width (full from one cell). Beside floors about a cell wide or wider the tint can shift by a cell as you zoom, since close up the floor lies to one side of its river.

![A river winds from side to side on a pale gravel floor about 125 m wide in a green valley.](docs/images/valley-floor.jpg)

*The default world (seed 1, 500 000 years) appears from 1.2 km away at true height (1×) with true river widths.*

### Older snapshots

- The world retains its original rock layers. Snapshots predating layers have uniform rock. The app restores saved erosion and creep settings from a usable stored config.
- Without a saved uplift map, all cells outside base level rise at the full rate. Sea and dry outlet cells stay fixed under uplift. If both rates are missing, the app takes the uplift and rain that the world open before it began with, and `lmcli` uses the config. A snapshot missing just one rate is rejected. Missing detail seeds default to 0.
- Before the sea began exporting a share, river mouths near the edge could develop towers kilometres high or rows of sand mounds. New steps avoid creating these, but creep and slides need time to lower existing mounds.

### Memory and disk

App memory and playback figures below use the pre-S57 default and haven’t been remeasured.

| Grid | Measured use and estimates |
|---|---|
| 4096² | About 6.5 GiB peak playing in 3D (a picture every 3 to 4 s), formerly about 3.2 GiB for `lmcli run`. An `lmcli generate` snapshot made with `--save` occupies 537 MB. |
| 16384² | Generation worked in 4 minutes at 18 GiB peak, with an 8.6 GB snapshot. Estimates for loading and stepping reach about 45 GiB, or about 78 GiB in the app. A machine with 31 GB can't step this map in memory. |

Allow for these costs when comparing settings. The app keeps several copies of a world.

- Uplift and rock layers each add 8 bytes per cell to every world copy and snapshot. Their colours each take 4 bytes per cell on the GPU. Each playback picture uploads the uplift map again and recalculates surface hardness.
- Landslides need another 8 bytes per cell during a step. At 4096², `lmcli` took about 10 % longer and peaked about 0.7 GiB higher with slides. Their effect on app memory hasn't been measured.
- Deposition needs another 8 bytes per cell during erosion. Starting from a 200 000-year-old 4096² world, the [S53 run](docs/studies/s53-load.md) with both deposition coefficients set to 1 took about 11 % longer per step and `lmcli` peaked at 3.4 GiB instead of 3.2 GiB.
- At 4096² the [S55 gravel comparison](docs/studies/s55-gravel.md) added about 15 % per step and the [S56 floor comparison](docs/studies/s56-floors.md) about 12 %, measured separately on mains with the processor at half its clock speed. The gravel timing started from a world aged 200 000 years and the floor timing from one aged 48 000 years with floors already present. Floors add 16 bytes per cell to the world and snapshots after stepping (268 MB at 4096²). `generate` snapshots omit both floor fields. `lmcli run` then peaked near 3.6 GiB.
- In [S57](docs/studies/s57-values.md#time-and-memory), the median time per step rose from 6.45 s to 10.27 s (about 59 % longer) and peak memory from 3.25 to 3.59 GiB. We alternated the old and new defaults three times each on mains at half CPU clock speed. Each run took two steps from S56’s evolved world of 4096² cells of 100 m.

On Linux both programs request transparent huge pages for large arrays. At 4096² this speeds up a step when `/sys/kernel/mm/transparent_hugepage/enabled` is set to `madvise` or `always`. With `never` they still run, more slowly.

### Drawing and playback speed

**Moving the camera.** Detail takes 147 MB of graphics memory. After a jump the ground appears coarse first and the last tiles arrive after one to two seconds in low views close to the ground, sooner from above. Close to the ground, frames that build detail take about 20 ms. Turning up to 1 degree per frame keeps full detail. Faster turns and zooms temporarily reduce detail on newly visible ground and some adjacent patches. At 2 degrees per frame this affects about a fifth of patches by one or two levels on average.

**Playing close to the ground.** The app rebuilds detail for every new simulation picture. This slows the run, reduces picture frequency and stalls the window longer per picture. If you move during that work, new areas initially look coarser. At a distance detail had no measurable cost. For maximum speed switch it off.

| Intel Iris Xe laptop on mains, low camera | Detail on | Cells only |
|---|---|---|
| 512² steps per second | 7 | 12 |
| 512² pictures per second | 1.2 | 12 |
| 512² window stall per picture | 0.15 s | 0.02 s |
| 4096² interval between pictures | 5.5 s | 4.8 s |

At 4096² the step and water calculations dominate. For drawing alone with rivers wider from afar on Intel Iris Xe at 4096² (1920 × 1200 pixels, on mains), two to five of eight measured cameras missed 60 frames per second (17 to 21 ms).

For the process definitions read the model cards on [terrain noise](docs/models/terrain-noise.md), [flow routing](docs/models/flow-routing.md), [landscape evolution](docs/models/stream-power.md), [sediment](docs/models/sediment.md) and [valley floors](docs/models/valley-floors.md).

## Development

Set up the [Python environment](#driving-a-world-from-python) first. The debug preset enables AddressSanitizer and UBSan and treats warnings as errors. Use `tsan` for ThreadSanitizer. CTest runs C++ tests and Python checks.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

### Check the app

**The smoke check deletes and recreates `out/smoke/` before writing its files.** Run `build/release/bin/landmotun --smoke` after changing input, the panel or the worker thread. It needs a real window and GPU, so it runs separately from CTest. Keep the pointer outside the window. Interference causes a reported failure. The app prints one line per check and exits with status 1 naming any failing check.

The script generates a small world, plays, pauses, steps, saves, reloads, compares worlds bit for bit and exports. It completes paths with `Tab` and a list click and simulates a file selection without opening the dialog. It sends `Ctrl+S`, `V`, `F1`, `F3`, `F12`, `Home`, `Space`, `.`, `+`, `-`, `H`, `Esc`, wheel events and both left and right drags through SDL's event queue. It clicks the land, clicks the bar’s buttons and lists, clicks and types in the panels on the right, opens the New map page, types and clicks there to make a map, and opens **Worlds**, saves, opens a world and answers the question there. It checks behaviour and agreement with view functions, leaving visual judgement to you.

On KDE Plasma 6 with `gdbus`, `tools/python/run_beside.py` opens the app on the terminal's workspace even when you're viewing another workspace. The app stays below all other windows until closed. The previously focused window always regains keyboard focus. To watch the check, start the app without the wrapper.

```sh
python3 tools/python/run_beside.py build/release/bin/landmotun --smoke
```

The wrapper accepts any program and options. On other desktops it warns and runs the command normally.

### Measure performance

Use `build/release/bin/landmotun --frame-times` for eight fixed 3D cameras at 1920 × 1200 regardless of window size, in both river looks, with and without detail. Drawing alone takes less than a full app frame. On Intel Iris Xe the slowest camera took about 15 ms at 1024² and 21 ms at 4096². Cells alone took 2 to 14 ms.

The report counts patches and required detail tiles, times tile arrival and measures how much terrain loses detail while turning or zooming at budgets of 16, 32 and 48 tiles per frame. Finally it plays from two cameras with detail on and off, up to 12 pictures or a minute each, reporting steps and pictures per second and window stalls per picture.

To compare `lmcli` builds, keep the older executable at the path below. Both builds must accept the current config keys.

```sh
tools/.venv/bin/python tools/python/speed_compare.py bits --old out/speed2/main/lmcli --new build/release/bin/lmcli
```

- `bits` compares 17 cases for matching snapshots, reports, errors and exit codes, ignoring writer version metadata, stage timings and `wrote` lines.
- `worlds` with `--old` prepares two evolved starting worlds once (about 25 minutes).
- `times` with `--old` and `--new` alternates builds and reports median stage times, peak memory and minor page faults. Two cases use those evolved worlds.

### Inspect a snapshot and repeat studies

Plot the bedrock from the quick start snapshot.

```sh
tools/.venv/bin/python tools/python/inspect_snapshot.py out/worlds/seed-1-500kyr.lmsnap --plot out/bedrock.png
```

These release-build commands run the [sediment, real-land and river comparisons](docs/studies/s43-study.md) starting from today’s defaults, with `study_sediment.py` testing `g` and `g_sediment` together at 0 and 1. At 0, today’s `k` and `k_sediment` apply without gravel cover, lake fans or valley floors, matching neither the current nor the previous default. Historical results reflect the settings and code at the time. The first command runs many long simulations. The last two download elevation tiles under `out/`.

```sh
tools/.venv/bin/python tools/python/study_sediment.py --out out/s43/sediment   # many long runs
tools/.venv/bin/python -I tools/python/compare_real_land.py --ours out/s43/sediment --out out/s43
tools/.venv/bin/python -I tools/python/study_plains.py --out out/s43/plains
```

- [Rivers on plains](docs/studies/s39-plains.md) uses `tools/.venv/bin/python -I tools/python/study_plains.py` (USGS elevation tiles, about 12 GB under `out/`).
- [S57 study commands](docs/studies/s57-values.md#how-to-run-it) repeat the updated [valley check](docs/studies/s52-valleys.md) with `study_valleys.py --spread` (45 GB, omit `--spread` for three worlds only, add `--real` for elevation tiles). The old baseline used 13 GB plus 27 GB for other grids and steps. Repeat calibration with `study_values.py --stage s57 --config configs/default.toml` (5.3 GB, pass `--dem out/s43/dem` to reuse tiles). `--config` defaults to `out/af2/base.toml`.

For [hillslopes](docs/studies/s42-hillslopes.md) (about 8 GB) and [default calibration](docs/studies/af2-values.md) (about 30 GB), prepare `out/af2/base.toml` from the pre-AF2 default with `git show 94551e7:configs/default.toml`. Add `kept_share = 1.0` and `lake_topset_slope = 0.0` under `[delta]`, `gravel_scale_m = 0.0` under `[erosion]` and the `[valley_floors]` section from `configs/check-64.toml`. Reuse the comparison tiles above.

```sh
tools/.venv/bin/python -I tools/python/study_hillslopes.py --config out/af2/base.toml --dem out/s43/dem
tools/.venv/bin/python -I tools/python/study_values.py --stage a --dem out/s43/dem
```

Follow the calibration study for subsequent stages. The candidate plot also reads earlier snapshots under `out/accuracy` and `out/af1`.

### Source guide

| Path | Contents |
|---|---|
| `src/core`, `src/sim`, `src/io` | Engine libraries independent of graphics and windowing |
| `src/detail`, `src/session` | Finer terrain and the app's map and simulation thread, also graphics-independent |
| `src/render` | OpenGL views |
| `apps/` | Interactive `landmotun` and headless `lmcli` |
| `tests/`, `tools/python/` | Tests, independent checks and analysis |
| `docs/models/` | Process model cards |
| [Engine API](docs/engine-api.md) | Library use and stability |

## Roadmap

**In progress — M4e, rivers that build plains and valley floors.** Seven of eight steps are complete. S52 established the measures, S53 put hillside material into river loads, S54 added lake fans, S55 added gravel and S56 added valley floors. S57 enabled them and retuned the defaults. S58 shows floors and gravel in 3D. Only S59, the review of M4e, remains.

**Completed work**

- M4 (materials and sediment) added river deposition, lake filling, mapped uplift, deltas, hardness and slope collapse. It compared results with real terrain and corrected time-step sensitivity. Later settings brought some [sensitivity](#choosing-a-cell-size-and-time-step) back.
- E1 (engine check) reviewed the [library interface](docs/engine-api.md) and demonstrated driving a world from Python without the app.
- M4b (rivers and hillslopes) brought hillside slopes closer to real ones. Rivers on plains still fail to combine into a few large rivers.

**Paused — M4d, close-up terrain.** The first work added finer ground, shores and discharge-based river widths. A [simulation accuracy review](docs/studies/accuracy-review.md) led to separate river and hillside cells, recalibration and sediment export at sea. Large-map steps now take about half the previous time with identical results. Rendering fixes removed false mounds on flat delta fronts and straight lake edges. The finer ground now follows valleys and includes river channels.

The large time steps need to produce suitable terrain before more detail is built on it. Braided gravel beds were deferred because steep rivers ran on bare rock in narrow valleys and the plains were too flat. Gullies, surface materials, rocks, trees and plants also await further work.

**After M4e**, the planned order is subsidence and changing sea level, then more rock types, faults and granite bodies, then climate, snow and glaciers. Large meandering rivers (M4c) depend on rivers merging. Later plans include editing brushes and flowing water in a local window.

[Current state](STATUS.md) · [Implementation steps](IMPLEMENTATION.md) · [Decisions](PLAN.md) · [Third-party code](THIRD_PARTY.md)
