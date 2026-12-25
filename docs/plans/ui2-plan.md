# UI 2 plan: changing a running world

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 50 minutes, checks about 1 hour 15 minutes (as UI 1)
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 22 points by a fresh reader, 20 changed the plan

## Goal

Uplift, rain and the 20 values of the five processes can be changed while the world runs, and count from the next step. Uplift and rain sit behind one button in the bar, the processes in a panel "Processes" opened at the top right. It is the second of the eight steps of `docs/plans/ui-refactor-draft.md` (features 3 and 9, and "one panel at a time" of 13). Pictures: `docs/plans/ui/uplift.jpg`, `screen.jpg`, `help.jpg`.

It starts from `step/ui1-bar`. The names used here (`Places`, `begin_place`, `mark`, `explain`, `set_step_size`, `play_with`, `config_problem`, `started_with`, `checked_run_config`, `forcing_section`, `plain_words`) are UI 1's.

## Conventions touched

- **Frozen definitions, config keys, file formats, snapshot version (2), second definitions, rules that exist twice:** none changes.
- **The forcing is world state,** changed only by queued commands. That stays; the text names "Apply uplift" and "Apply rain", which go.
- **Config keys** name the app's panel (`settings_section`): the five process tables move to the new panel.
- **Help and `--smoke`:** an entry and a check for each new control.
- **The simulation thread's rules** stay. `play` while playing is used as in UI 1.

## Approach

**One table of the 20 process values** in `src/session/`, where `ctest` reaches it: which config value each is, its group, its unit on screen and its slider. The panel draws from it, the tests check it against `format_config` and the help entries.

**What is sent.** While playing, a change goes into a copy of the config the run was started with (`started_with`); only the 20 values are copied from the panel. So a wrong geology value in the old panel can neither block a change nor get into the run's record. While paused, a change stays in the panel's settings until Play or Step. In both cases the same check decides whether a value is allowed: the default config with the panel's 20 values must pass `lm::check_config`.

**When.** A slider counts when it is let go, a number on Enter or on leaving the field. While it is dragged only the shown number moves.

**Changed** means different from `configs/default.toml`, read once at the start.

**Forcing.** The panel shows the world's own values. A new value is queued with `SimThread::set_forcing_now` and shown in yellow with the old one until a picture has it.

### What was tried

UI 1's trial drew this panel and the group at the top right with Dear ImGui at three window sizes (`out/ui-refactor/trial/trial.cpp`). `SimThread::play` while playing is held by UI 1's test 1. Two things were not tried. Help and uplift and rain were never drawn as panels: Help's list is a child window that takes the space left, which in a window that sizes itself to its content would be next to nothing, so Help gets a set height. And the sliders are this plan's own, not Dear ImGui's logarithmic one; tests 6 and the slider check hold them.

### Alternatives dropped

- Sending every value while a slider is dragged: each call of `set_forcing_now` queues a command, and each new config text is copied into the world's record.
- "Changed" against the values a file was loaded with: a world loaded with odd values would then look untouched.
- ImGui's own logarithmic slider: its place for 0 depends on the number of digits shown.

## Steps

### 1. `src/session/process_settings.hpp`, `.cpp` (new)

```cpp
namespace lm {
struct SliderRange { double lo; double hi; bool logarithmic; };  // in shown units

struct ProcessSetting {
    std::string_view section;  // as in settings_help
    std::string_view key;
    std::string_view group;    // "Rivers", "Valley floors", "Hillsides", "Landslides", "Deltas"
    std::string_view unit;     // on screen
    double times = 1.0;        // config value = shown * times / per
    double per = 1.0;
    double& (*value)(Config&);
    std::optional<SliderRange> slider;  // the main value of its group
};
std::span<const ProcessSetting> process_settings();  // 20, by group, the main one first

double shown_value(const ProcessSetting& setting, const Config& config);
// Sets it, and with one valley floor rate the other: 0 for 0, and from 0 the default's.
void set_shown_value(const ProcessSetting& setting, Config& config, double shown,
                     const Config& defaults);
bool is_changed(const ProcessSetting& setting, const Config& config, const Config& defaults);
Config with_processes(const Config& base, const Config& from);  // the five tables of from

// 0 to 100. Logarithmic: 0 is the value 0, and 3 to 100 is lo to hi.
double slider_place(const SliderRange& range, double shown);
double slider_value(const SliderRange& range, double place);  // logarithmic: 2 digits, 0 below 1.5,
                                                             // lo from there to 3
// slider_place of a value outside the range is the nearer end.

// Why a value cannot be taken, or nothing. Outside the range of its help entry (settings_help):
// "must be 0 to 100", in shown units. Inside it: what check_config says of the whole config, as
// for two values that don't go together.
std::optional<std::string> refusal(const ProcessSetting& setting, const Config& config);
}
```

