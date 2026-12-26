# UI 7 plan: the page of worlds

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 55 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 24 points by a fresh reader, all changed the plan

## Goal

A button at the top right shows the world's name and whether it is saved. It opens a page with a picture of every saved world, a name field with "Save", and the ways to open another one. Before an unsaved world is replaced the app asks. The old panel goes. Seventh step of `docs/plans/ui-refactor-draft.md` (feature 10). Picture: `docs/plans/ui/worlds.jpg`.

It starts from UI 6's branch and uses UI 1's to UI 6's names (`Places`, `begin_place`, `mark`, `explain`, `top_buttons`, `open_panel`, `open_new_map`, `world_saved`, `world_would_be_lost`, `saved_at_steps`, `Pictures`).

A new window or panel needs its line in `order_windows` (`places.cpp`) or `forms` (`panels.cpp`); `docs/conventions.md` (The app and the simulation thread) has these rules.

## Conventions touched

- **The snapshot format (version 2)** does not change. A new function reads the first 56 bytes of a file, whose places the format fixes; it checks no CRC and says so. `check_header_values` also asks for the random state and is not used for it.
- **Frozen definitions, config keys, second definitions, rules that exist twice:** none changes. The pictures use `ramp_colour` and `hillshade` as they are.
- **What a world on screen is worth** (UI 6): `world_would_be_lost` also counts a first step whose picture is not there yet, so the question can come at 0 yr; its text then says "a step of seed 1 is not saved" in place of "0 yr".
- **Files the app writes:** worlds go to `out/worlds/`, no longer over `out/world.lmsnap`; exports to a folder for each world. Conventions and README name the old places.
- **Help and `--smoke`:** an entry and a check for each new control.

## Approach

**What is on the page.** The worlds in `out/worlds/`, newest first, then those opened from elsewhere in this session. A tile has the picture, the name, and "512 x 512 cells, 400,000 yr, 25 MB". The list is read when the page opens and after a save, not in every frame.

**The picture** is a PNG beside the world, `seed-1-400kyr.png` beside `seed-1-400kyr.lmsnap`, at most 256 pixels wide: the land's colours with shading, the sea and lakes, and the larger rivers. It is made on the CPU from the map on screen, so it does not depend on the view. Worlds without one, such as those of `lmcli`, show a grey tile: reading a whole world for a picture takes too long (537 MB at 4096²).

**Saving never overwrites.** The name field starts with a name from seed and age; if it is taken, "-2" is added (`unused_path`). Ctrl+S saves at once under the name in the field, without the page; a name that cannot be used is a message.

**The world's name** (`ControlsState::world_name`) is the file's, set when a loaded map is shown or a save has succeeded, and nothing after "Create". So a load that fails keeps the old one. `NewMap` (`session/sim_thread.hpp`) gets `std::optional<std::filesystem::path> path`, which `load` fills. The field follows `suggested_name` until something is typed in it; a save, a load and a new map end that.

**Asking.** A tile, a typed path, Browse and "Create" on the New map page go through one function. If `world_would_be_lost`, it keeps what was asked for, and the page that is open shows the question: "400,000 yr of seed 1 are not saved." with "Save first", "Don't save" and "Cancel". On the New map page it takes the place of the foot's warning; Cancel leaves that page and its settings as they were.

- **Nothing is replaced before the run has settled** (`status.idle`): the pages pause it, but a step in progress still finishes and belongs to the world. Until then the three buttons are off and the question says "finishing step...".
- **"Save first" goes on only if the save succeeded.** If it fails, the message says why and the question stays.
- The page closes when the new map is shown, not at the click. If loading fails it stays open, with the message.
- While a map is made (`busy`), tiles, "Save", "Open", "Browse..." and Ctrl+S are off, as the old buttons were.

### What was tried

**The rivers in the picture** (`out/ui7/trial/`, 2026-12-25; the default map at 500 kyr, pictures of 256, 128, 64 and 32 pixels, which stand for maps of 512 to 4096 cells or for wider ones). From 1 km² everywhere, as first planned, 17, 35, 64 and 95 % of the land's pixels are river: a wide map would be blue. From the larger of 1 km² and 100 times a block's area it is 9, 8, 5 and 1 %, and the picture shows the main rivers at every size. One picture takes 13 ms at 512 x 512 cells, so by its cells about 0.8 s at 4096 x 4096, beside a save of 537 MB.

