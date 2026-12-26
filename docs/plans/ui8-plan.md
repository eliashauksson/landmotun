# UI 8 plan: help, all texts, the clean-up

Planned by: Claude Opus 5.6, 2026-12-25
Estimated time: building about 35 minutes, texts and pictures about 45 minutes, checks about 1 hour
Approved by user: 2026-12-25, with the draft of the whole ("work on each step after step automatically"); this file was not shown before building
Checked before building: 20 points by a fresh reader, nearly all changed the plan

## Goal

The help lists keys and mouse first, then every control and setting by topic, with its plain name first and the config key below it, and the search finds both. Keys stand in one list that the help window, the explanations at the mouse, `landmotun --help` and README agree on. All texts of the interface are read once as a whole, and the app's code is tidied after eight steps. Last step of `docs/plans/ui-refactor-draft.md` (feature 11). Picture: `docs/plans/ui/help.jpg`.

It starts from UI 7's branch. The help is a panel since UI 2. Of the config keys only `time.dt_yr` has no name after UI 6; it becomes "first step size". The app's own controls keep their label as `key`, with a `name` where the screen says something else.

## Conventions touched

- **Help:** "an entry for each setting and control" stays and gets a topic. A group is not kept a second time: the help asks `NumberSetting` for it. `--help` is written from the same list of keys.
- **A new rule that exists twice:** README's table of keys and `key_help()`, held by a test that reads README.
- **Frozen definitions, config keys, snapshot version (2), second definitions:** none changes. The help's ranges are still checked against `parse_config`.

## Approach

**One list of keys** in `src/io/settings_help.*`: the key as shown and what it does. The window draws it as its first part, `usage` prints it, README's table repeats it word for word (held by a test), and what more there is to say about a key stands below that table. `--smoke` presses each key once. A key that the app handles and the list lacks goes unnoticed; nothing can list them.

**The key at the mouse** comes from the entry too: `SettingHelp` gets `shortcut`, `explain` loses its third argument (about 13 calls today, in `bar.cpp`, `view_group.cpp`, `numbers.cpp`, `page.cpp`, `new_map_page.cpp` and `worlds_page.cpp`; `panels.cpp` takes it from its table of forms, whose field `key` goes), and a test finds each shortcut in the list of keys. Both ends of the pace then say "+ and -".

**Two texts for an entry.** `text` is what stands at the mouse, at most 150 characters (three lines at the tooltip's 24 font sizes). `more` is what else there is to know; it stands below it in the help only. Nothing that is true today is lost by the split: "Counts from the next step." and the limits of passes and substeps may stand in either, and their tests read both.

**Topics,** in this order: Keys and mouse; Running; Looking; Processes; A new map; Worlds. A topic is a line that opens and closes, all closed at first but the keys. While something is searched, the topics with a match are open and the others are not shown. Which topic an entry of a config key has follows from its table; the app's own controls:
- Running: play, step, pace, step size, first step size, uplift and rain (`forcing`), help, processes (the button);
- Looking: everything of the section "view" (the card and the numbers are there) and `run look`;
- A new map: new map, new seed, cells, more settings, default values, create, back (it closes the page of worlds too);
- Worlds: worlds, save, open, export heights, picture.

**Groups:** under Processes the five of `process_settings()`, under A new map the page's, each as a small heading, in the order of those two tables. Entries that are in neither (the seed, the edges, the page's buttons, whole numbers) stand first in the topic, without a heading.

**An entry** shows the name; beside it in soft text the unit and the range in shown units, as at the mouse (config units where the table of numbers has none); below it both texts; and for a setting the config key, "erosion.k". No default: "reset" brings it back, and README has the table.

### What was tried
Nothing new. The panel was drawn in UI 2.

