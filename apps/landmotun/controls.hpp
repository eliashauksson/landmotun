// The app's state and what its buttons do. What colours the ground, the rivers and the water are
// chosen at the top left (colours.hpp). Play, step and the clock are in the bar (bar.hpp),
// outcomes in the message above it (message_box.hpp), and the processes, uplift and rain, the
// 3D look and the help in panels at the right (panels.hpp), beside the buttons that turn the
// view (view_group.hpp). A new map is made on a page of its own (new_map_page.hpp), and worlds
// are saved, opened and exported on another (worlds_page.hpp). A click on the ground pins a card
// there (probe_card.hpp), and F3 shows the technical numbers (numbers.hpp). The terrain, water and
// file work is done by the same lm_sim and lm_io functions that lmcli calls, through lm_session
// where it runs on the worker thread.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "bar.hpp"
#include "core/config.hpp"
#include "core/view2d.hpp"
#include "forcing_panel.hpp"
#include "help.hpp"
#include "new_map_page.hpp"
#include "page.hpp"
#include "panels.hpp"
#include "path_field.hpp"
#include "places.hpp"
#include "probe_card.hpp"
#include "process_panel.hpp"
#include "render/map_view.hpp"
#include "replace_world.hpp"
#include "run_controls.hpp"
#include "session/cell_card.hpp"
#include "session/map_data.hpp"
#include "session/sim_thread.hpp"
#include "view_camera.hpp"
#include "worlds_page.hpp"

// Of text that reports something wrong.
inline constexpr ImVec4 error_colour{1.0f, 0.45f, 0.40f, 1.0f};

struct ControlsState {
    // What the panel "Processes" shows and edits, the bar's step size, and what the last map was
    // made from, which the New map page begins with.
    lm::Config settings;
    lm::Config defaults;  // configs/default.toml: a process value is "changed" against it
    lm::MapData map;      // must be the map last uploaded to the renderer
    std::string worlds_dir;
    // What the world on screen is called: its file's name without .lmsnap, or nothing for a new
    // map that was not saved yet.
    std::string world_name;
    std::string snapshot_path;  // in the path field
    PathField snapshot_field;
    std::shared_ptr<PickedFile> picked = std::make_shared<PickedFile>();
    std::string export_dir;
    std::string screenshot_dir;
    // Set by "Picture" or F12; the app takes the picture once this frame's map
    // or 3D view is drawn (save_screenshot).
    bool screenshot_requested = false;
    Panel open_panel = Panel::none;
    bool help_wanted = false;  // F1 was pressed; show_wanted_help answers it
    ProcessPanelState process_panel;
    ForcingPanelState forcing_panel;
    HelpState help;
    Page open_page = Page::none;  // show_page changes it
    NewMapPage new_map;
    WorldsPage worlds;
    Question question;
    // How many steps the world on screen had when it was last saved, 0 for a loaded one; nothing
    // if it never was (world_saved). Set by name_world.
    std::optional<std::int64_t> saved_at_steps;
    std::string status;  // outcome of the last action, shown by message_box
    bool status_is_error = false;
    bool status_is_work = false;  // it says what is under way: "generating..."
    std::chrono::steady_clock::time_point status_since;  // when it was set
    // The last three outcomes, the newest at the back; without those that say what is under way.
    std::deque<std::string> messages;
    std::optional<Pin> pin;     // where the card is; of map
    bool show_numbers = false;  // F3
    Places places;
    OtherStepSize other_step;
    // What colour_group (colours.hpp) drew last: the button's name and the legend's values.
    std::string colour_shown;
    std::vector<std::string> legend_shown;
    lm::CellCard card_shown;     // what probe_card drew last
    std::string corner_text;     // what corner_button (look_panel.hpp) drew last
    bool hidden = false;         // H: all controls but the corner's text and a problem's message
    bool list_was_open = false;  // at the end of the last frame, so that Esc closed it
    RunState run;
    // Steps its own copy of the world: that of map, or one it has stepped on
    // from there and not yet shown.
    lm::SimThread sim;
};

// What the switch of the 3D look does: turns detail on or off and seats the target anew.
void switch_detail(ViewState& views, const ControlsState& state, bool on);

// Saves what is in the back buffer as a PNG in state.screenshot_dir, reports the
// outcome in state.status and clears state.screenshot_requested. Call it after
// the map or the 3D view is drawn and before ImGui is, so that the picture shows
// none of the controls.
void save_screenshot(ControlsState& state, const ViewState& views, lm::ViewportPx viewport);

// Uploads all of the map that the renderer draws.
void upload_map(lm::MapRenderer& renderer, const lm::MapData& map);

// Uploads next and only then makes it the state's map, so a throw leaves both
// as they were.
void show_map(ControlsState& state, lm::MapRenderer& renderer, lm::MapData&& next);

// Shows a failure in the message box and prints it to stderr.
void report_error(ControlsState& state, std::string message);

// Runs a button's action, whose result becomes the status (none: no message); starts_work
// if that says what is now under way. What it throws is reported as "<name> failed: ...".
void run_action(ControlsState& state, const char* name,
                const std::function<std::string()>& action, bool starts_work = false);

// What the buttons do, each but Browse through run_action. generate_action makes a map from
// state.settings ("Create" on the New map page calls it). It and a load are handed to the worker
// (apply_sim_update shows what they make). The buttons and `landmotun --smoke` both call these.
void generate_action(ControlsState& state);
// Whether the last save has the world as it is now, or it was loaded and not stepped since.
bool world_saved(const ControlsState& state);
// Whether the world on screen is neither saved nor to be had again from its settings, as one
// of 0 yr is.
bool world_would_be_lost(const ControlsState& state);
// Loads a file in place of the world on screen, asking first (replace_world.hpp).
// Nothing while a map is made.
void open_world(ControlsState& state, const std::string& path);
// "Open": the file in the path field, if there is one.
void load_action(ControlsState& state);
// Opens the file dialog; take_picked_file opens what is chosen.
void browse_action(ControlsState& state);
// To a new folder of export_dir, with the name of the saved world or, if it is not saved or
// another name is typed, the one that a save would take.
void export_action(ControlsState& state);

// Takes what the file dialog has left: a chosen file goes into the path field and is opened, once
// no map is being made; a failure is reported. Every frame.
void take_picked_file(ControlsState& state);
