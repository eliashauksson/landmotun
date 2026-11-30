// The settings panel: the 2D/3D switch, the lake toggle, the map's config,
// Generate, Save, Load, Export, the screenshot button and the cell probe. The
// terrain and file work is done by the same lm_sim and lm_io functions that
// lmcli calls.
#pragma once

#include <optional>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/map_view.hpp"
#include "sim/depressions.hpp"
#include "sim/world.hpp"

// The map on screen. Its parts always belong together.
struct MapData {
    lm::World world;
    lm::Field2D<double> elevation;  // world.elevation(), what the probe reads
    // The record of how the world was made, written by Save and Export: the
    // resolved config from Generate, or the text stored in a loaded snapshot.
    // Not the panel's settings, which may have been edited since.
    std::string config_text;
    // The edges the lakes were computed with: those of the config the map was
    // generated from, or of the settings a loaded snapshot gave. Like
    // config_text, not changed by editing the panel.
    lm::BoundaryConfig boundary;
    lm::DepressionFill fill;  // of elevation, with boundary
    lm::LakeSummary lakes;    // of fill
};

// Sets map.boundary, map.fill and map.lakes from map.elevation.
void fill_map(MapData& map, const lm::BoundaryConfig& boundary);

// The same world and config text as `lmcli generate`, with the depressions
// filled. config must pass lm::check_config.
MapData generate_map(const lm::Config& config);

struct ControlsState {
    lm::Config settings;  // what the panel shows and edits
    MapData map;          // must be the map last uploaded to the renderer
    std::string snapshot_path;
    std::string export_dir;
    std::string screenshot_dir;
    // Set by the button or F12; the app takes the picture once this frame's map
    // or 3D view is drawn (save_screenshot).
    bool screenshot_requested = false;
    std::optional<double> generate_seconds;  // set while the map is the generated one
    std::string status;                      // outcome of the last button
    bool status_is_error = false;
};

enum class ViewMode { map_2d, terrain_3d };

// What is looked at, and from where. The 2D view and the 3D camera are kept
// apart, so switching does not move either.
struct ViewState {
    ViewMode mode = ViewMode::map_2d;
    lm::View2D flat;
    lm::OrbitCamera camera;
    double exaggeration = 1.0;  // 3D heights times this; 1 is true scale
    bool camera_fitted = false;  // false until camera shows the current grid
    bool has_depth = false;      // the window has a depth buffer, so 3D works
};

// The ground height under a point, or under the nearest cell for a point
// outside the map. From the double field.
double ground_height(const lm::Field2D<double>& elevation, const lm::MapExtent& extent,
                     lm::WorldPoint point);

// lm::fit_orbit for the map on screen, as drawn with this exaggeration.
lm::OrbitCamera fit_camera(const lm::Field2D<double>& elevation, const lm::MapRenderer& renderer,
                           lm::ViewportPx viewport, double exaggeration);

// Saves what is in the back buffer as a PNG in state.screenshot_dir, reports the
// outcome in state.status and clears state.screenshot_requested. Call it after
// the map or the 3D view is drawn and before ImGui is, so that the picture shows
// neither the panel nor the exaggeration notice.
void save_screenshot(ControlsState& state, const ViewState& views, lm::ViewportPx viewport);

// Draws the panel and carries out its buttons. pointer is the world point under
// the mouse, or nothing if the mouse is not over the 2D map. Generate and Load
// replace state.map and the renderer's map together, or, if anything fails,
// neither; they leave views alone.
void controls_panel(ControlsState& state, lm::MapRenderer& renderer, ViewState& views,
                    lm::ViewportPx viewport, std::optional<lm::WorldPoint> pointer);
