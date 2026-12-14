// The settings panel: the 2D/3D switch, the water and drainage overlays, the run
// controls (run_controls.hpp), the map's config, Generate, Save, Load, Browse (path_field.hpp),
// Export, the screenshot button, the cell probe and the Help window (help.hpp). The
// terrain, water and file work is done by the same lm_sim and lm_io functions
// that lmcli calls, through lm_session where it runs on the worker thread.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <imgui.h>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "help.hpp"
#include "path_field.hpp"
#include "render/map_view.hpp"
#include "render/terrain_view.hpp"
#include "run_controls.hpp"
#include "settings_controls.hpp"
#include "session/map_data.hpp"
#include "session/sim_thread.hpp"

// Of text in the panel that reports something wrong.
inline constexpr ImVec4 error_colour{1.0f, 0.45f, 0.40f, 1.0f};

struct ControlsState {
    lm::Config settings;  // what the panel shows and edits
    lm::MapData map;      // must be the map last uploaded to the renderer
    std::string snapshot_path;
    PathField snapshot_field;
    std::shared_ptr<PickedFile> picked = std::make_shared<PickedFile>();
    std::string export_dir;
    std::string screenshot_dir;
    // Set by the button or F12; the app takes the picture once this frame's map
    // or 3D view is drawn (save_screenshot).
    bool screenshot_requested = false;
    HelpState help;
    std::optional<double> generate_seconds;  // set while the map is the generated one
    std::string status;                      // outcome of the last button
    bool status_is_error = false;
    RunState run;
    // Steps its own copy of the world: that of map, or one it has stepped on
    // from there and not yet shown.
    lm::SimThread sim;
};

enum class ViewMode { map_2d, terrain_3d };

// What is looked at, and from where. The 2D view and the 3D camera are kept
// apart, so switching does not move either.
struct ViewState {
    ViewMode mode = ViewMode::map_2d;
    lm::View2D flat;
    lm::OrbitCamera camera;
    double exaggeration = 2.0;  // 3D heights times this; 1 is true scale
    bool detail = true;         // whether 3D shows ground finer than the cells
    lm::DrawStats drawn;        // of the last 3D frame
    // The height of the 3D camera's target in true metres, before exaggeration,
    // taken from the ground there (seat_target). A run's pictures leave it
    // alone: a camera rising with the land would make the sea seem to sink.
    double target_level_m = 0.0;
    bool camera_fitted = false;  // false until camera shows the current grid
};

// Whether the 3D view draws the ground finer than the cells: not while a run plays, as
// every picture of it would need new tiles. The functions below take it as detail, and
// map is the map last uploaded.
bool shows_detail(const ViewState& views, const ControlsState& state);

// What that ground is made from.
lm::DetailSource detail_of(const lm::MapData& map);

// The drawn level, in true metres, of that ground on this level below 0, or of the cells
// for 0, at a point, or at the mesh's nearest for a point outside it.
double level_at(const lm::MapData& map, int floor_level, lm::WorldPoint point);

// What the panel's switch does: turns detail on or off and seats the target anew.
void switch_detail(ViewState& views, const ControlsState& state, bool on);

// Sets views.target_level_m to the drawn level of the ground under the camera's target,
// or at the mesh's nearest point for a target outside it: at the finest level there is
// with detail, else of the cells. The finest, since the target is set once and the
// coarser levels are soon gone.
void seat_target(ViewState& views, const lm::MapData& map, bool detail);

// Points the camera at the whole map as drawn with views.exaggeration
// (lm::fit_orbit), with the target on the ground, as seat_target puts it.
void fit_camera(ViewState& views, const lm::MapData& map, bool detail,
                const lm::MapRenderer& renderer, lm::ViewportPx viewport);

// How near and far the wheel takes the camera from its target, on this map as drawn
// with views.exaggeration.
lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport);

// Readies the camera for a frame: fits it if it does not yet show this grid, draws its
// target's height (views.target_level_m) with the exaggeration, and lifts it as far as
// its eye needs to stay above the ground (lm::eye_lift). That is the ground of the last
// frame's floor (views.drawn), which can be metres above the finest.
void update_camera(ViewState& views, const lm::MapData& map, bool detail,
                   const lm::MapRenderer& renderer, lm::ViewportPx viewport);

// Saves what is in the back buffer as a PNG in state.screenshot_dir, reports the
// outcome in state.status and clears state.screenshot_requested. Call it after
// the map or the 3D view is drawn and before ImGui is, so that the picture shows
// neither the panel nor the exaggeration notice.
void save_screenshot(ControlsState& state, const ViewState& views, lm::ViewportPx viewport);

// Uploads all of the map that the renderer draws.
void upload_map(lm::MapRenderer& renderer, const lm::MapData& map);

// Uploads next and only then makes it the state's map, so a throw leaves both
// as they were.
void show_map(ControlsState& state, lm::MapRenderer& renderer, lm::MapData&& next);

// Shows a failure in the panel and prints it to stderr.
void report_error(ControlsState& state, std::string message);

// Runs a button's action, whose result becomes the panel's status. What it
// throws is reported as "<name> failed: ...".
void run_action(ControlsState& state, const char* name,
                const std::function<std::string()>& action);

// What the panel's buttons do, each but Browse through run_action. Generate and Load are
// handed to the worker (apply_sim_update shows what they make). The buttons and
// `landmotun --smoke` both call these.
void generate_action(ControlsState& state);
void save_action(ControlsState& state);
void load_action(ControlsState& state);
// Opens the file dialog; take_picked_file loads what is chosen.
void browse_action(ControlsState& state);
void export_action(ControlsState& state);

// Takes what the file dialog has left: a chosen file becomes the snapshot path
// and is loaded, once no map is being made; a failure is reported. Every frame.
void take_picked_file(ControlsState& state);

// Draws the panel and carries out its buttons. pointer is the world point under
// the mouse, or nothing if the mouse is not over the 2D map. Generate and Load
// are handed to the worker; apply_sim_update shows what they make.
void controls_panel(ControlsState& state, lm::MapRenderer& renderer, ViewState& views,
                    lm::ViewportPx viewport, std::optional<lm::WorldPoint> pointer);
