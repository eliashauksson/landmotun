#include "panels.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

#include "controls.hpp"
#include "forcing_panel.hpp"
#include "help.hpp"
#include "process_panel.hpp"

namespace {

// In font sizes.
constexpr float processes_width = 25.0f;
constexpr float forcing_width = 22.0f;
constexpr float help_width = 34.0f;
constexpr float help_height = 40.0f;
constexpr float least_height = 4.0f;  // in a window too low for any panel

// It scrolls, and stays behind the messages after a click in it.
constexpr ImGuiWindowFlags panel_window =
    (fixed_window & ~ImGuiWindowFlags_NoScrollbar) | ImGuiWindowFlags_NoBringToFrontOnFocus;

const char* place_name(Panel panel) {
    switch (panel) {
        case Panel::none: return "";
        case Panel::processes: return "processes";
        case Panel::help: return "help";
        case Panel::forcing: return "forcing";
    }
    return "";
}

float panel_width(Panel panel) {
    switch (panel) {
        case Panel::none:
        case Panel::processes: return processes_width;
        case Panel::help: return help_width;
        case Panel::forcing: return forcing_width;
    }
    return processes_width;
}

}  // namespace

void toggle_panel(ControlsState& state, Panel panel) {
    state.open_panel = state.open_panel == panel ? Panel::none : panel;
}

bool panel_button(const char* id, std::span<const ColouredLine> lines, bool open,
                  float text_size) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * text_size);
    const float line_height = ImGui::GetFontSize();
    float width = 0.0f;
    for (const ColouredLine& line : lines) {
        float line_width = 0.0f;
        for (const ColouredText& part : line) {
            line_width += ImGui::CalcTextSize(part.text.c_str()).x;
        }
        width = std::max(width, line_width);
    }
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    if (open) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    const bool pressed = ImGui::Button(
        id, ImVec2(width + 2.0f * pad.x,
                   line_height * static_cast<float>(lines.size()) + 2.0f * pad.y));
    if (open) {
        ImGui::PopStyleColor();
    }
    ImVec2 at = ImGui::GetItemRectMin();
    at.y += pad.y;
    for (const ColouredLine& line : lines) {
        at.x = ImGui::GetItemRectMin().x + pad.x;
        for (const ColouredText& part : line) {
            ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(part.colour),
                                                part.text.c_str());
            at.x += ImGui::CalcTextSize(part.text.c_str()).x;
        }
        at.y += line_height;
    }
    ImGui::PopFont();
    return pressed;
}

void top_buttons(ControlsState& state) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    begin_place("top",
                ImVec2(window->WorkPos.x + window->WorkSize.x - place_gap(),
                       window->WorkPos.y + place_gap()),
                ImVec2(1.0f, 0.0f));
    std::array<ColouredLine, 1> label{{{{"Processes", ImGui::GetStyleColorVec4(ImGuiCol_Text)}}}};
    if (const std::size_t changed = changed_processes(state); changed > 0) {
        label[0].push_back({", " + std::to_string(changed) + " changed", changed_colour});
    }
    if (panel_button("##processes", label, state.open_panel == Panel::processes)) {
        toggle_panel(state, Panel::processes);
    }
    mark(state.places, "top/processes");
    if (state.open_panel != Panel::processes) {  // else it would cover the panel
        explain("run", "processes");
    }
    ImGui::SameLine();
    label[0] = {{"Help", ImGui::GetStyleColorVec4(ImGuiCol_Text)}};
    if (panel_button("##help", label, state.open_panel == Panel::help)) {
        toggle_panel(state, Panel::help);
    }
    mark(state.places, "top/help");
    end_place(state.places, "top");
}

void open_panel(ControlsState& state) {
    switch (state.open_panel) {
        case Panel::none: break;
        case Panel::processes: process_panel(state); break;
        case Panel::help: help_panel(state); break;
        case Panel::forcing: forcing_panel(state); break;
    }
}

std::optional<Box> open_panel_box(const ControlsState& state) {
    const auto found = state.places.last.find(place_name(state.open_panel));
    return found == state.places.last.end() ? std::nullopt : std::optional(found->second);
}

void begin_panel(ControlsState& state, const char* name, const char* title) {
    const Panel panel = state.open_panel;
    const float font = ImGui::GetFontSize();
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const auto& last = state.places.last;
    const auto top = last.find("top");
    const float upper = (top != last.end() ? top->second.max.y : window->WorkPos.y) + place_gap();
    const float lower = edge_above(state.places, last.contains("notice") ? "notice" : "bar");
    const float room = std::max(lower - upper, least_height * font);
    const float width =
        std::min(panel_width(panel) * font, window->WorkSize.x - 2.0f * place_gap());
    const float height = std::min(room, help_height * font);
    const float right = window->WorkPos.x + window->WorkSize.x - place_gap();
    if (panel == Panel::forcing) {
        ImGui::SetNextWindowPos(ImVec2(right, lower), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    } else {
        ImGui::SetNextWindowPos(ImVec2(right, upper), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    }
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(width, panel == Panel::help ? height : 0.0f),
        ImVec2(width, panel == Panel::help ? height : room));
    ImGui::Begin(name, nullptr, panel_window);
    ImGui::TextUnformatted(title);
    const float close_width =
        ImGui::CalcTextSize("x").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - close_width);
    if (ImGui::SmallButton("x")) {
        state.open_panel = Panel::none;
    }
    mark(state.places, (std::string(name) + "/close").c_str());
    ImGui::Separator();
}

void end_panel(ControlsState& state, const char* name) {
    end_place(state.places, name);
}
