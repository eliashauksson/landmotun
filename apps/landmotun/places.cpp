#include "places.hpp"

#include <cfloat>
#include <cmath>
#include <utility>

namespace {

constexpr float font_px = 15.0f;
constexpr float narrow_below = 75.0f;  // font sizes
constexpr float gap = 0.8f;            // font sizes

ImVec4 rgb(int r, int g, int b, float alpha = 1.0f) {
    return ImVec4(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                  static_cast<float>(b) / 255.0f, alpha);
}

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

bool narrow_window() {
    return ImGui::GetMainViewport()->WorkSize.x < narrow_below * ImGui::GetFontSize();
}

float place_gap() {
    return gap * ImGui::GetFontSize();
}

float edge_above(const Places& places, const char* name) {
    const auto found = places.last.find(name);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const float edge = found != places.last.end() ? found->second.min.y
                                                  : window->WorkPos.y + window->WorkSize.y;
    return edge - place_gap();
}

void begin_place(const char* name, ImVec2 at, ImVec2 pivot, float width) {
    constexpr ImGuiWindowFlags fixed =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::SetNextWindowPos(at, ImGuiCond_Always, pivot);
    if (width > 0.0f) {
        ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, FLT_MAX));
    }
    ImGui::Begin(name, nullptr, fixed);
}

void end_place(Places& places, const char* name) {
    mark_window(places, name);
    ImGui::End();
}

void mark(Places& places, const char* name) {
    places.now[name] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
}

void mark_window(Places& places, const char* name) {
    const ImVec2 at = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    places.now[name] = {at, ImVec2(at.x + size.x, at.y + size.y)};
}
