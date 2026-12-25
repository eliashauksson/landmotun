#include "probe_card.hpp"

#include <algorithm>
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

struct PinPlace {
    // In window units. Nothing behind the eye, or in 3D for a spot that it leaves out (THE CUT,
    // core/view3d.hpp).
    std::optional<ImVec2> at;
    bool hidden = false;       // by a hill
};

PinPlace pin_place(const Pin& pin, const ViewState& views, const lm::MapData& map,
                   const lm::MapRenderer& renderer, const FrameSize& frame) {
    PinPlace place;
    std::optional<lm::vec2> pixel;
    if (views.mode == ViewMode::map_2d) {
        pixel = lm::world_to_pixel(views.flat, frame.viewport, pin.spot);
    } else if (lm::cell_at(lm::shown_extent(renderer.extent()), pin.spot)) {
        const lm::vec3 point{pin.spot.x, pin.spot.y,
                             drawn_height(views, map, renderer, frame.viewport, pin.spot)};
        pixel = lm::pixel_of(views.camera, frame.viewport, point);
        // Over the cells: their level is quick to look up, for hundreds of places.
        place.hidden = pixel && lm::behind_ground(
                                    views.camera, point, lm::shown_extent(renderer.extent()),
                                    lm::drawn_heights(renderer, views.exaggeration).max_m,
                                    [&](lm::WorldPoint at) {
                                        return views.exaggeration * level_at(map, 0, at);
                                    });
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
    Box room{ImVec2(left_edge(), 0.0f),
             ImVec2(free_right(state),
                    edge_above(places, last_box(places, "notice") ? "notice" : "bar"))};
    for (const char* name : {"numbers", "panel"}) {
        if (const std::optional<Box> box = last_box(places, name)) {
            room.min.x = std::max(room.min.x, box->max.x + place_gap());
        }
    }
    for (const char* name : {"colours", "legend", "top"}) {
        room.min.y = std::max(room.min.y, edge_below(places, name));
    }
    return room;
}

ImVec2 card_corner(const Places& places, const PinPlace& pin, const Box& room,
                   float card_width) {
    const std::optional<Box> last = last_box(places, "card");
    const float height = last ? last->max.y - last->min.y : 0.0f;
    ImVec2 at = last ? last->min : room.min;  // where the pin has no place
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
    // The open panel stands left of the view group.
    const std::optional<Box> panel = open_panel_box(state);
    const std::optional<Box> beside = panel ? panel : last_box(state.places, "view");
    return beside ? beside->min.x - place_gap() : right_edge();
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
    wrapped_title(card.title);
    ImGui::PopFont();
    explain("view", "card");
    const bool close = close_button(state.places, "card");
    if (begin_rows("card rows", names_width)) {
        for (const auto& [name, value] : card.rows) {
            value_row(name.c_str(), value);
        }
        end_rows();
    }
    if (ImGui::Button("copy exact values")) {
        ImGui::SetClipboardText(lm::exact_values(state.map, state.pin->cell).c_str());
    }
    mark(state.places, "card/copy");
    explain("view", "copy exact values");
    end_place(state.places, "card");
    state.card_shown = card;
    if (close) {
        state.pin.reset();
    }
}
