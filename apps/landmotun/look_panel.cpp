#include "look_panel.hpp"

#include <array>
#include <cmath>
#include <initializer_list>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "help.hpp"
#include "panels.hpp"
#include "places.hpp"
#include "session/messages.hpp"
#include "view_camera.hpp"

namespace {

constexpr double min_exaggeration = 1.0;
constexpr double max_exaggeration = 20.0;

// AlwaysClamp also limits a value typed in (Ctrl+click on the slider). ImGui
// rounds a dragged value to the shown decimal but not a typed one, so that is
// done here: a value shown as 1.0 is exactly 1.
void heights_rows(Places& places, double& exaggeration) {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Heights %.3gx", exaggeration);
    explain("view", "vertical exaggeration");
    at_right_end(small_button_width("true scale"));
    ImGui::BeginDisabled(exaggeration == 1.0);
    if (ImGui::Button("true scale")) {
        exaggeration = 1.0;
    }
    ImGui::EndDisabled();
    mark(places, "look/true scale");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::SliderScalar("##heights", ImGuiDataType_Double, &exaggeration, &min_exaggeration,
                        &max_exaggeration, "%.1fx",
                        ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    mark(places, "look/heights");
    explain("view", "vertical exaggeration");
    exaggeration = std::round(exaggeration * 10.0) / 10.0;
}

void river_width_rows(Places& places, lm::Look& look) {
    constexpr float between = 1.0f;
    ImGui::TextUnformatted("River width");
    explain("view", "look");
    const ImVec2 half(0.5f * (ImGui::GetContentRegionAvail().x - between), 0.0f);
    const auto choice = [&](const char* label, const char* place, lm::Look value) {
        if (lit_button(label, look == value, half)) {
            look = value;
        }
        mark(places, place);
        explain("view", "look");
    };
    choice("true", "look/true width", lm::Look::accurate);
    ImGui::SameLine(0.0f, between);
    choice("wider from afar", "look/wider", lm::Look::scenic);
}

void detail_rows(ControlsState& state, ViewState& views) {
    if (bool detail = views.detail; ImGui::Checkbox("Detail between cells", &detail)) {
        switch_detail(views, state, detail);
    }
    mark(state.places, "look/detail");
    explain("view", "detail");
    ImGui::PushTextWrapPos(0.0f);  // at the window's edge
    ImGui::TextDisabled("Made-up ground below %s m, seen close up. Off is fastest while playing.",
                        lm::number_text(state.map.elevation.dx()).c_str());
    ImGui::PopTextWrapPos();
}

// Without a window, behind all of them, with a dark edge that keeps it readable on any ground.
void text_alone(Places& places, const char* text, ImVec2 low_right) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 at(low_right.x - size.x, low_right.y - size.y);
    const float edge = std::round(ImGui::GetStyle().FontScaleDpi);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    for (const float x : {-edge, 0.0f, edge}) {
        for (const float y : {-edge, 0.0f, edge}) {
            draw->AddText(ImVec2(at.x + x, at.y + y), IM_COL32(0, 0, 0, 200), text);
        }
    }
    draw->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), text);
    places.now["notice"] = {at, low_right};
}

}  // namespace

void corner_button(ControlsState& state, const ViewState& views) {
    if (views.mode != ViewMode::terrain_3d) {
        state.corner_text.clear();
        return;
    }
    state.corner_text = lm::scale_text(views.exaggeration, views.drawn.rivers);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const ImVec2 low_right(window->WorkPos.x + window->WorkSize.x - place_gap(),
                           edge_above(state.places, "bar"));
    if (state.hidden) {
        text_alone(state.places, state.corner_text.c_str(), low_right);
        return;
    }
    begin_place("notice", low_right, ImVec2(1.0f, 1.0f));
    const std::array<ColouredLine, 1> label{
        {{{state.corner_text, ImGui::GetStyleColorVec4(ImGuiCol_Text)}}}};
    panel_button(state, Panel::look, "notice/look", label);
    end_place(state.places, "notice");
}

void look_panel(ControlsState& state, ViewState& views) {
    heights_rows(state.places, views.exaggeration);
    river_width_rows(state.places, views.look);
    detail_rows(state, views);
}
