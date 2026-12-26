# UI 1 plan: the bar and the messages

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour 15 minutes, the user's look not counted (S58's estimate, a step of the same size; here a test script takes the place of the shaders)
Approved by user: 2026-12-25
Checked before approval: 17 points, all changed the plan

## Goal

The app `landmotun` gets a bar at the bottom of its window with play, step, the clock, the pace and the step size, keys for them, and messages above the bar that can be read without scrolling. It is the first of the eight steps of the UI refactor (`docs/plans/ui-refactor-draft.md`) and sets the look and the rules of placing that the other seven use. The old panel "Map" stays, without what moves to the bar.

It starts from `main` once S58 is merged. Line and check counts here are those of `main` at 141c4d0; S58 changes two lines of `controls.cpp` and adds no `--smoke` check.

`docs/plans/ui/screen.jpg`, `steps.jpg` and `half.jpg` show what it leads to. Of those pictures this step builds the bar without its uplift and rain button, the list of step sizes, and the message of `uplift.jpg`.

## Conventions touched

Groups "The app and the simulation thread" and "Rendering" of `docs/conventions.md`.
- **Frozen definitions, config keys, file formats, snapshot version (2), second definitions, rules that exist twice:** none changes.
- **Help:** "each has a help entry and a `help_marker` beside it" becomes "a help entry, shown by `explain` or a `help_marker`".
- **`--smoke`:** every new control and key gets a check in this step.
- **The simulation thread's rules** (`src/session/sim_thread.hpp`) stay. The app uses one it did not use before: `play` called again while playing changes the settings from the next step.
- **The exaggeration and the scenic look are said on screen** (`scale_notice`): the bar must not cover that notice, and H must not hide it.
- **Screenshots are scene only:** unchanged, as the new parts are ImGui windows.

## Approach

Every group of controls is an ImGui window without title bar that cannot be moved, sizes itself to its content and is placed each frame. A group's place follows from the size its neighbour had in the last frame. Logic without a window (pace, texts, when a message shows) goes to `src/session/`, where `ctest` reaches it. Drawing goes to new files in `apps/landmotun`, as `controls.cpp` (586 lines) and `smoke_checks.cpp` (599) are full.

**Pace.** The engine knows only "at most so many steps a second" (`set_max_steps_per_second`). The bar's pace is in years a second, so steps a second = pace / step size, which may be below 1. No change in the engine.

**Step size while playing.** The panel's terrain, geology, rain and uplift rows are not locked while playing (`settings_controls.cpp:170`), and `lm::run_config` takes them over. So the app keeps the config that the run was started with, and `set_step_size` changes only the step size in it before it calls `SimThread::play` again. A half-typed geology value then neither blocks the change nor gets into the run's record.

### What was tried

The claim the refactor depends on most: that Dear ImGui (1.93.1, as fetched) can draw the mockups in fixed places, and that the new keys work beside its keyboard navigation. Four throwaway programs in `out/ui-refactor/trial/` (git-ignored, worktree `ui-refactor`).

