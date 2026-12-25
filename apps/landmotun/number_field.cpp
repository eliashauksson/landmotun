#include "number_field.hpp"

#include <cmath>
#include <cstdio>
#include <utility>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "controls.hpp"
#include "places.hpp"
#include "session/pace.hpp"

namespace {

constexpr float text_pad = 0.35f;  // font sizes

}  // namespace

std::string number_text(double value) {
    char shown[32];
    std::snprintf(shown, sizeof shown, "%.10g", value);
    std::string text = shown;
    // C writes at least two digits of an exponent: 1.5e-05.
    if (const std::size_t e = text.find('e'); e != std::string::npos && text[e + 2] == '0') {
        text.erase(e + 2, 1);
    }
    return text;
}

std::optional<double> number_field(const char* id, NumberField& field, const std::string& shown,
                                   bool changed, float width) {
    if (!field.active) {
        if (shown != field.shown) {  // changed elsewhere, so a refused text is out of date
            field.problem.clear();
        }
        if (field.problem.empty()) {
            field.typed = shown;
        }
        field.before = field.typed;
        field.shown = shown;
    }
    const bool refused = !field.problem.empty();
    if (refused) {
        ImGui::PushStyleColor(ImGuiCol_Border, error_colour);
    } else if (changed) {
        ImGui::PushStyleColor(ImGuiCol_Text, changed_colour);
    }
    const float font = ImGui::GetFontSize();
    ImGui::PushStyleVarX(ImGuiStyleVar_FramePadding, text_pad * font);
    ImGui::SetNextItemWidth(width * font);
    ImGui::InputText(id, &field.typed, ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopStyleVar();
    if (refused || changed) {
        ImGui::PopStyleColor();
    }
    field.active = ImGui::IsItemActive();
    if (!ImGui::IsItemDeactivatedAfterEdit() || field.typed == field.before) {
        return std::nullopt;
    }
    field.problem.clear();
    if (field.typed == shown) {
        return std::nullopt;  // not rounded to the digits shown
    }
    const std::optional<double> number = lm::typed_years(field.typed);
    if (!number || !std::isfinite(*number)) {
        field.problem = "not a number, such as 0.5 or 1.5e-5";
        return std::nullopt;
    }
    return number;
}

void number_problem(const NumberField& field) {
    if (field.problem.empty()) {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, error_colour);
    ImGui::PushTextWrapPos(0.0f);  // at the window's edge
    ImGui::TextUnformatted(field.problem.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

std::optional<float> slider_let_go(NumberField& field, float place, bool moved) {
    if (moved) {
        field.held = place;
    }
    if (ImGui::IsItemActive()) {
        return std::nullopt;
    }
    return std::exchange(field.held, std::nullopt);
}