| Group | Main value, name on screen, unit, slider | More (name, unit) |
|---|---|---|
| Rivers | `erosion.k` cut rock, /yr, 1e-6 to 1e-4 log | `k_sediment` cut sediment, /yr; `m` power of drainage area; `n` power of slope; `g` drop load on rock; `g_sediment` drop load on sediment; `gravel_scale_m` gravel shield, m; `channel_area_m2` a river starts at, km² (times 1e6) |
| Valley floors | `valley_floors.soft_rate_per_yr` wear soft walls, /yr, 1e-11 to 1e-9 log | `hard_rate_per_yr` wear hard walls, /yr; `belt_depths` widest, in river depths |
| Hillsides | `hillslope.diffusivity_m2_per_yr` soil creeps downhill, m²/yr, 0.001 to 10 log | none |
| Landslides | `landslides.sediment_slope` steepest sediment, 0.1 to 10 log | `soft_rock_slope` steepest soft rock; `hard_rock_slope` steepest hard rock |
| Deltas | `delta.kept_share` sediment that stays, % (per 100), 0 to 100 linear, whole numbers | `topset_slope` slope of the top; `foreset_slope` slope of the front; `roughness` unevenness; `lake_topset_slope` slope in lakes |

The three landslide slopes show their angle in place of a unit: `atan(slope)` in whole degrees, "off" for `sediment_slope` 0.

### 2. `src/io/settings_help.hpp`, `.cpp`
- `SettingHelp` gets `std::string_view name = {};` as its last member, so that entries without one need no change. The 20 process values, the uplift rate and the rain get the names above ("uplift", "rain").
- "Used by Play and Step; locked while playing." becomes "Counts from the next step." in the 20 texts. The texts of `rate_m_per_yr`, `rain_m_per_yr` and `fade_inland_m`, which name an Apply button today, no longer do; the first two say that these are a new map's values and that the bar changes the world on screen. "Apply uplift" and "Apply rain" go; "forcing" ("uplift and rain") and "processes" come. The help window shows an entry's name first and the key below it, and its search finds both. An explanation at the mouse gives the range in shown units, as `refusal` does. First wordings by the builder, final ones through the skill `write-docs`.

### 3. `apps/landmotun/panels.hpp`, `panels.cpp` (new)

```cpp
enum class Panel { none, processes, help, forcing };
void toggle_panel(ControlsState& state, Panel panel);  // opens it in place of any other, or closes it
void top_buttons(ControlsState& state);                // "Processes" and "Help", at the top right
// The place of the open panel, its right edge at the window's gap. Its lower limit is place_gap()
// above the corner notice if one was drawn, else above the bar (edge_above). Processes and Help
// hang below the top buttons, uplift and rain stands on the lower limit. Never higher than the
// room between; they scroll. Widths: Processes 25, uplift and rain 22, Help 34 font sizes. Help is
// as high as the room, at most 40 font sizes; the others are as high as their content.
void begin_panel(ControlsState& state, const char* name, const char* title);  // with an x
void end_panel(ControlsState& state, const char* name);
```
- `ControlsState` gets `Panel open_panel = Panel::none;`, `lm::Config defaults;` (read in `run()` from `configs/default.toml`, a failure there ends the start as for `--config`). `HelpState::open` goes.
- The button "Processes" says ", 3 changed" in yellow when values differ from the defaults.
- The panel's window flags are those of `fixed_window` but with a scroll bar, and with `NoBringToFrontOnFocus`, so that a message stays in front after a click in the panel.
- While a map is made (`busy`) the content of Processes and of uplift and rain is off, as today.
- The help window becomes a panel of this kind (`help_window` draws only its content). The old panel's button "Help" goes. F1 toggles it, but while the controls are hidden it always ends with the help open, as today; Esc closes the open panel, after a list and a message.

