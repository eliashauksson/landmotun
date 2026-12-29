#include "places.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <string>
#include <utility>

#include <imgui_internal.h>  // BringWindowToDisplayFront, the open popups

namespace {

constexpr float font_px = 15.0f;
constexpr float narrow_below = 75.0f;  // font sizes
constexpr float gap = 0.8f;            // font sizes

}  // namespace

void Places::new_frame() {
    last = std::exchange(now, {});
}

void app_style(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    style.FontSizeBase = font_px;
    ImGui::GetIO().Fonts->AddFontDefaultVector();

    const auto sizes = [scale](float font_sizes) {
        return std::round(font_sizes * font_px * scale);
    };
    style.WindowRounding = style.PopupRounding = sizes(0.4f);
    style.FrameRounding = sizes(0.27f);
    style.WindowPadding = ImVec2(sizes(0.7f), sizes(0.5f));
    style.FramePadding = ImVec2(sizes(0.7f), sizes(0.25f));
    style.ItemSpacing = ImVec2(sizes(0.6f), sizes(0.4f));
    style.ScrollbarSize = sizes(0.7f);
    style.FrameBorderSize = 1.0f;

    const ImVec4 chosen = rgb(47, 100, 160);
    const ImVec4 hovered = rgb(53, 70, 90);
    ImVec4* colours = style.Colors;
    colours[ImGuiCol_WindowBg] = colours[ImGuiCol_PopupBg] = rgb(21, 25, 31, 0.93f);
    colours[ImGuiCol_Border] = rgb(67, 81, 100);
    colours[ImGuiCol_Button] = rgb(42, 53, 67);
    colours[ImGuiCol_ButtonHovered] = hovered;
    colours[ImGuiCol_ButtonActive] = chosen;
    colours[ImGuiCol_Header] = chosen;  // the chosen entry of a list
    colours[ImGuiCol_HeaderHovered] = hovered;
    colours[ImGuiCol_HeaderActive] = chosen;
    colours[ImGuiCol_FrameBg] = rgb(15, 19, 24);
    colours[ImGuiCol_SliderGrab] = rgb(90, 151, 218);
    colours[ImGuiCol_Text] = rgb(228, 232, 238);
    colours[ImGuiCol_TextDisabled] = rgb(147, 160, 175);
}

float font_sizes(float count) { return count * ImGui::GetFontSize(); }

bool window_below(float count) {
    return ImGui::GetMainViewport()->WorkSize.x < font_sizes(count);
}

bool narrow_window() { return window_below(narrow_below); }

float place_gap() {
    return gap * ImGui::GetFontSize();
}

std::optional<Box> last_box(const Places& places, const char* name) {
    const auto found = places.last.find(name);
    return found == places.last.end() ? std::nullopt : std::optional(found->second);
}

float edge_above(const Places& places, const char* name) {
    const std::optional<Box> box = last_box(places, name);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    return (box ? box->min.y : window->WorkPos.y + window->WorkSize.y) - place_gap();
}

float edge_below(const Places& places, const char* name) {
    const std::optional<Box> box = last_box(places, name);
    return (box ? box->max.y : ImGui::GetMainViewport()->WorkPos.y) + place_gap();
}

float left_edge() { return ImGui::GetMainViewport()->WorkPos.x + place_gap(); }

float right_edge() {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    return window->WorkPos.x + window->WorkSize.x - place_gap();
}

void begin_place(const char* name, ImVec2 at, ImVec2 pivot, float width, float most_height,
                 ImGuiWindowFlags more) {
    ImGui::SetNextWindowPos(at, ImGuiCond_Always, pivot);
    const bool scrolls = most_height > 0.0f;
    if (width > 0.0f) {
        ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f),
                                            ImVec2(width, scrolls ? most_height : FLT_MAX));
    }
    ImGui::Begin(name, nullptr,
                 (scrolls ? fixed_window & ~ImGuiWindowFlags_NoScrollbar : fixed_window) | more);
}

void end_place(Places& places, const char* name) {
    const ImVec2 at = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    places.now[name] = {at, ImVec2(at.x + size.x, at.y + size.y)};
    ImGui::End();
}

void mark(Places& places, const char* name) {
    places.now[name] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
}

float small_button_width(const char* label) {
    return ImGui::CalcTextSize(label).x + 2.0f * ImGui::GetStyle().FramePadding.x;
}

void at_right_end(float width) {
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                         std::max(ImGui::GetContentRegionAvail().x - width, 0.0f));
}

bool button_in(ImVec4 colour, const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, colour);
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor();
    return pressed;
}

bool lit_button(const char* label, bool lit, ImVec2 size) {
    return button_in(ImGui::GetStyleColorVec4(lit ? ImGuiCol_ButtonActive : ImGuiCol_Button),
                     label, size);
}

bool begin_list(const char* id, const std::string& shown, float width) {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::GetStyleColorVec4(ImGuiCol_Button));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,
                          ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    ImGui::SetNextItemWidth(width);
    const bool open = ImGui::BeginCombo(id, shown.c_str(), ImGuiComboFlags_HeightLargest);
    ImGui::PopStyleColor(2);
    return open;
}

bool close_button(Places& places, const char* name) {
    at_right_end(small_button_width("x"));
    const bool pressed = ImGui::SmallButton("x");
    mark(places, (std::string(name) + "/close").c_str());
    return pressed;
}

std::string shortened(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) {
        return text;
    }
    constexpr const char* dots = "...";
    const float room = std::max(width - ImGui::CalcTextSize(dots).x, 0.0f);
    const char* end = text.c_str();  // of what fits, never within a character
    ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), room, 0.0f, text.c_str(), nullptr, &end);
    return std::string(text.c_str(), end) + dots;
}

void wrapped_text(const std::string& text, float right) {
    ImGui::PushTextWrapPos(right);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
}

void wrapped_text(const std::string& text, float right, ImVec4 colour) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    wrapped_text(text, right);
    ImGui::PopStyleColor();
}

void wrapped_title(const std::string& text) {
    wrapped_text(text, ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                           small_button_width("x") - ImGui::GetStyle().ItemSpacing.x);
}

bool begin_rows(const char* id, float names_width) {
    if (!ImGui::BeginTable(id, 2)) {
        return false;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, font_sizes(names_width));
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

void value_row(const char* name, const std::string& value) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", name);
    ImGui::TableNextColumn();
    wrapped_text(value, 0.0f);  // at the column's edge
}

void end_rows() { ImGui::EndTable(); }

void order_windows() {
    constexpr std::array back_to_front{"numbers", "card", "page",    "processes", "forcing",
                                       "help",    "look", "bar",     "top",       "view",      "planes",
                                       "colours", "legend", "notice", "message",
                                       "crash",
                                       "##path matches"};
    for (const char* name : back_to_front) {
        if (ImGuiWindow* window = ImGui::FindWindowByName(name)) {
            ImGui::BringWindowToDisplayFront(window);
        }
    }
    for (const ImGuiPopupData& popup : ImGui::GetCurrentContext()->OpenPopupStack) {
        if (popup.Window != nullptr) {
            ImGui::BringWindowToDisplayFront(popup.Window);
        }
    }
}