Reading PNGs comes with SDL 3.4 (`SDL_LoadPNG`), which is built already. Size, time and the first 56 bytes of 200 files of 12 MB are read in 5 ms the first time (Python, 2026-12-25; the files were just written, so not from a cold disk), so the list is read at once, on the main thread.

### Alternatives dropped

- Pictures inside the snapshot: a new field in the format for something only the app shows.
- A screenshot as the picture: it would show whatever the view is turned to.
- Deleting and renaming worlds on the page: not asked for, and the file manager does it.

## Steps

### 1. `src/io/snapshot.hpp`, `snapshot.cpp`
```cpp
struct SnapshotHead { int nx; int ny; double dx_m; double time_s; };
// The first 56 bytes only: magic, version, grid and time, without a checksum. Throws SnapshotError
// for a file that is shorter, no snapshot, of a newer version, or with values out of range.
SnapshotHead read_snapshot_head(const std::filesystem::path& path);
```

### 2. `src/session/world_files.hpp`, `world_files.cpp` (new)
```cpp
struct WorldFile {
    std::filesystem::path path;
    std::string name;                     // the file's name without .lmsnap
    std::optional<SnapshotHead> head;     // nothing: it cannot be read
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type written;
    bool has_picture = false;             // name.png beside it
};
std::vector<WorldFile> list_worlds(const std::filesystem::path& folder);  // newest first; no folder: none
WorldFile world_file(const std::filesystem::path& path);

std::string suggested_name(std::uint64_t seed, double age_yr);
// Why a name cannot be a file's, or nothing: empty, over 100 bytes, a leading '.', a '/' or a
// control character.
std::optional<std::string> name_problem(std::string_view name);

struct WorldPicture { int width; int height; std::vector<std::uint8_t> rgb; };  // north-up
WorldPicture world_picture(const MapData& map, int most_pixels = 256);

// Writes folder/name.lmsnap, or name-2 and so on if it exists, as today's Save writes it, creating
// the folder. Returns the path. Throws what write_snapshot throws.
std::filesystem::path write_world(const MapData& map, const std::filesystem::path& folder,
                                  std::string_view name);
// folder/name, or name-2 and so on, for a folder that does not exist yet. (unused_path would put
// the number before the last dot, as in 1.25Myr.)
std::filesystem::path unused_folder(const std::filesystem::path& folder, std::string_view name);
```
- `suggested_name`: the age is rounded to whole years first. Below 1,000 yr "seed-1-500yr"; then in kyr with at most one digit after the point, "seed-1-400kyr", "seed-1-400.5kyr"; what would round to 1,000 kyr or more in Myr with at most two, "seed-1-1.25Myr". No digit that is 0 at the end. Seed 0 gives "world-400kyr": a file without a seed is loaded as 0, and a real seed 0 is named the same.
- `world_picture`: blocks of n x n cells, n the smallest that fits; the last ones may be cut and count the cells they have. A block is water if more than half of its cells are (`terrain_water_colour`); else a river if one of its dry cells drains at least the larger of 1 km² and 100 blocks (the middle of `river_small_colour` and `river_large_colour`); else land with the height of its south-west cell, `ramp_colour` from sea level to the map's highest cell times UI 6's light.
- `list_worlds`: a file whose grid the app does not load (outside 2 to 16384 cells a side) counts as one that cannot be read. Files of the same time go by name; unreadable ones have their time too.

### 3a. `apps/landmotun/page.hpp`, `page.cpp` (new): the frame of both pages
UI 6 left the window's set-up, the header and the foot inside `new_map_page.cpp`, and four files that ask `new_map.open`. Both go here once, for the two pages:
```cpp
enum class Page { none, new_map, worlds };   // ControlsState::open_page, in place of NewMapPage::open
// The window "page" over the whole of the app's, its title and an x at the right, before which
// buttons can stand; ends with a line. Closes the page if x is pressed.
void begin_page(ControlsState& state, const char* title, float buttons_width);
void end_page_header(ControlsState& state);
// The room between the header and the foot of the frame before.
ImVec2 page_room(const Places& places);
// At the window's lower edge, height high, after a line.
void begin_foot(float height);
void end_page(ControlsState& state);          // marks "page/foot" and "page"
```
The names are the builder's to improve; what counts: "page", "page/header" and "page/foot" are the marks of either page, so `message_box.cpp`, `panels.cpp`, `places.cpp` and `draw_frame` stay as they are, and `view_input.cpp` and `main.cpp` ask `open_page != Page::none`. Opening one page closes the other. The New map page looks and behaves as before (its checks stay, with `new_map.open` put in the new words).

