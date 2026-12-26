# The UI refactor: draft of the whole

Planned by: Claude Opus 5.6, 2026-12-25
Approved by user: 2026-12-25

The refactor is eight steps, UI 1 to UI 8. This draft says what the user decided, what each step delivers and which rules hold for all of them. Each step gets a plan of its own (`ui1-plan.md` is the first), approved by the user before it is built. Once this draft is approved, the entry "UI refactor" in `IMPLEMENTATION.md` points here, and `PLAN.md` gets a line in its decision log.

## What the user decided

Decided one by one on 2026-12-25, each with a mockup. The pictures in `docs/plans/ui/` are those mockups: they show the arrangement, not exact colours or sizes.

| # | Feature | Decision | Picture |
|---|---|---|---|
| 1 | Play, pause, step, clock | A bar at the bottom. Space plays and pauses, the full stop key takes one step. One clock, in the bar; "finishing step..." after Pause | `screen.jpg` |
| 2 | Speed and step size | The bar shows how many years pass a second, with minus and plus (also the keys - and +) and a list behind it: 1,000, 2,000, 5,000 and 10,000 yr a second and "as fast as it can". The pace reached is shown when the computer can't keep up. The step size has its own menu: 500, 1,000, 2,000, 5,000 yr, Other...; yellow when it is not 1,000 | `steps.jpg` |
| 3 | Uplift and rain | One button in the bar that shows both values and opens a small panel: a slider, a number and an explanation for each. No Apply button. A change counts from the next step, also while playing, and is yellow until then. The bar changes the world on screen, the New map page the starting values | `uplift.jpg` |
| 4 | 2D/3D, camera | A small group at the right edge: compass (a click turns north up), 2D/3D, whole map. Keys V, Home, N. Switching keeps the place and the zoom | `screen.jpg` |
| 5 | Overlays, legends | One button at the top left with a list, and the legend beside it as a colour bar with values. The ground's colour is one choice (Natural, Sediment, Rock hardness, Uplift, Drainage area); rivers, with their threshold, and sea and lakes are switches on top. All of it works in 2D and 3D (user, 2026-12-25; before, the last four were for 2D only) | `colours.jpg` |
| 6 | 3D look | The notice in the lower right corner, which says what is not to scale, becomes a button: heights and "true scale", river width true or wider from afar, detail between cells. 3D only | `look.jpg` |
| 7 | Probe | A click pins a small card to a spot, in 2D and 3D. It follows a run and closes with Esc or its x. "Copy exact values". The 3D wheel zooms to the mouse | `probe.jpg` |
| 8 | New map | A page of its own: main choices beside a live preview, the four edges clicked at the preview, 13 more settings behind a button. Back or Esc keeps the old world; the page says when that one is not saved | `newmap.jpg` |
| 9 | Process settings | A panel beside the land, opened by "Processes" at the top right: one main slider for each of five processes, the other 15 values behind "more". Changes count from the next step, also while playing. Changed values are yellow with "reset" | `screen.jpg` |
| 10 | Files, pictures | A page with pictures of your worlds, opened by the button at the top right that shows the world's name and "not saved". It asks before an unsaved world is replaced. Saving never overwrites. Ctrl+S | `worlds.jpg` |
| 11 | Help | One window beside the land with a search: keys and mouse first, then every setting by topic, its plain name first and the config key below. F1 or "Help". Every button and setting name explains itself at the mouse, with its key; the "(?)" marks go | `help.jpg` |
| 12 | Messages, numbers | A message above the bar: good news goes after about 4 s, a problem stays until closed, in plainer words with advice. F3 shows the technical numbers at the left, below the legend | `uplift.jpg`, `probe.jpg` |
| 13 | Arrangement | The picture fills the window and every group has a fixed place over it. One panel at a time (Processes, Help, uplift and rain). H hides all controls but the corner notice. Esc closes one thing at a time: list, message, card, panel. In a narrow window the legend goes under its button and the bar takes two rows | `screen.jpg`, `half.jpg` |

## The steps

Sizes are changed lines of program code without tests, estimated from the mockups and today's files. The app works after each step. The old panel ("Map") shrinks with each and is gone after UI 7.