### 4. `apps/landmotun/process_panel.hpp`, `process_panel.cpp` (new)

`void process_panel(ControlsState& state);`
- A row for each group: its name, the main value's name, a button "7 more" or "fewer", below it the slider, the number, its unit and "reset" when changed. The others are name and number in one line. A changed value's number is yellow; so is "7 more" while one it hides is changed.
- The foot says "Changes count from the next step." and has "all defaults" when something is changed.
- A value that is refused stays in its field with a red border, and `refusal` stands below it. The settings keep the old one. A "reset" that is refused (gravel shield to 1 m while cut sediment is 0) does the same. "reset" copies the default's double, not the shown number.

`void change_processes(ControlsState& state, const lm::Config& next)`: takes the 20 values of `next` into `state.settings`; while playing it also gives `with_processes(*state.run.started_with, next)` to UI 1's `play_with` (`run_controls.hpp`), the one place that hands a run a config and keeps it as `started_with`. Whether a value is allowed is asked of UI 1's `config_problem`.

### 5. `apps/landmotun/forcing_panel.hpp`, `forcing_panel.cpp` (new)

`void forcing_button(ControlsState& state);` in the bar, at its right end: two small lines, "uplift 1 mm/yr" and "rain 1 m/yr". `void forcing_panel(ControlsState& state);`
- Uplift in mm/yr with a slider over 0, 0.1, 0.2, 0.5, 1, 2, 5, 10; rain in m/yr over 0, 0.1, 0.2, 0.5, 1, 2, 5. The slider moves in these stops; the number takes any value from 0. For a value between two stops the grab stands at the nearer one. A refused value (below 0, or no number) stays in its field with a red border and the reason below, as under Processes; nothing is queued.
- Below each: "How fast the land rises. More gives higher, steeper mountains; at 0 the land only wears down." and "How wide rivers and valley floors get. More rain does not make rivers cut faster yet."
- `RunState` gets `std::optional<double> waiting_uplift, waiting_rain;` in the world's units. `void change_forcing(ControlsState&, lm::CommandKind, double value)` queues a value that differs from the one waiting, else from the world's, and sets it. It is dropped when a picture's world has the value and nothing is pending any more, and by a new map. While one waits, the button's line and the number are yellow and the explanation gives way to "from the next step, now 1 mm/yr".

### 6. `apps/landmotun/run_controls.*`, `settings_controls.*`, `controls.cpp`, `bar.cpp`, `message_box.cpp`, `main.cpp`, `view_input.cpp`
- `forcing_section` goes; its line of times in ms moves to the end of the old panel's view section until UI 5.
- `process_rows` and `run_locked` go. The heading "Uplift settings" becomes "Uplift of a new map".
- `plain_words` (`src/session/messages.cpp`): "or lower g and g_sediment" becomes `or a lower "drop load" under Processes`, "a lower diffusivity_m2_per_yr" becomes "less soil creep under Processes".
- The message lies left of an open panel, in the middle of what is free. Where less than 25 font sizes are free, it lies above the notice, over the panel.
- While hidden (H) no panel is drawn; it is open again afterwards.

### 7. `apps/landmotun/smoke_panel_checks.cpp` (new) and the other smoke files
The checks below. `controls().help.open` becomes `open_panel == Panel::help`.

### 8. Documents and pictures (by Claude after the build)
README ("Changing a world", controls, configuration), `docs/conventions.md` (the texts named above), `docs/images/app-3d.jpg`, `STATUS.md` (line on "Play and Step are refused if any panel section is invalid": now only for what Play reads from the old panel).

## Numerics

