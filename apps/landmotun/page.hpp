// The frame of the two pages, New map (new_map_page.hpp) and Worlds (worlds_page.hpp), which cover
// the whole window in place of the land: a header with a title and buttons, room for the
// content, and a foot at the lower edge. One is open at a time.
//
// A page calls begin_page, end_page_header, page_room, begin_foot and end_page, in this order, and
// draws its own between them. Recorded as "page", "page/header" and "page/foot".
#pragma once

#include <imgui.h>

#include "places.hpp"

struct ControlsState;

enum class Page { none, new_map, worlds };

// Opens a page in place of any other, or with Page::none goes back to the land. Drops what
// replace_world (replace_world.hpp) keeps. A page that opens pauses the run and closes the panel.
void show_page(ControlsState& state, Page page);

void begin_page(const char* title);
// The button that goes back to the land, after what else stands in the header's line, then a line.
void end_page_header(ControlsState& state, const char* close);
// From the cursor to the foot of the frame before.
ImVec2 page_room(const Places& places);
// A line, and below it the foot, this high. Returns its upper edge in the window.
float begin_foot(float height);
void end_page(ControlsState& state);
