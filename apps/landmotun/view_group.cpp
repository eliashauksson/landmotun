#include "view_group.hpp"

#include <algorithm>

#include <imgui.h>

#include "controls.hpp"
#include "core/view3d.hpp"
#include "flight_view.hpp"
#include "help.hpp"
#include "places.hpp"
#include "view_camera.hpp"

namespace {

constexpr float compass_size = 2.6f;  // font sizes
// In parts of the compass's radius.
constexpr float needle_length = 0.72f;
constexpr float needle_half_width = 0.2f;

constexpr ImVec4 north_colour = rgb(224, 86, 75);
constexpr ImVec4 south_colour = rgb(210, 218, 228);

// A round button in the middle of a column this wide, whose needle points north.
bool compass(double azimuth_deg, float column) {
    const float size = compass_size * ImGui::GetFontSize();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 0.5f * (column - size));
    const bool pressed = ImGui::InvisibleButton("##north", ImVec2(size, size));
    const float radius = 0.5f * size;
    const ImVec2 low = ImGui::GetItemRectMin();
    const ImVec2 centre(low.x + radius, low.y + radius);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddCircleFilled(centre, radius,
                          ImGui::GetColorU32(ImGui::IsItemActive()    ? ImGuiCol_ButtonActive
                                             : ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered
                                                                      : ImGuiCol_FrameBg));
    draw->AddCircle(centre, radius, ImGui::GetColorU32(ImGuiCol_Border));
    compass_needle(draw, centre, radius, azimuth_deg);
    return pressed;
}

// Chooses the plane of the flight that is about to start.
void plane_button(ControlsState& state, ViewState& views, const char* label, const char* place,
                  const lm::PlaneKind& kind, float column) {
    if (lit_button(label, views.flight.chosen == &kind, ImVec2(column, 0.0f))) {
        views.flight.chosen = &kind;
    }
    mark_explained(state.places, place, "view", "planes");
}

}  // namespace

void compass_needle(ImDrawList* draw, ImVec2 centre, float radius, double azimuth_deg) {
    const lm::vec2 north = lm::north_on_screen(azimuth_deg);
    // From the centre, along the needle and across it, on a screen with y down.
    const auto point = [&](float along, float across) {
        const float x = static_cast<float>(north.x) * radius;
        const float y = static_cast<float>(-north.y) * radius;
        return ImVec2(centre.x + along * x - across * y, centre.y + along * y + across * x);
    };
    const ImVec2 left = point(0.0f, -needle_half_width);
    const ImVec2 right = point(0.0f, needle_half_width);
    draw->AddTriangleFilled(left, point(needle_length, 0.0f), right,
                            ImGui::GetColorU32(north_colour));
    draw->AddTriangleFilled(right, point(-needle_length, 0.0f), left,
                            ImGui::GetColorU32(south_colour));
}

void view_group(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                lm::ViewportPx viewport) {
    begin_place("view", ImVec2(right_edge(), edge_below(state.places, "top")),
                ImVec2(1.0f, 0.0f));
    const bool flat = views.mode == ViewMode::map_2d;
    const ImVec2 mode_size(std::max(small_button_width("2D"), small_button_width("3D")), 0.0f);
    constexpr float between = 1.0f;
    const float column = 2.0f * mode_size.x + between;

    ImGui::BeginDisabled(flat);
    if (compass(flat ? 0.0 : views.camera.azimuth_deg, column)) {
        north_up(views, state.map, map, viewport);
    }
    ImGui::EndDisabled();
    mark_explained(state.places, "view/north", "view", "north up");

    const auto mode_button = [&](const char* label, const char* place, ViewMode mode) {
        if (lit_button(label, views.mode == mode, mode_size)) {
            switch_view(views, mode, state.map, map, viewport);
        }
        mark_explained(state.places, place, "view", "2D and 3D");
    };
    mode_button("2D", "view/2D", ViewMode::map_2d);
    ImGui::SameLine(0.0f, between);
    mode_button("3D", "view/3D", ViewMode::terrain_3d);

    if (lit_button("Fly", views.flight.phase != FlightPhase::off, ImVec2(column, 0.0f))) {
        toggle_flight_choice(state, views);
    }
    mark_explained(state.places, "view/fly", "view", "fly");
    if (before_flight(views)) {
        plane_button(state, views, "small\nplane", "view/small plane", lm::small_plane, column);
        plane_button(state, views, "jet", "view/jet", lm::jet_plane, column);
    }

    // The space puts the shorter word in the middle: every letter has the same width.
    if (ImGui::Button("whole\n map", ImVec2(column, 0.0f))) {
        whole_map(views, state.map, map, viewport);
    }
    mark_explained(state.places, "view/whole map", "view", "whole map");
    end_place(state.places, "view");
}
