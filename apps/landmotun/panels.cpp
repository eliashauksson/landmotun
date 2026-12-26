#include "panels.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

#include "controls.hpp"
#include "forcing_panel.hpp"
#include "help.hpp"
#include "look_panel.hpp"
#include "process_panel.hpp"
#include "view_camera.hpp"
#include "worlds_page.hpp"

namespace {

struct PanelForm {
    const char* name;  // of its window, its places and its button's help entry
    const char* title;
    float width;   // in font sizes
    float height;  // the same, if there is room; 0: as high as its content
    bool stands;   // on the lower limit; else it hangs below the top buttons
    void (*content)(ControlsState&, ViewState&);
};

// Of a panel that needs nothing of the views.
template <void (*content)(ControlsState&)>
void without_views(ControlsState& state, ViewState&) {
    content(state);
}

// In the order of Panel, without none.
constexpr std::array forms{
    PanelForm{"processes", "Processes", 25.0f, 0.0f, false,
              without_views<process_panel>},
    PanelForm{"help", "Help", 34.0f, 40.0f, false, without_views<help_panel>},
    PanelForm{"forcing", "Uplift and rain", 22.0f, 0.0f, true,
              without_views<forcing_panel>},
    PanelForm{"look", "3D look", 22.0f, 0.0f, true, look_panel},
};
static_assert(static_cast<std::size_t>(Panel::look) == forms.size());

const PanelForm& form_of(Panel panel) {
    return forms.at(static_cast<std::size_t>(panel) - 1);
}

constexpr float least_height = 4.0f;  // font sizes, in a window too low for any panel
// In font sizes. Room for "seed 999999, not saved": the button keeps its width as the text
// changes, so that those beside it don't move away from the mouse.
constexpr float world_name_width = 12.0f;

constexpr ImGuiWindowFlags panel_window = fixed_window & ~ImGuiWindowFlags_NoScrollbar;

ImVec2 button_size(std::span<const ColouredLine> lines) {
    float width = 0.0f;
    for (const ColouredLine& line : lines) {
        float line_width = 0.0f;
        for (const ColouredText& part : line) {
            line_width += ImGui::CalcTextSize(part.text.c_str()).x;
        }
        width = std::max(width, line_width);
    }
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    return {width + 2.0f * pad.x,
            ImGui::GetFontSize() * static_cast<float>(lines.size()) + 2.0f * pad.y};
}

float left_of_view(const ControlsState& state) {
    const std::optional<Box> view = last_box(state.places, "view");
    return view ? view->min.x - place_gap() : right_edge();
}

void begin_panel(ControlsState& state, const PanelForm& form) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const char* above = "top";
    const char* below = last_box(state.places, "notice") ? "notice" : "bar";
    if (last_box(state.places, "page/foot")) {
        above = "page/header";
        below = "page/foot";
    }
    const float upper = edge_below(state.places, above);
    const float lower = edge_above(state.places, below);
    const float room = std::max(lower - upper, font_sizes(least_height));
    const float right = left_of_view(state);
    const float width = std::min(font_sizes(form.width), right - window->WorkPos.x - place_gap());
    ImGui::SetNextWindowPos(ImVec2(right, form.stands ? lower : upper), ImGuiCond_Always,
                            ImVec2(1.0f, form.stands ? 1.0f : 0.0f));
    const float height = std::min(room, font_sizes(form.height));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, height),
                                        ImVec2(width, form.height > 0.0f ? height : room));
    ImGui::Begin(form.name, nullptr, panel_window);
    ImGui::TextUnformatted(form.title);
    if (close_button(state.places, form.name)) {
        state.open_panel = Panel::none;
    }
    ImGui::Separator();
}

// A button with text of several colours, text_size times the font's, in the middle of its line,
// also if it is taller than the others. As wide as its text, or as least_width if that is less.
// Recorded as place. Returns whether it was pressed.
bool coloured_button(Places& places, const char* place, std::span<const ColouredLine> lines,
                     bool lit, float text_size, float least_width = 0.0f) {
    const float others_height = ImGui::GetFrameHeight();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * text_size);
    const ImVec2 needed = button_size(lines);
    const ImVec2 size(std::max(needed.x, least_width), needed.y);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 0.5f * (size.y - others_height));
    const bool pressed = lit_button((std::string("##") + place).c_str(), lit, size);
    ImVec2 at = ImGui::GetItemRectMin();
    at.y += ImGui::GetStyle().FramePadding.y;
    for (const ColouredLine& line : lines) {
        at.x = ImGui::GetItemRectMin().x + 0.5f * (size.x - needed.x) +
               ImGui::GetStyle().FramePadding.x;
        for (const ColouredText& part : line) {
            ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(part.colour),
                                                part.text.c_str());
            at.x += ImGui::CalcTextSize(part.text.c_str()).x;
        }
        at.y += ImGui::GetFontSize();
    }
    ImGui::PopFont();
    mark(places, place);
    return pressed;
}

}  // namespace

const char* panel_name(Panel panel) {
    return form_of(panel).name;
}

void toggle_panel(ControlsState& state, Panel panel) {
    state.open_panel = state.open_panel == panel ? Panel::none : panel;
}

void panel_button(ControlsState& state, Panel panel, const char* place,
                  std::span<const ColouredLine> lines, float text_size) {
    if (coloured_button(state.places, place, lines, state.open_panel == panel, text_size)) {
        toggle_panel(state, panel);
    }
    if (state.open_panel != panel) {
        explain("run", form_of(panel).name);
    }
}

void top_buttons(ControlsState& state) {
    begin_place("top",
                ImVec2(right_edge(), ImGui::GetMainViewport()->WorkPos.y + place_gap()),
                ImVec2(1.0f, 0.0f));
    std::array<ColouredLine, 1> label{{{{"Processes", ImGui::GetStyleColorVec4(ImGuiCol_Text)}}}};
    if (const std::size_t changed = changed_processes(state); changed > 0) {
        label[0].push_back({", " + std::to_string(changed) + " changed", changed_colour});
    }
    panel_button(state, Panel::processes, "top/processes", label);
    ImGui::SameLine();
    const float width = font_sizes(world_name_width);
    label[0] = world_title(state, width);
    if (coloured_button(state.places, "world button", label, false, 1.0f,
                        width + 2.0f * ImGui::GetStyle().FramePadding.x)) {
        open_worlds(state);
    }
    explain("run", "worlds");
    ImGui::SameLine();
    label[0] = {{"Help", ImGui::GetStyleColorVec4(ImGuiCol_Text)}};
    panel_button(state, Panel::help, "top/help", label);
    end_place(state.places, "top");
}

void open_panel(ControlsState& state, ViewState& views) {
    if (state.open_panel == Panel::look && views.mode == ViewMode::map_2d) {
        state.open_panel = Panel::none;
    }
    if (state.open_panel == Panel::none) {
        return;
    }
    const PanelForm& form = form_of(state.open_panel);  // which the x may close
    begin_panel(state, form);
    form.content(state, views);
    end_place(state.places, form.name);
}

void show_wanted_help(ControlsState& state) {
    if (!std::exchange(state.help_wanted, false)) {
        return;
    }
    if (!state.hidden || state.open_panel != Panel::help) {
        toggle_panel(state, Panel::help);
    }
    state.hidden = false;
}

std::optional<Box> open_panel_box(const ControlsState& state) {
    return state.open_panel == Panel::none
               ? std::nullopt
               : last_box(state.places, panel_name(state.open_panel));
}

float free_right(const ControlsState& state) {
    const std::optional<Box> panel = open_panel_box(state);
    return panel ? panel->min.x - place_gap() : left_of_view(state);
}
