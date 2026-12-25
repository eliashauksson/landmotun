#include "probe_card.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/view3d.hpp"
#include "help.hpp"
#include "panels.hpp"
#include "places.hpp"
#include "session/cell_card.hpp"
#include "view_input.hpp"

namespace {

// In font sizes.
constexpr float width = 18.0f;
constexpr float least_width = 16.0f;  // where the room is narrow
constexpr float names_width = 6.5f;
constexpr float title_text = 1.15f;  // times the font's size
constexpr float pin_radius = 0.45f;
constexpr float ring_width = 0.15f;
constexpr float beside_pin = 1.3f;
constexpr float over_pin = 0.3f;  // the part of the card that is above the pin

constexpr ImVec4 pin_colour = rgb(224, 66, 54);

// The first cells of a line of sight that are not asked, and the step along the rest, in cells.
// The spot lies on the made-up ground, which can be below the cells', as in a river's bed.
constexpr double hills_from_cells = 1.5;
constexpr double hills_step_cells = 0.5;

// The drawn level between the cells' centres, bilinear, in true metres. level_at gives nearly
// the same, but works out the rivers around the place each time: 0.1 ms, for hundreds of places.
double cells_level(const lm::MapData& map, lm::WorldPoint place) {
    const lm::Field2D<double>& ground = map.elevation;
    const lm::DepressionFill& fill = map.water->fill;
    const double u = std::clamp((place.x - ground.origin_x()) / ground.dx() - 0.5, 0.0,
                                ground.nx() - 1.0);
    const double v = std::clamp((place.y - ground.origin_y()) / ground.dx() - 0.5, 0.0,
                                ground.ny() - 1.0);
    const int i = static_cast<int>(u);
    const int j = static_cast<int>(v);
    const auto level = [&](int di, int dj) {
        const int ci = std::min(i + di, ground.nx() - 1);
        const int cj = std::min(j + dj, ground.ny() - 1);
        return lm::drawn_level(ground.at(ci, cj),
                               lm::drawn_water(fill.lake_depth.at(ci, cj),
                                               fill.sea.at(ci, cj) != 0));
    };
    return std::lerp(std::lerp(level(0, 0), level(1, 0), u - i),
                     std::lerp(level(0, 1), level(1, 1), u - i), v - j);
}

// Whether the cells' ground stands between this point on the drawn ground and the eye.
bool behind_a_hill(const ViewState& views, const lm::MapData& map,
                   const lm::MapRenderer& renderer, lm::vec3 point) {
    const lm::vec3 to_eye = lm::eye_position(views.camera) - point;
    const double distance = lm::length(to_eye);
    const double highest = lm::drawn_heights(renderer, views.exaggeration).max_m;
    const lm::MapExtent shown = lm::shown_extent(renderer.extent());
    for (double s = hills_from_cells * shown.dx; s < distance; s += hills_step_cells * shown.dx) {
        const lm::vec3 at = point + (s / distance) * to_eye;
        if (at.z > highest || !lm::cell_at(shown, {at.x, at.y})) {
            return false;
        }
        if (at.z <= views.exaggeration * cells_level(map, {at.x, at.y})) {
            return true;
        }
    }
    return false;
}

struct PinPlace {
    std::optional<ImVec2> at;  // in window units; nothing behind the eye
    bool hidden = false;       // by a hill
};

PinPlace pin_place(const Pin& pin, const ViewState& views, const lm::MapData& map,
                   const lm::MapRenderer& renderer, const FrameSize& frame) {
    PinPlace place;
    std::optional<lm::vec2> pixel;
    if (views.mode == ViewMode::map_2d) {
        pixel = lm::world_to_pixel(views.flat, frame.viewport, pin.spot);
    } else {
        const lm::vec3 point{pin.spot.x, pin.spot.y,
                             drawn_height(views, map, renderer, frame.viewport, pin.spot)};
        pixel = lm::pixel_of(views.camera, frame.viewport, point);
        place.hidden = pixel && behind_a_hill(views, map, renderer, point);
    }
    if (pixel) {
        place.at = ImVec2(static_cast<float>(pixel->x / frame.pixels_per_unit_x),
                          static_cast<float>((frame.viewport.height - pixel->y) /
                                             frame.pixels_per_unit_y));
    }
    return place;
}

// Behind all windows; nothing outside the picture.
void draw_pin(Places& places, const PinPlace& pin) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    if (!pin.at || pin.at->x < 0.0f || pin.at->y < 0.0f || pin.at->x > window->Size.x ||
        pin.at->y > window->Size.y) {
        return;
    }
    const ImVec2 at = *pin.at;
    const float radius = font_sizes(pin_radius);
    const float ring = font_sizes(ring_width);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const Box box{ImVec2(at.x - radius, at.y - radius), ImVec2(at.x + radius, at.y + radius)};
    if (!pin.hidden) {
        draw->AddCircleFilled(at, radius, ImGui::GetColorU32(pin_colour));
        places.now["pin/dot"] = box;
    }
    // A thin dark edge around it keeps the ring readable on snow and sand.
    draw->AddCircle(at, radius + 0.5f * ring, IM_COL32(0, 0, 0, 150), 0, ring);
    draw->AddCircle(at, radius, IM_COL32_WHITE, 0, ring);
    places.now["pin"] = box;
}