### 3b. `apps/landmotun/worlds_page.hpp`, `worlds_page.cpp` (new)
```cpp
struct WorldsPage {
    std::string name;                         // the field; follows suggested_name until typed in
    bool typed = false;
    std::vector<lm::WorldFile> worlds;
    std::vector<std::filesystem::path> elsewhere;
    std::optional<std::function<void()>> waiting;   // what was asked for while unsaved
    ...
};
void open_worlds(ControlsState& state);         // pauses the run, closes the panel, reads the list
void worlds_page(ControlsState& state, Pictures& pictures);  // while open
bool save_world(ControlsState& state);          // "Save", "Save first" and Ctrl+S; false if it failed
bool ask_box(ControlsState& state);             // the question, on whichever page is open
void replace_world(ControlsState& state, std::function<void()> with);  // at once, or asks
```
- The page covers the window like UI 6's: header with "Worlds", the world's name and state, "Back to the land"; the name field, "Save" and "in out/worlds, never over an existing file"; the question, if there is one; the tiles, which scroll, the first being "New map..."; the foot with "Picture (F12)", "Export heights", the path field with Tab completion, "Open" (or Enter) and "Browse...". The message stands above the foot.
- A tile that cannot be read is grey with its reason at the mouse, and cannot be clicked.
- The pictures go into UI 6's `Pictures` when a tile is first drawn, by the file's path, and are cleared when the page closes. `Pictures` frees what was cleared at the start of the next frame: this frame's drawing still uses it.
- Esc closes a list, the message, Help, the question, then the page. Ctrl+S, F12 and F1 work on the page; F12 takes the land without it.
- `save_world`: the snapshot first, then its picture. If only the picture fails, the message says "saved, but without a picture" with the reason, and the world counts as saved.
- Marks: "world button", "worlds/name", "worlds/save", "page/close", "worlds/tile/<path>", "worlds/path", "worlds/open", "worlds/new map", "worlds/browse", "worlds/export", "worlds/picture", "worlds/save first", "worlds/don't save", "worlds/cancel".

### 4. The rest of the app
- `top_buttons`: "New map" goes, since the page's first tile opens it. New is the world's button: "seed-1-400kyr", or "seed 1, not saved" with "not saved" in yellow. Order from the left: Processes, the world, Help.
- `load_action`, `take_picked_file` and UI 6's "Create" go through `replace_world`. A file picked while the question stands takes the place of what was asked for.
- `export_action` writes to `out/export/<name>/`, with the name in the field, and never into an existing folder (`unused_folder`).
- `controls_panel`, `files_section`, and `ControlsState::snapshot_path`'s default go, as far as nothing uses them. The function `mark(..., "panel")` and UI 1's rule "behind the message" with it.
- With the old panel go the places that made room for it: in `probe_card.cpp` and `numbers.cpp` everything that asks for the box "panel". The card then keeps clear of the numbers alone, and takes the free part between them and an open panel. The numbers end above the bar: with three long messages they scroll instead of covering it (`edge_above(places, "bar")`, as `controls_panel` did).
- `use_default_paths`: `worlds_dir` = `out/worlds`, `export_dir` = `out/export`, screenshots as today. `--smoke` uses `out/smoke/worlds` and so on.
- F12 stays; the "Screenshot" button is the page's "Picture".

### 5. `src/io/settings_help.cpp`, `--help`
Entries in the section "run": "worlds", "save", "open", "export heights", "picture". `usage` gets Ctrl+S. First wordings by the builder, final ones through `write-docs`.

### 6. `apps/landmotun/smoke_worlds_checks.cpp` (new), `smoke_page_checks.cpp`, `smoke_file_checks.cpp`
The checks below go into the new file (`smoke_page_checks.cpp` has 514 lines). UI 6's checks that click "top/new map" click the world's button and the first tile instead. Those of the path field, Browse, Save, Load and Export stay and use the page:
- `check_load` and `check_picked_file` make a step before they load, so the question comes: they click "Don't save".
- `check_path_tab` types in `out/smoke/worlds/`, so that "wor" still has one match.
- `click_path_field` goes by "page/foot" in place of "panel".