Nothing in `src/sim` changes. A process value changed during a run must give, bit for bit, the world that `lm::run` gives with the same changes at the same steps (test 1).

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_sim_thread.cpp`: `check-64`, held after its first step by a limit of 1e-300 steps a second, as UI 1's test "play again while playing" does; `play` with `k` and `diffusivity` doubled; limit off; stop after at least 3 more, n in all | the world of `lm::run` with 1 step and then n - 1, bit for bit; the picture's `config_text` has the new `k` | keeping the old processes when `play` is called again |
| 1b | the same, with `set_forcing_now` (twice the uplift, 2.5 m of rain) in place of `play` | the world of `lm::run` with both commands at the time after step 1, bit for bit | dropping a command |
| 2 | `test_process_settings.cpp`: set each of the 20 to another allowed value | `format_config` differs from the default's in the one line of that key (for a floor rate from 0, two). Source: `format_config`, written apart from this table | two entries with each other's accessor |
| 3 | the table against `settings_help()` | the same 20 keys in the five sections; each has a name; five main values with sliders | leaving one out |
| 4 | floor rates, as (soft, hard): soft to 0; from (0, 0) soft to 2e-10; hard to 0; from (0, 0) hard to 2e-10 | (0, 0); (2e-10, 1.2e-10); (0, 0); (3e-10, 2e-10), the other one being the default's; each passes `check_config` | without the pair rule `check_config` refuses |
| 5 | `with_processes`: a base with `hard_fraction` 2 and `dt_yr` 500 | keeps both; has the five tables of the other | returning `from` |
| 6 | `slider_place` and `slider_value` for 1e-6 to 1e-4 | 0 at 0; 1e-6 at 3; 1e-4 at 100; 1e-5 at 51.5; place 1 gives 0, place 2 gives 1e-6; 1e-3 stands at 100. Linear: 35 at 35. By hand | without the gap for 0 |
| 7 | units: `kept_share` 0.35, `channel_area_m2` 50000 | 35 %, 0.05 km²; set back they are exactly 0.35 and 50000 | multiplying by 0.01 (gives 0.35000000000000003) |
| 8 | `is_changed` of a default config; for each of the 20 after another value, then after copying the default back | none; that one (a floor rate: maybe both); none | comparing with 0 |
| 8b | `refusal`: kept share 150 %; river area -1 km²; `k_sediment` 0 with gravel at 1 m; a default | "must be 0 to 100"; its range in km²; `check_config`'s own text; nothing | the range in the config's units |
| 9 | `test_messages.cpp`, `test_settings_help.cpp` | the new texts and entries; "locked while playing", "Apply uplift" and "Apply rain" stand nowhere | leaving one text |

`landmotun --smoke`, 9 new checks:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| one panel at a time | "Processes", "Help" and the bar's button each open their panel and close the one before; the same button, its x and Esc close it | the same button leaving its panel open |
| a process changed while playing | a number typed in "cut rock": a later picture's config text has it, the run goes on, "Processes, 1 changed" | sent only at the next Play |
| a wrong value elsewhere does no harm | the same with `hard_fraction` 2 in the old panel | sending the panel's whole config |
| a process value that is refused | 9 in "power of slope": the value stays 1, the reason shows, the run goes on | not checked |
| reset | "reset" and "all defaults" bring the defaults back, also into the run | only the shown number |
| uplift and rain while playing | uplift 2 mm/yr typed: waiting first, then `world.forcing` has 0.002 and the old rain, and nothing waits; then rain 3 m/yr: 3 and still 0.002 | `waiting_uplift` never cleared; the value sent in mm |
| a slider counts when let go | dragging "soil creeps downhill": nothing is sent while the button is held, one change after | sent on every move |
| F1 while hidden | with the help open, H and then F1: controls and help are there | a plain toggle |
| the groups keep clear with a panel open | UI 1's check, for each of the three panels, at the three sizes: all inside the window, bar, notice, top buttons and panel apart, in 2D without a notice too; the message off the panel, but over it with Help at 900 x 800 | the panel's height without a limit |

Must not change: every other test, and what the earlier checks expect, but for the two advice texts and `help.open`.

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass.
2. `--smoke` in debug and release: OK, 54 checks (45 in UI 1).
3. `--check-shading`: OK, unchanged.

## Risks

- **The panel is taller than a low window.** It scrolls; the last check holds it.
- **A refused step after a change.** The run pauses, the message names the setting, and the value stays yellow, so that it can be found.
- **A change queued twice.** `set_forcing_now` appends; the last one counts at the same step (`CommandQueue`), so a quick second change is right.
- **`started_with` and the panel drift apart** if something else changes `state.settings` while playing. Loading and generating both stop the run first.

## Out of scope

- The New map page: the starting uplift, rain and the rest stay in the old panel.
- Forces of later milestones, also as grey rows.
- A record of what was changed when (M5).
- Plain names for the other settings (UI 6 and UI 8).

## Execute notes

Built 2026-12-25 by the `executor`, with one power-off of the laptop in between. As built:

- `number_field.hpp` and `.cpp` hold the field that keeps a refused text and the "let go" rule of the sliders, for both panels.
- `process_settings.hpp` also has `find_process_setting`, `set_to_default`, `allowed_values` and `unit_text`.
- The explanation of a panel's button does not show while its panel is open, which it would cover. A panel forgets a refused value when it is closed or hidden.
- UI 1 had 46 window checks, not 45, so there are 55. "An open list lies over the message" now uses the pace list, since the wider bar moved the step sizes' list away from the message.
- The help on the two floor rates says that a 0 for one sets the other to 0 too.

From `/simplify` (four readings, about 1,950 added lines):

- `order_windows` (`places.cpp`) says once what lies over what. The flag `NoBringToFrontOnFocus` and three calls that raised or lowered single windows went.
- The panels come from one table in `panels.cpp`; `begin_panel` and `end_panel` are no longer called by the panels. `panel_button` opens, marks and explains.
- `change_run` (`run_controls.hpp`) is the one way to change a running world's settings, for the step size and the processes. It asks `config_problem`, which now stands beside `check_config`. `change_processes` returns why a run cannot take the values.
- `core/number_text.*` has `number_text`, `typed_number` (UI 1's `typed_years`) and `two_digits`, which now goes by the digits and rounds an exact tie to the even one. A reason below a field now writes "1e-6" like the field.
- "Help" got an explanation of its own.
- Left for UI 6, whose page is the next user: one shared row of slider, number, unit and reason, and handing the unit and range to `explain` in place of its look-up.

From the code reviews (Codex ten points, five of them fixed; `/code-review` one, which cannot happen today):

- F1 lost a number that was still being typed. It now takes the field's focus away first, and the help opens once the panels are drawn (`show_wanted_help`).
- A value changed in the same frame as Pause could have played on, since `playing` was still that of the last picture. Pause sets it at once.
- A refused text stays as it was typed, not rounded to ten digits.
- A click on the grab of the uplift or rain slider chooses its stop when the value lies beside it, such as 1.1.
- Found by the new window check: the panel "Uplift and rain" changed its height when a value began or stopped waiting, so its sliders moved under the mouse. Both texts now take the same room.
- One more window check, "what was typed or dragged is not lost", which makes 56.
- Not changed: a panel keeps at least 4 font sizes of height in a window too low for any; the check of the list over the message uses one of the two lists, which share their code; the slider's check does not count how often the run is handed the same value; the button's number of changes is not read from the picture; the two values in "Uplift and rain" have their explanation below them and none at the mouse.
- The review's slider case (a refused value of a main slider would lose its reason): no value of a main slider can be refused, as only cut sediment and the two floor rates can clash with another value.

`tools/codex-review.sh` takes `REVIEW_BASE`, the branch of the step below, so that Codex reads one step and not all since `main`. It has 7 checks of its own in `tools/codex-review-test.sh`.

From the `reviewer` (nine points, seven of them acted on):

- Some values are refused only beside another one: cut sediment 0 beside a gravel shield. When that other value changes, a refusal that no longer holds is forgotten (`drop_outdated_refusals`); before, its reason stayed and the same value could not be entered again. A loaded world's settings forget all refusals (its second look; no check of its own).
- A value changed in the frame in which Space starts a run now reaches that run: `play_with` notes at once that it plays, as Pause does.
- The two explanations in "Uplift and rain" and the two pieces of advice on refused steps have the wording that came from Codex and Claude's corrections, not the plan's.
- `docs/plans/ui-refactor-draft.md` changed on this branch because the user asked, during this step, for the ground's colours in 3D.
- Not changed: the two points on the slider's check and the list's check above.