// What the groups, the open panel, the old panel and the numbers leave free, by where they were
// drawn in the last frame.
Box free_room(const ControlsState& state) {
    const Places& places = state.places;
    Box room{ImVec2(ImGui::GetMainViewport()->WorkPos.x + place_gap(), 0.0f),
             ImVec2(free_right(state), edge_above(places, "bar"))};
    for (const char* name : {"numbers", "panel"}) {
        if (const std::optional<Box> box = last_box(places, name)) {
            room.min.x = std::max(room.min.x, box->max.x + place_gap());
        }
    }
    for (const char* name : {"colours", "legend", "top"}) {
        room.min.y = std::max(room.min.y, edge_below(places, name));
    }
    if (last_box(places, "notice")) {
        room.max.y = std::min(room.max.y, edge_above(places, "notice"));
    }
    return room;
}

ImVec2 card_corner(const Places& places, const PinPlace& pin, const Box& room,
                   float card_width) {
    const std::optional<Box> last = last_box(places, "card");
    const float height = last ? last->max.y - last->min.y : 0.0f;
    ImVec2 at = last ? last->min : room.min;  // where the spot is behind the eye
    if (pin.at) {
        const float beside = font_sizes(beside_pin);
        const bool right = pin.at->x + beside + card_width <= room.max.x;
        at = ImVec2(right ? pin.at->x + beside : pin.at->x - beside - card_width,
                    pin.at->y - over_pin * height);
    }
    return {std::clamp(at.x, room.min.x, room.max.x - card_width),
            std::max(std::min(at.y, room.max.y - height), room.min.y)};
}

}  // namespace

float least_card_width() { return font_sizes(least_width); }

float free_right(const ControlsState& state) {
    float right = right_edge();
    for (const std::optional<Box>& box :
         {last_box(state.places, "view"), open_panel_box(state)}) {
        if (box) {
            right = std::min(right, box->min.x - place_gap());
        }
    }
    return right;
}

void probe_card(ControlsState& state, const ViewState& views, const lm::MapRenderer& renderer,
                const FrameSize& frame) {
    if (!state.pin || state.hidden) {
        return;
    }
    const PinPlace pin = pin_place(*state.pin, views, state.map, renderer, frame);
    draw_pin(state.places, pin);
    const Box room = free_room(state);
    const float card_width = std::min(room.max.x - room.min.x, font_sizes(width));
    if (card_width < least_card_width()) {
        return;
    }
    const lm::CellCard card = lm::cell_card(state.map, state.pin->cell, state.pin->spot);
    begin_place("card", card_corner(state.places, pin, room, card_width),
                ImVec2(0.0f, 0.0f), card_width);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * title_text);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                           small_button_width("x") - ImGui::GetStyle().ItemSpacing.x);
    ImGui::TextUnformatted(card.title.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    explain("view", "card");
    const bool close = close_button(state.places, "card");
    state.card_shown = card.title;
    if (begin_rows("card rows", names_width)) {
        for (const auto& [name, value] : card.rows) {
            value_row(name.c_str(), value);
            state.card_shown += "; " + name + " " + value;
        }
        end_rows();
    }
    if (ImGui::Button("copy exact values")) {
        ImGui::SetClipboardText(lm::exact_values(state.map, state.pin->cell).c_str());
    }
    mark(state.places, "card/copy");
    explain("view", "copy exact values");
    end_place(state.places, "card");
    if (close) {
        state.pin.reset();
    }
}
