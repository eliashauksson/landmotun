// The New map page: the settings that make a new map, with a picture of the land it starts
// with, on a page of its own (page.hpp). It has a copy of the settings, so nothing on it touches
// the world, its run or its settings until "Create". Opened by the first tile of the page of
// worlds (worlds_page.hpp).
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

    // What lm::config_problem last said, with the settings' names, and of what: it formats and
    // parses a whole config.
    std::optional<lm::Config> asked;
    std::optional<std::string> answer;

    // As drawn last.
    std::string foot;
    bool can_create = false;
};

// Pauses the run, closes the open panel and shows the page with a copy of the settings.
void open_new_map(ControlsState& state);

// Draws the page, which has to be open, recorded as page.hpp says, with "page/settings" and
// "page/preview" in it. The preview is made again in the frame in which a value it depends on has
// changed. While the question about the world on screen stands (ask_box, replace_world.hpp), nothing
// but that and the ways back can be used.
void new_map_page(ControlsState& state, Pictures& pictures);