### Alternatives dropped
- A picture of the screen with labels (the mockup's option B): the user chose the window.
- Writing `--help`'s other lines from the list too: they are about the command line only.
- The default beside the config key (the first draft): 9 of the 45 keys have no accessor for it.
- A test over the texts in the app's own code: `lm_tests` does not link it. The one reading of step 4 covers them.

## Steps

### 1. `src/io/settings_help.hpp`, `settings_help.cpp`
```cpp
struct KeyHelp { std::string_view keys; std::string_view does; bool mouse = false; };
std::span<const KeyHelp> key_help();   // in the order shown
std::string key_help_text();           // for --help: one line each, the columns aligned
enum class HelpTopic { running, looking, processes, new_map, worlds };
std::string_view shown_name(const SettingHelp& entry);   // name, or key where it has none
// problem with the settings' names in place of their keys: "[erosion] k must be finite" becomes
// "cut rock must be finite".
std::string with_names(std::string_view problem);
```
`SettingHelp` gets `HelpTopic topic`, `std::string_view more = {}` and `std::string_view shortcut = {}`. The table stands in the order of the topics, and within Processes and A new map in the order of their tables of numbers. Entries whose control is gone are deleted.

`with_names`: first "[section] key", then, in the same message, each key of that section that stands alone as a word and has an underscore in it. The bare `k`, `m`, `n` and `g` are left, since "m" is also a unit; no message has them today without their section. Used by `refusal` (`session/number_settings.*`), by `check_config`'s other callers in the app (`run_controls.cpp`, the foot of the New map page), and by nothing in `lmcli`, whose users write config files.

The list, in the approved picture's order (first wordings; the final ones come with step 4):

| keys | does |
|---|---|
| Space | play or pause |
| . (full stop) | take one step |
| + and - | play faster or slower |
| V | switch between 2D and 3D |
| N | turn the 3D view north |
| Home | show the whole map |
| Ctrl+S | save the world |
| F12 | save a picture without the controls |
| F1 | open or close the help |
| F3 | show or hide the numbers |
| H | hide or show the controls |
| Esc | close one thing |
| 2D: drag, wheel | move, zoom |
| 3D: drag, right drag, wheel | turn, move, zoom |
| click | pin a spot and read its values |

**README's table of keys has these rows before the build starts** (Claude puts them in with the plan's commit), so the `executor` writes no document. The keys stand there in backticks, which the test takes off.

### 2. `apps/landmotun/help.cpp`
The content as above. The search ignores upper and lower case and matches names, config keys as "section.key", both texts, topics and groups. `HelpState` gets `std::vector<const lm::SettingHelp*> shown`, the entries drawn in the last frame, for `--smoke`; each topic's line is marked "help/<topic>". "Nothing found for ..." when there is none.

### 3. `apps/landmotun/main.cpp`
`usage` is put together from its lines on options and `key_help_text()`. `explain` loses its third argument in every file that has one.

### 4. The texts, by Claude with the skill `write-docs` once steps 1 to 3 stand
Every text a user sees is written into one file, `out/ui8/texts.md`, with where it stands: names, buttons, explanations, messages, the keys. Codex reads it as a whole, once: the same thing has the same word everywhere, no config key in a sentence where a name exists, no text longer than three lines at the mouse. Named by the reader, to be put right here: "Generate failed" (`run_controls.cpp`, `sim_thread.cpp`); `map_data.cpp` is done since UI 6. Claude checks each change against what the program does. README: "Using the app" is rewritten, with all its pictures of the app retaken.

### 5. The clean-up, by Claude
`/simplify` over `apps/landmotun` and the new files of `src/session` and `src/io`, all eight steps together. Then the list of functions over 60 lines and files over 600, each split or given its reason in `STATUS.md`. Code that nothing calls any more goes (`-Wunused` does not see all: each function of `apps/landmotun/*.hpp` is searched for a caller).

### 6. Records
`docs/conventions.md`: the group "The app and the simulation thread" is read as a whole and shortened. `STATUS.md`, `HISTORY.md`, `IMPLEMENTATION.md` (the refactor done), `docs/plans/ui-refactor-draft.md` (what came out differently).

## Numerics
None.

## Tests

| # | Test, input | Expected, source | Broken on purpose by |
|---|---|---|---|
| 1 | `test_settings_help.cpp`: every entry | a config key has a name; `shown_name` differs within a topic; `text` at most 150 characters; a shortcut is one of `key_help()`'s; the ranges against `parse_config` as before | a name taken twice; a text of 151; a shortcut "F2" |
| 2 | the order of the table | topics in the order of the enum, each in one piece; the 20 of Processes in the order of `process_settings()`, the page's numbers in the order of theirs | two entries exchanged, across topics and within one |
| 3 | `README.md`'s table of keys against `key_help()` | the same rows, both columns, in the same order | a word changed in README |
| 4 | `key_help_text()` | each row's `keys` and `does` once on one line, no line over 80 characters | the mouse's rows left out |
| 5 | the help table and `key_help()`: none of "locked", "Apply", "Generate", "(?)", "overlay" or "panel's section" | none found | one put back |
| 6 | `with_names`: "[erosion] gravel_scale_m needs k_sediment above 0: rivers would never take the gravel away"; "[erosion] k must be finite"; "no key here, 5 m" | "gravel shield needs cut sediment above 0: rivers ..." (the names as they stand in the table); "cut rock must be finite"; unchanged | a plain replacement of "k", which would also hit `k_sediment` |

`tests/test_process_settings.cpp` pins the two messages of row 6 in their old wording today; both change to the new one. The tests on "Counts from the next step." (20 entries) and on the limits of passes and substeps read `text` and `more`.

`landmotun --smoke`, 2 new checks:

