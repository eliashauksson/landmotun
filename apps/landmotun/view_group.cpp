#include "view_group.hpp"

#include <algorithm>
#include <array>

#include <imgui.h>

#include "controls.hpp"
#include "core/view3d.hpp"
#include "help.hpp"
#include "places.hpp"
#include "view_camera.hpp"
#include "view_input.hpp"

namespace {

constexpr float compass_size = 2.6f;  // font sizes
// In parts of the compass's radius.
constexpr float needle_length = 0.72f;
constexpr float needle_half_width = 0.2f;

constexpr ImVec4 north_colour = rgb(224, 86, 75);
constexpr ImVec4 south_colour = rgb(210, 218, 228);

constexpr std::array whole_map_lines{"whole", "map"};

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
    return pressed;
}

// Dear ImGui would not put the shorter line in the middle.
bool whole_map_button(float width) {
    const float line = ImGui::GetFontSize();
    const float pad = ImGui::GetStyle().FramePadding.y;
    const float lines = static_cast<float>(whole_map_lines.size());
    const bool pressed = ImGui::Button("##whole map", ImVec2(width, lines * line + 2.0f * pad));
    ImVec2 at = ImGui::GetItemRectMin();
    const float left = at.x;
    at.y += pad;
    for (const char* text : whole_map_lines) {
        at.x = left + 0.5f * (width - ImGui::CalcTextSize(text).x);
        ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), text);
        at.y += line;
    }
    return pressed;
}

}  // namespace

void view_group(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                lm::ViewportPx viewport, ViewDrags& drags) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const std::optional<Box> top = last_box(state.places, "top");
    begin_place("view",
                ImVec2(window->WorkPos.x + window->WorkSize.x - place_gap(),
                       (top ? top->max.y : window->WorkPos.y) + place_gap()),
                ImVec2(1.0f, 0.0f));
    const bool flat = views.mode == ViewMode::map_2d;
    const ImVec2 mode_size(std::max(small_button_width("2D"), small_button_width("3D")), 0.0f);
    constexpr float between = 1.0f;
    const float column = 2.0f * mode_size.x + between;

    ImGui::BeginDisabled(flat);
    if (compass(flat ? 0.0 : views.camera.azimuth_deg, column)) {
        north_up(views);
    }
    ImGui::EndDisabled();
    mark(state.places, "view/north");
    explain("view", "north up", "N");

    const auto mode_button = [&](const char* label, const char* place, ViewMode mode) {
        if (lit_button(label, views.mode == mode, mode_size)) {
            switch_view(views, mode, state.map, map, viewport);
            drags = {};
        }
        mark(state.places, place);
        explain("view", "2D and 3D", "V");
    };
    mode_button("2D", "view/2D", ViewMode::map_2d);
    ImGui::SameLine(0.0f, between);
    mode_button("3D", "view/3D", ViewMode::terrain_3d);

    if (whole_map_button(column)) {
        whole_map(views, state.map, map, viewport);
    }
    mark(state.places, "view/whole map");
    explain("view", "whole map", "Home");
    end_place(state.places, "view");
}