### 7. Documents and pictures (by Claude after the build)
README (saving, opening, exporting, the first run), `docs/conventions.md` (the files' places, the head's reader), `docs/images/app-3d.jpg`, `new-map.jpg` and a new `worlds.jpg`, `STATUS.md`.

## Numerics

None. A saved world is the same file as today, bit for bit: `write_world` calls what `save` calls today (test 7).

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_snapshot.cpp`: `read_snapshot_head` of a snapshot 5 x 3, dx 100, 1,234.5 yr; of a version 1 file; cut at 55 bytes; a wrong magic; version 3; nx 0 | the same as `read_snapshot` for the first two; throws for the others | reading nx and ny exchanged; no check of the length |
| 2 | `test_world_files.cpp`: a folder with 3 worlds and a text file named .lmsnap, their write times set to four hours apart in an order that is not the names', a .png of one and a folder named x.lmsnap | 4 entries, newest first; the text file, the second oldest, without a head; one with a picture; an empty list for a missing folder | sorting by name; taking folders |
| 3 | `suggested_name` for seed 1 at 0, 500, 400,000, 399,999.9999, 400,500, 999,960, 1.25e6, 1,236,000 and 2e6 yr; seed 0 at 400,000 | "seed-1-0yr", "-500yr", "-400kyr", "-400kyr", "-400.5kyr", "-1Myr", "-1.25Myr", "-1.24Myr", "-2Myr"; "world-400kyr" | cutting off in place of rounding; no step from 1,000 kyr to Myr |
| 4 | `name_problem`: "a", "seed 1", 100 letters; "", ".x", "a/b", 101 letters, "a\nb" | nothing for the first three; a reason for the others | no check for '/'; a limit of 101 |
| 4b | `unused_folder` for "seed-1-1.25Myr" when it exists | "seed-1-1.25Myr-2" | using `unused_path` ("seed-1-1-2.25Myr") |
| 5 | `world_picture` of a map made by hand, 6 x 4 cells of 1 km, at 3 pixels: heights all different, two sea cells of four in one block and three in another, an area of 500 km² in one cell and 399 km² in another | 3 x 2 pixels; three sea cells: water, two: not; 500 km²: river, 399: land (100 blocks are 400 km²); a land pixel is `ramp_colour` times the light, worked out in the test from the block's south-west cell; the first pixel is the north-west block's | rows from south to north; the north-east cell's height; 1 km² as the limit |
| 6 | the same at 6 pixels and of 5 x 3 cells at 3 | 6 x 4; 3 x 2, the last blocks from the cells they have | reading past the edge (the sanitizer) |
| 7 | `write_world` of a map of `check-64` after 2 steps, and `write_snapshot` called in the test as `save` calls it today | the same bytes; the file loads again (`load_map`) to the same world | the generated config in place of the run's |

`landmotun --smoke`, 9 new checks:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| save and find it | after a step the button says "not saved"; Save: file and picture exist, the tile is there, the button has the name | the picture not written |
| never over a file | Save twice under one name: two files, the first unchanged | writing to the name itself |
| Ctrl+S | saves without the page, and the message names the file; with "a/b" as the name nothing is written and the message says why | writing without asking `name_problem` |
| asking first | an unsaved world, a click on a tile: the question; Cancel keeps world and page; "Don't save" opens the other; "Save first" saves, then opens; a file picked in the dialog asks too | opening at once |
| a save that fails loses nothing | "Save first" with a worlds folder that is a file: the message, the question still there, the same world and steps; then "Cancel" | going on after `run_action` whatever came of it |
| a load that fails | a tile of a file cut in half: the message, the page still open, the old name and world | the name set at the click |
| New map asks too | "Create" with an unsaved world: the question; "Don't save" makes the map | only Open asks |
| the card, the numbers and the bar | with F3, three messages of 400 letters each and a pin in the middle, at the three sizes: the numbers end above the bar, and the card, where it is drawn, covers neither them nor the bar | no limit to the numbers' height; the card's room without asking for the numbers |
| the page fits | at the three sizes: all of it inside the window, the tiles scroll, the foot stays | the tiles' height without a limit |

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, with 9 checks more than UI 6.
3. `--check-shading`: OK, unchanged.
4. Nothing named "Map" is drawn any more; `controls.cpp` is under 400 lines.

## Risks

- **A folder with many worlds.** Only the heads are read. 200 worlds take about 5 ms.
- **A world that another program is still writing** has a whole head and shows as a tile. Opening it fails with a message, as today, and changes nothing.
- **A save of 537 MB** (4096²) stops the app for its time, as today.

## Out of scope

- Asking when the window is closed with an unsaved world (put to the user at the look).
- Deleting, renaming, folders, searching.
- What happened to a world (M5).

## Execute notes

**Built** 2026-12-25 and 26 on `step/ui7-worlds` by the `executor` (23:55 to 00:48), then put on top of the finished UI 6. Its report names these deviations:
- `draw_frame` draws the land behind a page when a picture was asked for: F12 and "Picture" take the land without the page.
- The page of worlds closes with "Back to the land", the New map page keeps its x. "Create" closes its page when the map starts to be made, not when it is shown.
- While the question stands on the New map page, its settings, "default values" and "Create" are off. Ctrl+S and F12 work on the page of worlds and not on the New map page.
- `WorldFile::problem` holds why a file cannot be read. A picture of more than 4096 pixels a side is not one of the app's and is not shown.
- The check "the groups keep clear with a panel open" expects something else now, by Claude's decision: at 900 x 800 with Help open the numbers give way and the card is drawn; at 800 x 800 neither has room, the pin stays, and Esc closes Help and not the card.
- The checks of the New map page open it through the world's button and the first tile.

**After the build** (Claude):
- From two readings (`/simplify`, 26 points, all but one taken): the question has a file of its own, `replace_world.*`, as it belongs to both pages; `name_world` alone says what the world on screen is saved as; `unused_folder` is gone, `unused_path` takes a stem and an extension; `grid_problem`, `checked_name` and `reason_of` replace two copies each; the scroll bar's width is set once (so Help's is thinner than before); a tile out of sight draws nothing; a name is cut to its width in one pass; the picture is read on all cores (test "threads do not change a world's picture"); the list of matches always opens over its field. Not taken: a save copies every field before it writes, up to 19 GB at 16384 x 16384, as before this step (`STATUS.md`, Open questions).
- The world's button keeps its width whatever it says, so "Processes" does not move under the mouse, and "Create" stays where it is when the question makes the foot higher.
- `check_world_asked` also asks that "Don't save" saves nothing.
- Known and left: a save that fails halfway leaves a part of the file, as before; the line beside "Save" says "out/worlds" also when the folder is another one, which only `--smoke` has.

**After the reviews** (Claude):
- `/code-review medium`: one fault, fixed. A save wrote over a picture of its name that stood there without a world, which was first left as known; now a name is free only if neither file exists (`unused_path` takes several extensions).
- **Codex's review** (10 points). Fixed: "Save first" went on although the last step had no picture and so was not in the file, and now goes on only if nothing would be lost any more; F12 also works from a text field, like F1 and F3; in a window too narrow for one row the foot has two, and the world's name in the header is cut to the room there is, and the line beside "Save" stands below it. Checks made stronger: each picture by F12 or the button has to be a new file; "the world is kept" compares the whole world and not only its steps; the page is also tried at 400 x 800. The check that the world's button keeps its width let its broken rule pass now and then, as it could look in the one frame before the group had moved; it waits for that now. `save_world` returns nothing any more, since `world_saved` says it.
- **The `reviewer`** (no fault in the program, 4 points, all taken): an export of a saved world now goes under that world's name, where it took the suggested one again; the check of "Save first" reads the file that was saved and compares its world, as the test of the step without a picture had made its old question empty; two places in the README and three in `STATUS.md` that this step had made wrong.
- Not taken from Codex's points: two copies of the app that save under the same name in the same moment; that a save by hand while the question stands also opens the world that was asked for (nothing is lost then, and it is what was clicked); that the reason for a missing picture gives way to "loading" at once (F3 keeps it among the last three messages); a check of the text painted on the world's button, which is looked at in the pictures; the exact words of a message in a check.
