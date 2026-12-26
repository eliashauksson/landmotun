#include "page.hpp"

#include <algorithm>
#include <optional>

#include "controls.hpp"
#include "help.hpp"
#include "run_controls.hpp"

namespace {

constexpr float title_size = 1.25f;  // font sizes
constexpr ImVec4 page_colour = rgb(23, 28, 35);

}  // namespace

void show_page(ControlsState& state, Page page) {
    state.open_page = page;
    state.question.waiting.reset();
    if (page != Page::none) {
        pause_run(state);
        state.open_panel = Panel::none;
    }
}

void begin_page(const char* title) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(window->WorkPos);
    ImGui::SetNextWindowSize(window->WorkSize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, page_colour);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("page", nullptr, fixed_window & ~ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * title_size);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
}

void end_page_header(ControlsState& state, const char* close) {
    if (ImGui::Button(close)) {
        show_page(state, Page::none);
    }
    mark(state.places, "page/close");
    explain("run", "back", "Esc");
    ImGui::EndGroup();
    mark(state.places, "page/header");
    ImGui::Separator();
}

ImVec2 page_room(const Places& places) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    // The foot's height is known once it is drawn, and what it says once the content is.
    const std::optional<Box> foot = last_box(places, "page/foot");
    const float bottom = (foot ? foot->min.y - window->WorkPos.y
                               : window->WorkSize.y - 2.0f * ImGui::GetFrameHeight()) -
                         2.0f * ImGui::GetStyle().ItemSpacing.y;
    return {ImGui::GetContentRegionAvail().x,
            std::max(bottom - ImGui::GetCursorPosY(), ImGui::GetFontSize())};
}

float begin_foot(float height) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const float top = ImGui::GetWindowHeight() - style.WindowPadding.y - height;
    ImGui::SetCursorPosY(top - style.ItemSpacing.y);
    ImGui::Separator();
    ImGui::SetCursorPosY(top);
    ImGui::BeginGroup();
    return top;
}

void end_page(ControlsState& state) {
    ImGui::EndGroup();
    mark(state.places, "page/foot");
    end_place(state.places, "page");
}