| Step | Delivers | Features | Lines | What the old panel still holds afterwards |
|---|---|---|---|---|
| **UI 1** | The bar, the messages and the look of all later groups | 1, 2, 12 (messages), 13 (places, H, Esc) | 550 | view, uplift and rain, probe, settings, files |
| **UI 2** | Changing a running world: uplift and rain, Processes | 3, 9, 13 (one panel at a time) | 500 | view, probe, new-map settings, files |
| **UI 3** | The view group and the corner button | 4, 6 | 400 | overlays, numbers, probe, new-map settings, files |
| **UI 4a** | The ground's colours in 2D and 3D (added 2026-12-25) | 5 | 350 | overlays, numbers, probe, new-map settings, files |
| **UI 4b** | The colour button and the legends | 5 | 300 | numbers, probe, new-map settings, files |
| **UI 5** | The pinned probe, zooming to the mouse, the numbers | 7, 12 (F3) | 500 | new-map settings, files |
| **UI 6** | The New map page | 8 | 450 | files |
| **UI 7** | The page of worlds; the old panel goes | 10 | 450 | gone |
| **UI 8** | The help window, all texts, the clean-up | 11 | 350 | |

**Time.** S56, S57 and S58 are the measure: about 50 minutes of building and 1 to 1 1/4 hours of checks for a step. That makes about 2 hours for each step and 16 to 17 hours for all eight, the user's looks and reviews not counted.

### UI 1: the bar and the messages
In full in `ui1-plan.md`.

### UI 2: changing a running world
- The bar's button "uplift 1 mm/yr, rain 1 m/yr" and its panel. It reads `world.forcing` and sends `SimThread::set_forcing_now` when a slider is let go or a number is entered, not while dragging, since each call queues a command. "Apply uplift" and "Apply rain" go, with their help entries. The old rows `rate_m_per_yr` and `rain_m_per_yr` stay as starting values of a new map until UI 6.
- The panel "Processes". Main sliders: `erosion.k`, `valley_floors.soft_rate_per_yr`, `hillslope.diffusivity_m2_per_yr`, `landslides.sediment_slope`, `delta.kept_share`. While playing, a change calls `SimThread::play` again with the new settings, which count from the next step. Only what `check_config` allows is sent.
- "Changed" means different from `configs/default.toml`, read once at the start, not from the values a file was loaded with.
- The button "Processes" and the group at the top right start here, with the rule of one open panel.
- Watch out for: sliders over several powers of ten with 0 at the left end; valley floors are off only with both rates at 0 (one alone is refused); the two advice texts of UI 1 get the settings' new names.
- Tests: a process value and a forcing changed while playing give the world that `lm::run` gives with the same changes at the same steps, bit for bit.

### UI 3: the view group and the corner button
- Compass, 2D/3D and "whole map" at the right edge; N turns north up without moving.
- Switching keeps place and zoom: distance = metres per pixel x height in pixels / (2 tan(fovy / 2)). Two new functions in `core/view3d.hpp`, one for each direction, with unit tests: 100 m a pixel in a window 800 pixels high and 45 degrees gives 96,569 m, and there and back changes nothing within the camera's limits.
- `scale_notice` becomes the button with its panel. Its text stays in every state, "true to scale" included. `Look`'s names in code and in screenshots' file names stay.
- Watch out for: the convention on the 3D target's height (set only when the camera is fitted or panned, on a new map and at the detail switch). A switch from 2D counts as a pan.

### UI 4: colours and legends
Two steps since 2026-12-25, when the user asked for the colours in 3D as well.
- **UI 4a, the colours in 2D and 3D.** `lm::Overlay` becomes two things: the ground's colour and a switch for rivers. Rivers and water are drawn over every ground colour, rivers in white, dark blue or blue by the ground under them. `shaders/terrain.frag` colours the hills by the same scales, smoothly between the cells. New rules that exist twice, held by `tests/test_shader_copies.cpp` and `--check-shading`. The natural 3D view must look the same as before, bit for bit.
- **UI 4b, the button and the legends.** Legends are colour bars with values. "GPU could not hold it" becomes a grey row with its reason. The overlay pictures in `docs/images/` are retaken.

### UI 5: the probe, zooming to the mouse, the numbers
- 3D needs the spot under the mouse: a ray from the eye marched over the drawn heights of the cells, on the CPU, in `core/view3d.hpp`. Tests: a tilted plane, whose hit is known by hand; hills compared with a search over all cells; the sky gives nothing; the cut at the map's edge is respected.
- A click is a press and release within 4 pixels, so that dragging still turns and moves. The card shows the cells' double fields, never the textures or the made-up detail.
- The wheel in 3D keeps the spot under the mouse where it is. It moves the target, so it counts as a pan for the target's height.
- F3 shows frame rate, view, run times, world and the last three messages. The old sections "view" and "probe" go.

