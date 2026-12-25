// The New map page: the settings that make a new map, with a picture of the land it starts
// with, in place of the land on screen. It has a copy of the settings, so nothing on it touches
// the world, its run or its settings until "Create". Opened at the top right
// (panels.hpp).
#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>

#include "core/config.hpp"
#include "number_field.hpp"
#include "session/map_preview.hpp"

struct ControlsState;
class Pictures;

struct NewMapPage {
    bool open = false;
    bool more = false;  // the settings behind "more settings" are shown
    // Of it only the tables of a new map count (lm::with_new_map). Every number in it is
    // allowed; all four edges can be closed.
    lm::Config config;
    std::map<std::string, NumberField> fields;  // by "<section>.<key>"
    // The cells that the buttons for detail started from and gave last. The next one starts from
    // there too, so that the rounding does not add up and change the map's shape.
    std::array<int, 2> cells_from{};
    std::array<int, 2> cells_given{};

    std::optional<lm::MapPreview> shown;  // the last that could be made
    float shape = 1.0f;                   // the height of its map over the width
    // What was last asked for.
    lm::MapConfig previewed_map;
    lm::TerrainConfig previewed_terrain;
    std::string preview_problem;  // why the last one could not be made

    // What lm::config_problem last said, and of what: it formats and parses a whole config.
    std::optional<lm::Config> asked;
    std::optional<std::string> answer;

    // As drawn last.
    std::string foot;
    bool can_create = false;
};

// Pauses the run, closes the open panel and shows the page with a copy of the settings.
void open_new_map(ControlsState& state);

// Draws the page, which has to be open, over the whole window, recorded as "page", with
// "page/header", "page/settings", "page/preview" and "page/foot" in it. The preview is made
// again in the frame in which a value it depends on has changed.
void new_map_page(ControlsState& state, Pictures& pictures);

// Whether the world on screen is neither saved nor to be had again from its settings, as one
// of 0 yr is.
bool world_would_be_lost(const ControlsState& state);