| Check | Passes when | Broken on purpose by |
|---|---|---|
| the help's search | "erosion.channel_area" finds exactly that one entry; its name in small and in capital letters finds it too and not "north up"; "zzz" says that nothing is found; emptied, the keys are first and the other topics closed | matching the names only; minding upper and lower case |
| every key once | a table in the check with a line for each row of `key_help()` that is not the mouse's: what must hold before (3D and turned away for N, Help open for Esc), the key, and what has changed after. A row without a line there fails | a row "F2" put in the list; H not handled |

## Done when

1. `debug`, `release` and `tsan`: configure, build, `ctest`, all pass; the same from a clean checkout.
2. `--smoke` in debug and release: OK, with 2 checks more than UI 7.
3. `--check-shading`: OK. If the clean-up touches drawing code, `--frame-times` before and after it on the same map, within 0.5 ms in each median.
4. With Help and all its topics open in 3D on the default map, F3 shows 16.7 ms a frame as without it (Claude, by eye: `--frame-times` leaves out the controls).
5. No function over 60 lines and no file over 600 in `apps/landmotun` without its reason in `STATUS.md`.

## Risks

- **Codex's limit.** One reading of all texts; if the limit is reached, Claude does it.
- **A clean-up that changes something.** `/simplify` comes before the reviews, and the pictures of step 4 are taken again after it and compared.

## Out of scope

- German or other languages.
- A tour for the first start.

## Execute notes

**Built** 2026-12-26 on `step/ui8-help`, on top of UI 7: steps 1 to 3 by the `executor`, the texts and the clean-up by Claude. The `executor`'s report names these deviations:
- The check of the New map page's other buttons expects the foot to begin with "cut rock must be", where it was "[erosion] k". It follows from step 1: a problem names a setting as the app does.
- The message of a Play or Step that a wrong setting stops doesn't begin with "settings: " any more.
- The search is a plain search for the words as typed, not Dear ImGui's filter, in which a comma and a minus have a meaning.
- The numbers of a new map that are shown both at first and behind "more settings" stand once in the help, each under its group.
- At the mouse, the config key stays, and the shortcut stands only there.
- A test that asked for the words "locked while playing" and "Apply" is replaced by one that asks for every name and length.

**The texts** (step 4): Codex wrote them from one list of all entries, messages and README parts. Claude corrected ten statements against the code before they went in, and put facts back into the README that had been lost. An error now says what was being tried ("Making the new map failed: ..."), an opened world says at which edges water leaves, and entries in the help have a thin line between them. Three texts were changed again after the pictures, because Dear ImGui breaks a line after an opening quotation mark.

**The clean-up** (step 5), from two readings of all eight steps' code:
- The app: one function each for a control with its explanation, a button in another colour, a config key's name, the world's age and the room beside the panels; colours and coloured text in `places.*`; the tour of the files stands only in `main.cpp`; a question that waits is an empty function or not.
- The window checks: 100 now, where "Done when" has 2 more than UI 7's 94. Five that later ones covered went (F1, F12, V twice, a process while playing), nine did two things and are two each, and the wheel's have a file of their own. `path_field` no longer keeps the entries' places for them. One old question proved nothing (F12 on the New map page) and now counts files.
- Not taken: a type of its own for the status and its colour, other names for some places, and another order of two tables, which a test pins.

**After the reviews:** `/code-review medium` found no important issues. Codex (eight points, seven taken):
- The help says of "cut rock" and "cut sediment" that their unit is m^(1 - 2m) per year. Beside the name stands "/yr", which holds only at m = 0.5.
- "reset" and "all defaults" have entries, shown at the mouse too. `settings_help.hpp` names all that has none.
- A topic's groups keep their order while something is searched.
- Four checks were too weak: "Counts from the next step." is asked of each process and not counted, the words that are gone are looked for in the keys' own column too, a line of `--help` has nothing but spaces between its two columns, and all six topics have to be there when nothing is searched. "how fast" is one more search, for the groups' order. Each was seen to fail.
- Not taken: units and ranges in the search. Step 2 lists what it matches, and "m" or "2" would find nearly everything.

The `reviewer` found no bug. Of its four points the entry in `HISTORY.md` was to be written last anyway, and three are taken:
- The window checks search by the longer text, topic, group and key as well, and a new one opens and closes a topic (101 checks).
- When the settings saved with a world can't be used, the message says so in plain words, names a setting as the screen does, and no longer lists the config's tables.
- `--help` says "map config" as the README does, and the help calls the card's button x as it looks.

**Speed** ("Done when" 4): F3 shows 16.7 ms a frame in 3D on the default map without a panel, with Help and all six topics open, during a search that finds most entries, and with the 3D look open.

**Last run,** from a clean checkout of e4ccb17: 853 tests in `debug`, `release` and `tsan`, 101 window checks in `debug` and `release`, `--check-shading`.
