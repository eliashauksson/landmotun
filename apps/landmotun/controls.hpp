// The settings panel: the map's config, Generate, Save, Load, Export and the
// cell probe. The work itself is done by the same lm_sim and lm_io functions
// that lmcli calls.
#pragma once

#include <optional>
#include <string>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "render/map_view.hpp"
#include "sim/world.hpp"

// The map on screen. Its three parts always belong together.
struct MapData {
    lm::World world;
    lm::Field2D<double> elevation;  // world.elevation(), what the probe reads
    // The record of how the world was made, written by Save and Export: the
    // resolved config from Generate, or the text stored in a loaded snapshot.
    // Not the panel's settings, which may have been edited since.
    std::string config_text;
};

// The same calls as `lmcli generate`. config must pass lm::check_config.
MapData generate_map(const lm::Config& config);

struct ControlsState {
    lm::Config settings;  // what the panel shows and edits
    MapData map;          // must be the map last uploaded to the renderer
    std::string snapshot_path;
    std::string export_dir;
    std::optional<double> generate_seconds;  // set while the map is the generated one
    std::string status;                      // outcome of the last button
    bool status_is_error = false;
};

// Draws the panel and carries out its buttons. pointer is the world point under
// the mouse, or nothing if the mouse is not over the map. Generate and Load
// replace state.map and the renderer's map together, or, if anything fails,
// neither; they leave view alone.
void controls_panel(ControlsState& state, lm::MapRenderer& renderer, lm::View2D& view,
                    lm::ViewportPx viewport, std::optional<lm::WorldPoint> pointer);