### UI 6: the New map page
- The page takes the place of the land while open. Its preview calls `generate_bedrock` with at most 200 cells a side, only when a value has changed (measured: 0.02 s at 128 x 128 cells, 0.30 s at 512 x 512). It shows the land before any erosion, and says so.
- New in the app: whether the world on screen is saved. It is not from the first step after a save, after Generate, and after a change of the forcing that a step has used.
- "Create" is off while `check_config` refuses a value, with its message beside it.

### UI 7: the page of worlds
- Lists `out/worlds/`, newest first, and worlds opened from elsewhere in this session. The app's Save writes a small PNG beside the world. A world without one shows a grey tile with its name.
- Suggested name from seed and age (`seed-1-400kyr`), changeable, never an existing file (`lm::unused_path` does this for screenshots). Exports get a folder for each name, for the same reason.
- "Save first", "Don't save" or "Cancel" before Open and New map replace an unsaved world.
- The path field with Tab completion and "Browse..." move here, and with them their `--smoke` checks. The old panel goes, with `controls_panel`.

### UI 8: help and clean-up
- `SettingHelp` gets a plain name for each entry. The window lists keys and mouse first. The "(?)" marks go everywhere.
- All interface texts are read once as a whole. README's section "Using the app" is rewritten and all its pictures of the app are retaken.
- `/simplify` over the app, then the list of long functions and files.

## Rules for all steps

- **No change to the simulation.** No config key, no snapshot version, no pinned result changes. `lmcli` is not touched.
- **Places are measured, not fixed numbers.** A group's place follows from the size its neighbour had in the last frame, in font sizes and not pixels. The trial (`ui1-plan.md`) had one overlap, exactly where a constant was used.
- **Every control gets its `--smoke` check in the step that adds it**, reached with the mouse or a key, and shown to fail once.
- **Keys** come from one place, `handle_keys` in `view_input.cpp`. W, A, S and D stay free for flying (S49c).
- **Interface texts** go through the skill `write-docs`. Until then the builder uses the plain texts of the plans.
- **Each step retakes `docs/images/app-3d.jpg`** and brings README's controls and `landmotun --help` up to date.

## Order with the other work

UI 1 starts from `main` once S58 is merged. S59 and the ground that sinks don't wait for the refactor, nor it for them: they touch the simulation and the studies. M5 comes after UI 8, since its brushes need the places and its play, pause and speed are UI 1.

## Room for later

Nothing is built for these now; the arrangement only leaves them a place. Brushes (M5) and water by hand (M8) at the left edge. "Fly" (S49c) as a third view in the group at the right. Sinking ground, sea level and climate (M6) under Processes. Seasons (M7) and live time (M8) as more lines in the list of paces.

## What came out differently

Written at the end of UI 8, 2026-12-26. The 13 decisions are built as they stand above; the details are in the Execute notes of each step's plan.

- **UI 4 became two steps** when the user asked for the colours in 3D.
- **Changes of uplift and rain** play on without a restart; process values and the step size start the run again with the config it was started with and the one change in it, so that no other setting gets into the run's record.
- **The natural 3D view is the same bit for bit**, but hard rock's edge needed a second round of UI 4a's plan.
- **The New map page's preview** is the map's formula at some of its cells, not a small map: wide cells would lose the narrow hills. A map can pass every check of its settings and still not be possible, which the page now says.
- **The page of worlds** asks in one place for tiles, paths, Browse and Create. Closing the app with a world that is not saved doesn't ask; nobody had decided that it should.
- **The last "(?)" marks** went with UI 6. `lmcli` was not touched, so its messages still name config keys, while the app shows the settings' names.
- **Size and time.** 350 to 550 lines a step were estimated, without tests. It was up to 2,300, about a third of it the scripted window checks. The time was right: about 2 to 3 hours a step, the waits for other work on the same computer not counted.

## Follow-ups that are no part of this

For `STATUS.md`, Open questions, when UI 1's records are written:
- `docs/conventions.md`, group Stepping, says that the process values "are not saved in snapshots". The world's state does not hold them, but the snapshot's `config_text` does, and Load puts them back.
- `docs/models/stream-power.md` says that rain has no effect until M6. Since S56 it sets the river sizes that the valley floors use.