| Tried | Result |
|---|---|
| The whole screen of `screen.jpg` drawn over a picture of the app at 1280 x 800, 1920 x 1200 and 960 x 1200 (`trial.cpp`) | Looks like the mockups. From the fourth frame on nothing moves between frames. One overlap, where the numbers' place came from a constant instead of the legend's measured size |
| Space, full stop and H through `ImGui::Shortcut(key, ImGuiInputFlags_RouteGlobal)` | They work with nothing focused. With a button focused by keyboard, Space goes to the shortcut alone and Enter presses the button. In a text field none of them fires |
| `+` and `-` on this laptop's Swiss keyboard (`keys.cpp`) | **ImGui's key names do not work:** `+` is Shift+1 and arrives as the key "1", `-` arrives as "Slash". `SDL_GetKeyFromScancode(scancode, mod, false)` gives the character that is typed: `+`, `-` and `.` |
| Esc while a list is open (`keys.cpp`) | ImGui closes the list before the app's code runs in that frame, so `IsPopupOpen` is already false and one Esc would close two things. Remembering whether a list was open at the end of the last frame solves it |
| The message over the old panel (`front.cpp`; found missing by the plan's reader) | As the panel is today, one click in it brings it in front of every later message. With `ImGuiWindowFlags_NoBringToFrontOnFocus` on the panel the message stays in front, and an open list in front of the message |
| A window resized by the program itself, `SDL_SetWindowSize` (`resize.cpp`) | In effect one frame later, so `--smoke` can check several window sizes |
| Fonts | ImGui's default at 13 px is a pixel font. Its built-in smooth font (`AddFontDefaultVector`) at 15 px reads well, needs no file and has all signs used |

### Choices made while writing

The user has not seen these four before and can object to each when approving the plan.
- The pace starts at 5,000 yr a second, as in the mockups. Today there is no limit. It keeps the laptop cooler and the change visible.
- The app's font becomes ImGui's built-in smooth one at 15 px times the display's scale (today 13 px, a pixel font).
- Space always plays or pauses, also when a button has the keyboard's focus. Enter presses the focused button.
- A problem's message is shown also while H hides the controls, since the run has then stopped.

### Alternatives dropped

- One window docked at the bottom (ImGui docking): not in the branch used, and the picture would no longer fill the window.
- Plainer words in the solver's own error texts: `tests/test_deposition.cpp` holds them and `lmcli` prints them. The app translates instead.
- Hiding the old panel at once: eight features would have no place until UI 7.

## Steps

### 1. `src/session/pace.hpp`, `pace.cpp` (new)

```cpp
namespace lm {
// The paces the bar offers, in simulated years a second. 0 is "as fast as it can" and the fastest.
inline constexpr std::array<double, 5> paces_yr_per_s{1000.0, 2000.0, 5000.0, 10000.0, 0.0};
inline constexpr double start_pace_yr_per_s = 5000.0;
inline constexpr std::array<double, 4> step_sizes_yr{500.0, 1000.0, 2000.0, 5000.0};
inline constexpr double usual_step_yr = 1000.0;  // the config's default

double faster_pace(double pace_yr_per_s);  // the next in the list; at its end the same
double slower_pace(double pace_yr_per_s);

// For SimThread::set_max_steps_per_second; 0 (no limit) for pace 0. Throws
// std::invalid_argument unless step_yr is finite and above 0.
double steps_per_second(double pace_yr_per_s, double step_yr);

std::string years_text(double years);        // 1234567.5 -> "1,234,567.5"
std::string pace_text(double pace_yr_per_s); // "5,000 yr a second", "as fast as it can"
double two_digits(double value);             // 3412 -> 3400

// How fast the pictures on screen really get older.
class PaceMeter {
public:
    using Time = std::chrono::steady_clock::time_point;
    void clear();
    void add(Time shown, double world_yr);  // a picture of a run
    // From the oldest picture kept to the newest; nothing until they are 1 s apart.
    std::optional<double> yr_per_s() const;
};

// Whether reached is less than 0.9 of a pace that is not 0.
bool falls_short(double pace_yr_per_s, double reached_yr_per_s);
}
```
- `years_text` formats with `%.10g` and puts commas in the whole part, unless there is an exponent.
- `PaceMeter::add` drops the oldest picture as long as the one after it is at least 3 s older than the newest. So a slow pace (a step every 5 s) still has two.

### 2. `src/session/messages.hpp`, `messages.cpp` (new)

```cpp
namespace lm {
struct PlainMessage { std::string title; std::string advice; };  // advice may be empty
PlainMessage plain_words(const std::string& text);

struct MessageState { bool problem; bool work; double age_s; };  // work: "generating..."
inline constexpr double good_news_s = 4.0;
inline constexpr double work_wait_s = 0.4;  // shorter work shows no message
bool message_visible(const MessageState& message);
}
```
`plain_words`, the first line that fits:

| Text | Title | Advice |
|---|---|---|
| starts with "Step failed: ", contains "did not converge" | The run is paused: a step was refused | The rivers' sediment did not settle. Try a shorter step, or lower g and g_sediment. |
| starts with "Step failed: ", contains "diffusion: one step would need more than" | the same | The soil creeps too fast for this step. Try a shorter step, or a lower diffusivity_m2_per_yr. |
| starts with "Step failed: " | the same | the text after "Step failed: " |
| contains " failed: " | what stands before the colon, such as "Load failed" | what stands after it |
| anything else | the first line | the other lines |

`message_visible`: always for a problem; for work in progress once `age_s >= work_wait_s`; else while `age_s < good_news_s`. An empty text is never drawn, and closing a message empties it.

Both files go into `src/session/CMakeLists.txt`, their tests into `tests/CMakeLists.txt`.

### 3. `apps/landmotun/places.hpp`, `places.cpp` (new)

```cpp
struct Box { ImVec2 min; ImVec2 max; };

// Where groups ("bar", "message", "notice") and controls ("bar/play") were drawn. Neighbours are
// placed by last; --smoke clicks by it too.
struct Places {
    std::map<std::string, Box, std::less<>> last;  // the whole frame before
    std::map<std::string, Box, std::less<>> now;
    void new_frame();  // now becomes last
};

void app_style(float scale);  // colours, rounding, spacing and the font; once, at the start
bool narrow_window();         // less than 75 font sizes wide
float place_gap();            // 0.8 font sizes: from the window's edge and between groups

// A fixed window that sizes itself to its content; width 0: as wide as that needs.
void begin_place(const char* name, ImVec2 at, ImVec2 pivot, float width = 0.0f);
void end_place(Places& places, const char* name);
void mark(Places& places, const char* name);  // the last item drawn
```
- Flags as in the trial: `NoDecoration`, `AlwaysAutoResize`, `NoMove`, `NoSavedSettings`, `NoFocusOnAppearing`.
- `app_style` replaces `StyleColorsDark`, `ScaleAllSizes` and `FontScaleDpi` in `start_imgui` (`app_window.cpp`) and calls `AddFontDefaultVector` with `FontSizeBase` 15. Values from the trial, sizes in font sizes: window rounding 0.4, frame rounding 0.27, window padding 0.7 x 0.5, frame padding 0.7 x 0.25, item spacing 0.6 x 0.4, frame border 1 px. Colours (RGB): window 21 25 31 at 93 %, border 67 81 100, button 42 53 67, hovered 53 70 90, field 15 19 24, slider 90 151 218, text 228 232 238; chosen 47 100 160, Play 47 113 70, soft text 147 160 175, changed (yellow) 255 210 100.
- `ControlsState` gets `Places places;`, `bool hidden = false;`, `bool list_was_open = false;`, `std::chrono::steady_clock::time_point status_since;`, `bool status_is_work = false;`.
- The old panel and the help window get `ImGuiWindowFlags_NoBringToFrontOnFocus`, so that groups, messages and lists always lie in front of them. In a narrow window the help can then lie behind the old panel; both can be moved, and both go in later steps.

### 4. `apps/landmotun/bar.hpp`, `bar.cpp` (new)

```cpp
void bar(ControlsState& state);  // draws it and carries out its buttons
void toggle_run(ControlsState& state);  // Space and the button; nothing while busy
void set_pace(ControlsState& state, double pace_yr_per_s);
// Paused: any finite number above 0; Play checks the whole config, as before. Playing: the config
// the run was started with, with this step size, must pass check_config; it counts from the next
// step. Returns what is wrong with it, and then changes nothing.
std::optional<std::string> set_step_size(ControlsState& state, double years);
```
- At the bottom centre, `place_gap()` from the edge. From left to right: Step, Play or Pause (green, as wide as the wider word), the clock, minus, the pace with its list, plus, "step", the step size with its list. In a narrow window "step" starts a second row.
- The clock: `years_text` of the world's time and "yr" at 1.25 font sizes, and a note below. The first that fits: "making the map..." (`busy`), "playing" (`playing`), "paused" (`idle`), else "finishing step...". While playing, the pace reached is added ("playing, 3,400 yr a second", with `two_digits`) if the pace is 0 or `falls_short`.
- Step is off while playing, all controls while `busy`, as today. The keys follow the same rule: while `busy` all of them do nothing, and the full stop does nothing while playing, without touching the message.
- The list of step sizes has a remark beside each: 500 "slower, nearly the same land", 1,000 "the usual one", 2,000 "faster, rivers cut a little deep", 5,000 "fastest, large rivers cut too deep" (S57 and AF2; README, "Choosing a cell size and time step"), and "Other...", which shows a number field in the list, taken with Enter. What `set_step_size` returns is shown below the field in `error_colour`. The button is yellow when the size is not `usual_step_yr`.
- Buttons and lists are recorded with `mark`: "bar/step", "bar/play", "bar/slower", "bar/pace", "bar/faster", "bar/step size", and each entry of an open list, such as "bar/pace/2000", "bar/step size/2000" and "bar/step size/other".
- Each control explains itself at the mouse with `explain` (step 6).

### 5. `apps/landmotun/run_controls.hpp`, `run_controls.cpp`
- `RunState`: `max_steps_per_second` goes; `double pace_yr_per_s = lm::start_pace_yr_per_s;`, `lm::PaceMeter meter;` and `std::optional<lm::Config> started_with;` come. The last is what `start_run` and `step_action` handed over, and is emptied by a new map.
- `panel_run_settings` becomes `lm::Config checked_run_config(const ControlsState&)`; `lm::run_settings` of it goes to the worker.
- `start_run` first sets the worker's steps a second from the pace and the step size. It clears the meter, as do `set_pace`, `set_step_size` and a new map. `show_picture` adds to it while playing.
- `run_section` becomes `forcing_section`, with the heading "Uplift and rain": it keeps the world's uplift and rain, the two Apply buttons, the changes waiting and the line of times in ms. Play, Step, the limit and the time go.
- `corner_notice(const char* text, float bottom, Places& places)`: always at the right, its lower edge at `bottom`, still drawn in the foreground so that no window covers it, and recorded as "notice". `time_notice` goes.
- `run_times.cpp`: `measure_run` sets `state.run.pace_yr_per_s = 0.0` before `start_run`, so that `--frame-times` still measures the fastest run.

### 6. `apps/landmotun/help.hpp`, `help.cpp`, `src/io/settings_help.cpp`
- `void explain(const char* section, const char* key, const char* shortcut = nullptr);` shows the entry at the mouse after ImGui's usual delay for the last item, disabled ones included, with "Key: Space" as the last line. A missing entry says so in red, as `help_marker` does; both share that code.
- Entries of section "run": "max steps per second" goes; "play", "step", "pace" and "step size" come. `[time] dt_yr` says that it is the bar's step size and counts from the next step; "Locked while playing" goes there. First wordings by the builder, final ones through the skill `write-docs`.

### 7. `apps/landmotun/controls.cpp`, `controls.hpp`, `settings_controls.cpp`, new `message_box.hpp`, `message_box.cpp`
- The outcome at the end of `files_section` goes. `void message_box(ControlsState& state)` draws it in a place of its own: title, advice below it, an x at the right ("message/close"); red border for a problem. It is centred above the bar, `min(34 font sizes, window - 2 gaps)` wide; in a narrow window it is above the notice.
- `report_error` and `run_action` set `status_since` and clear `status_is_work`. `generate_action` and `load_action` set it after their `run_action`, if there was no error. (`status.busy` would come one frame too late: it is read at the start of the frame.)
- `void close_message(ControlsState& state)` empties `status` and clears `status_is_error`; the x and Esc call it.
- `report_error` still prints the unchanged text to stderr. An action without a text (Play, Step) clears the message, as today.
- `controls_panel` is no longer called while `hidden`. The row `dt_yr` leaves `time_and_uplift_rows`, since the bar has it.
- The old panel keeps its place, but its greatest height ends above the bar. It is recorded as "panel".

### 8. `apps/landmotun/view_input.hpp`, `view_input.cpp`, `main.cpp`
- `struct TypedKeys { int faster = 0; int slower = 0; int step = 0; };`, filled by `process_events` from each key press that is not a repeat, with `char typed_character(const SDL_KeyboardEvent& key)` (`SDL_GetKeyFromScancode(key.scancode, key.mod, false)`; the number pad's + and - count too). Ignored with Ctrl or Alt held or while `WantTextInput`.
- `handle_keys` gets it as a further argument. Space (`toggle_run`) and H (`hidden`) use `ImGui::Shortcut` with `ImGuiInputFlags_RouteGlobal`. F1 while `hidden` shows the controls again and the help with them, whether it was open before or not.
- Esc, outside a text field, closes the first that is there: a list (ImGui has done it; `list_was_open`), the message, the help window. While hidden it only closes a message. `list_was_open` is set at the end of `build_ui`.
- `build_ui`: `places.new_frame()`, then as today; after `controls_panel` the bar, then `message_box`. `scale_notice` puts the notice above the bar, or in the corner while hidden. While hidden only the notice and a problem's message are drawn, the message then `place_gap()` above the window's lower edge (in a narrow window above the notice).
- `usage` lists the new keys. The header comments of `main.cpp`, `controls.hpp` and `run_controls.hpp` follow.

### 9. `apps/landmotun/smoke_bar_checks.cpp` (new), `smoke.hpp`, `smoke.cpp`
- The constructor sets `controls.run.pace_yr_per_s = 0`, so that the 33 checks of today run as they do.
- `key_step` and `press` get the modifiers as an argument. `Smoke::type(char)` finds the key with `SDL_GetScancodeFromKey`, so that the check runs with the keyboard's own layout; without such a key it takes the number pad's.
- `click_control(const char* name)` clicks the middle of `places.last` of that name, or fails with the name.
- `advance` fails on any error. A check that wants one sets `expects_error_` first. At its end it closes the message, which clears the error, and then clears `expects_error_`.
- `click_path_field` takes the path field as in reach only between the edges of `places.last` "panel", 40 px inside them. Today it takes the window's (`smoke.cpp:270`), which would be wrong with a panel that ends above the bar.
- The new checks (below) run after "F12 takes a screenshot", but the last two after "V switches to 3D", since they need the notice. The last one puts the window's size back.

### 10. Documents and pictures (by Claude after the build, not by the `executor`)
- README: the table of keys, the paragraph below it, "Changing a world", "Check the app".
- `docs/conventions.md`: the help rule above; where groups are placed (pointing to `places.hpp`); typed characters instead of ImGui's key names.
- `docs/images/app-3d.jpg` retaken as `docs/images/README.md` says; that file's words on the panel.
- `STATUS.md`: "it does not click the panel's buttons" is no longer true of the bar; the draft's three follow-ups. `IMPLEMENTATION.md` and `PLAN.md` as the draft says.

## Numerics

Nothing in `src/sim` changes. A step size changed during a run must give, bit for bit, the world that `lm::run` gives with the same steps at the same sizes (test 1).

## Tests

Unit tests (`ctest`). Expected values are worked out by hand from the rules above unless said otherwise.

| # | Test, input | Expected | Broken on purpose by |
|---|---|---|---|
| 1 | `test_sim_thread.cpp`: `check-64`, play at 1,000 yr, after at least 1 step `play` again at 2,000 yr, stop after at least 2 more. N steps and T years give n1 = 2N - T/1000 and n2 = N - n1 | n1 and n2 above 0; the world equals `lm::run` with n1 steps of 1,000 yr, then n2 of 2,000 yr, bit for bit (`check_same`). Source: `lm::run`, a second way to the same world | ignoring the second `play` while playing |
| 2 | `test_pace.cpp`: `faster_pace` and `slower_pace` from each entry | 1000, 2000, 5000, 10000, 0 in this order; the ends stay | stepping past the end |
| 3 | `steps_per_second` | (5000, 1000) 5; (1000, 5000) 0.2; (0, 1000) 0; step 0, -1, NaN and infinity throw | multiplying instead of dividing |
| 4 | `years_text`, `pace_text`, `two_digits` | 0 "0"; 999 "999"; 1000 "1,000"; 400000 "400,000"; 1234567.5 "1,234,567.5"; 1e10 "1e+10"; pace 5000 "5,000 yr a second", pace 0 "as fast as it can"; 3412 gives 3400, 12750 gives 13000 | a comma after every fourth digit; commas also with an exponent |
| 5 | `PaceMeter`: pictures at 0, 1, 2, 3, 4 s of 0, 0, 0, 3000, 6000 yr; at 0 and 5 s of 0 and 5000 yr; at 0 and 0.5 s; after `clear` | 2000 (from 1 s to 4 s); 1000; nothing; nothing | never dropping a picture (gives 1500) |
| 6 | `falls_short` | (5000, 4400) yes; (5000, 4600) no; (0, 10) no | limit 1.0 |
| 7 | `test_messages.cpp`: `plain_words` of the texts that `erode_and_deposit` (g = 10, as in `test_deposition.cpp`) and `diffusion_substeps(1e9, 1.0)` really throw, after "Step failed: "; of "Load failed: no file"; of "loaded a\nboundary: b" | the table of step 2 | changing a word that is searched for |
| 8 | `message_visible`: a problem at 0 and 3600 s; good news at 0, 3.9 and 4.1 s; work at 0, 0.3, 0.5 and 60 s | yes, yes; yes, yes, no; no, no, yes, yes | leaving out the rule for problems |
| 9 | `test_settings_help.cpp` | its rules hold with the changed entries; it finds "pace" and "step size" | removing an entry |

`landmotun --smoke`, 11 new checks, 44 in all (13 and 46 as built, see the Execute notes):

| Check | Passes when | Broken on purpose by |
|---|---|---|
| the bar's buttons play and pause | a click on "bar/play" starts, a second stops | the button does nothing |
| Space plays and pauses | also right after a click on Play and an arrow key, which gives that button the keyboard's focus: one Space pauses, and three frames later it is still paused | `IsKeyPressed` instead of `Shortcut` |
| one step | the full stop key and "bar/step" each add 1 step | step twice |
| the pace changes one place at a time | the typed + and -, then "bar/faster" and "bar/slower": from 5,000 to 10,000 and back, each | `ImGuiKey_Equal` and `ImGuiKey_Minus` (caught on a keyboard like this one, where + is Shift+1; a US layout would let it pass) |
| the pace holds the run | steps of 1,000 yr. While playing without a limit, 2,000 yr a second is chosen from the list: the next 3 s show 3 to 8 steps (2 a second, and one under way). Pause and Play: again 3 to 8 | `set_pace` not telling the worker; `start_run` not telling it |
| a step size chosen while playing | at 2,000 yr a second, 2,000 yr from the list, with an invalid geology value in the panel: later pictures are 2,000 yr a step older, and the next 4 s show 3 to 5 steps (1 a second; the old rate would give 7 to 9) | sent only at the next Play; the steps a second not sent again; the panel's config used in place of `started_with` |
| a step size that is refused | 0 in "Other...": its message shows, the size stays | not checked |
| a message goes, a problem stays | with `status_since` 5 s back the good news is not in `places`; a refused step (`erosion.k` = 1e305, as in `test_sim_thread.cpp`) still is. Then the panel is clicked, and the pointer over the message's part that lies on the panel finds the message (`HoveredWindow`). "message/close" closes it | both alike; the panel without `NoBringToFrontOnFocus` |
| Esc closes one thing at a time | list open, problem and help shown: three Esc close them in this order | without `list_was_open` |
| H hides the controls | in 3D: "bar" and "panel" are gone, "notice" stays; H brings them back; hidden again, F1 brings them back with the help | the notice hidden too; F1 leaving `hidden` |
| the groups keep clear | at 1280 x 800, 1600 x 900 and 900 x 800, each times the display's scale, in 3D with a problem shown: bar, message and notice don't overlap and lie inside the window | the message's place from a constant |

Must not change: every other test, and what the 33 checks of today expect. Of their code only the constructor's pace, `key_step`'s argument and `click_path_field`'s limits change.

## Done when

1. `cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure`, then the same with `release` and `tsan`: all pass. ThreadSanitizer is needed because the app talks to the worker in a new way.
2. `python3 tools/python/run_beside.py build/debug/bin/landmotun --smoke` and the same with `release`: "smoke: OK, 46 checks passed".
3. `python3 tools/python/run_beside.py build/release/bin/landmotun --check-shading`: OK, unchanged.
4. `--frame-times` in release: steps a second within the scatter of `main`'s.
5. The user has looked at the app: the bar at the start size and at half the screen, the keys, a message, H and Esc, the font.

## Risks

- **A group's size is known only after it was drawn once.** For the first frame the notice may lie in the corner. If anything visibly jumps, draw the group hidden for one frame.
- **`--smoke` with the real keyboard layout.** If another layout has no plain + key, the number pad's is used; the check says which it took.
- **The larger font makes the old panel wider.** Its widths are in font sizes, so it stays whole; it is gone after UI 7.
- **A slow computer in "the pace holds the run".** The lower bounds leave room; if a sanitizer build is slower, lower them there and say so.
- **`--smoke`'s path checks** scroll the old panel, which gets lower and has larger rows. If they fail after step 7, the limits in `click_path_field` are the first place to look.

## Out of scope

- The uplift and rain button, "Processes" and everything of UI 2 to UI 8, also as empty buttons.
- Paces below 1,000 yr a second, seasons, live time.
- Saving the pace, the step size or the window's size between starts.
- Wording changes in `src/sim`; `lmcli`.
- Tidying the old panel beyond what moves out of it.

## Execute notes

Built 2026-12-25 by the `executor` in one go, before S58 was merged into this branch. Deviations, none of them to a rule:

- The clock keeps room for its longest note, "playing, 10,000 yr a second", so the bar does not change its width while a world plays.
- Only a step size that is not above 0 is refused at once. One that the creep cannot take (over 6 million years at 100 m cells) is taken, as step 4 asks, and the step it leads to is refused: the run pauses with the message.
- "Other..." opens a text field that takes commas and spaces as `years_text` writes them, and not Dear ImGui's number field, which would not take "2,500". `ControlsState` has one more member for it, `other_step`.
- The help window opens at the window's top edge, so that it does not start under the bar.
- The panel's heading over uplift and rain reads "Uplift settings".
- Two smoke checks are stronger than planned: Space is also sent while "+" has the focus, and "the pace holds the run" removes the worker's limit before the second Play, so it sees whether Play sets it. "H hides the controls" also checks that a problem's message stays.

After the build, by the main session, from the pictures of the bar: the remark on the chosen step size has the normal text colour, since the soft grey was hard to read on the blue; in a narrow window the second row stands in the middle.

S58 was merged into the branch after the build (`72a5bb5`), without conflicts in the app's code.

From `/simplify` (four reviews, 1,745 added lines), nothing that a user sees:

- One function hands a config to a run, `play_with` (`run_controls.hpp`); Play and a step size changed while playing both use it. `started_with` is set there and only there, so no longer by Step, where nothing read it.
- One function sets the status with its kind and age. `run_action` is told whether an action starts work for the worker.
- `step_action` refuses by itself while playing or while a map is made.
- The message stands above the notice wherever the two would overlap, worked out from the notice's place, and no longer from the width that counts as narrow. The result is the same at the three sizes that `--smoke` tries.
- In `--smoke` a click on a named control is a move whose place is looked up when its turn comes, and two ordinary button steps.
- Not done: `parse_number` of `lmcli` for the typed step size (this step leaves `lmcli` alone).

From the reviews (Codex, eight points; five held up):

- A run's settings go to the worker before its rate. The other way round a higher rate could wake the worker for one more step of the old length. The window for this is too short for a test in the app; the worker's test now holds a run between two steps, changes both and asks for exactly one old step.
- `SimThread::play` does nothing while an error waits for `poll`. A step size chosen in the very frame in which a step was refused would else have started the run again under the message that it is paused. This is the one change to the worker, and it has a test.
- Typed characters are kept in their order (`note_typed_key`), and "Other..." opens with every digit of the size, so that Enter alone changes nothing. Each has a `--smoke` check.
- Not changed: a message taller than the window, which takes a path of some 3,000 characters (Esc closes it, and good news goes by itself); the full stop's check on a keyboard without a full stop, which fails either way; the pace meter, which a step size changed while paused does not clear, as it is only shown while playing and Play clears it.

From the `reviewer` (seven points, all held up):

- An open list is raised every frame. A message shown for the first time would else have come in front of it, since Dear ImGui puts new windows there. While a list is open, also one of the old panel, the notice is drawn behind all windows, so an open help window can hide it that long; UI 3 makes it a button with a place of its own.
- "Other..." refuses commas that do not stand in threes, so "0,5" is no longer read as 5. `typed_years` moved to `src/session/pace.*` with a test of its own.
- A listed step size is never refused, so the message for that went.
- `--smoke` has two more checks than planned, "a step size typed in" and "an open list lies over the message", and its checks of the message and of what lies over what are in a file of their own, `smoke_place_checks.cpp`. They cannot see the notice, which is no window; that was checked on a picture (`out/ui1/pics/step.png`).
- Not noted before: `Smoke::button_step` no longer sets the event's place, which Dear ImGui takes from the moves; `path_field.cpp` uses `fixed_window`; `generate_row` uses `config_problem`.
