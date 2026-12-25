#include "number_field.hpp"

#include <cmath>
#include <utility>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "places.hpp"
#include "session/new_map_settings.hpp"

namespace {

constexpr float text_pad = 0.35f;  // font sizes

// Draws the field, width in font sizes, with shown in it unless it is being typed in or holds
// what was refused; yellow if changed. Returns another text entered with Enter or by leaving
// the field.
std::optional<std::string> text_field(NumberField& field, const std::string& shown, bool changed,
                                      float width) {
    if (!field.active) {
        if (shown != field.shown) {  // changed elsewhere, so a refused text is out of date
            field.problem.clear();
        }
        if (field.problem.empty()) {
            field.typed = shown;
        }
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
    ImGui::InputText("##number", &field.typed, ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopStyleVar();
    if (refused || changed) {
        ImGui::PopStyleColor();
    }
    field.active = ImGui::IsItemActive();
    if (!ImGui::IsItemDeactivatedAfterEdit()) {
        return std::nullopt;
    }
    field.problem.clear();
    if (field.typed == shown) {
        return std::nullopt;  // not rounded to the digits shown
    }
    return field.typed;
}

// The slider's place, once, when it is let go somewhere else. Until then it is in field.held.
std::optional<float> draw_slider(NumberField& field, const NumberSlider& slider, double shown) {
    float place = field.held.value_or(slider.place_of(shown));
    ImGui::SetNextItemWidth(slider.width * ImGui::GetFontSize());
    bool moved = false;
    if (slider.stops) {
        int stop = static_cast<int>(place);
        moved = ImGui::SliderInt("##slider", &stop, 0, static_cast<int>(slider.last), "",
                                 ImGuiSliderFlags_NoInput);
        moved = moved || ImGui::IsItemActivated();
        place = static_cast<float>(stop);
    } else {
        moved = ImGui::SliderFloat("##slider", &place, 0.0f, slider.last, "",
                                   ImGuiSliderFlags_NoInput);
    }
    if (moved) {
        field.held = place;
    }
    if (ImGui::IsItemActive()) {
        return std::nullopt;
    }
    return std::exchange(field.held, std::nullopt);
}

}  // namespace

NumberSlider slider_of(const lm::SliderRange& range, float width) {
    return {.place_of = [range](double shown) {
                return static_cast<float>(lm::slider_place(range, shown));
            },
            .value_at = [range](float at) {
                return lm::slider_value(range, static_cast<double>(at));
            },
            .width = width};
}

double number_row(Places& places, NumberField& field, const NumberRow& row,
                  const std::function<std::optional<std::string>(double)>& take) {
    double shown = row.shown;
    const auto took = [&field, &take](double value) {
        const std::optional<std::string> problem = take(value);
        if (problem) {
            field.problem = *problem;
        }
        return !problem;
    };
    const auto drawn = [&places, &row](const std::string& name) {
        mark(places, name.c_str());
        if (row.explain) {
            row.explain();
        }
    };
    if (row.slider) {
        const std::optional<float> chosen = draw_slider(field, *row.slider, shown);
        drawn(row.place + "/slider");
        if (field.held) {
            shown = row.slider->value_at(*field.held);
        } else if (chosen && took(row.slider->value_at(*chosen))) {
            shown = row.slider->value_at(*chosen);
        }
    }
    ImGui::SameLine(row.number_at);
    const std::optional<std::string> entered =
        text_field(field, lm::number_text(shown), row.changed, row.number_width);
    drawn(row.place);
    if (entered) {
        const std::optional<double> number = lm::typed_number(*entered);
        if (!number || !std::isfinite(*number)) {
            field.problem = "enter a number, such as 0.5 or 1.5e-5";
        } else if (took(*number)) {
            shown = *number;
        }
    }
    return shown;
}

void whole_row(Places& places, NumberField& field, const std::string& place,
               std::uint64_t shown, const lm::IntegerRange& range, float number_width,
               const std::function<void(std::uint64_t)>& take) {
    const std::optional<std::string> entered =
        text_field(field, std::to_string(shown), false, number_width);
    mark(places, place.c_str());
    if (!entered) {
        return;
    }
    if (const auto number = lm::typed_whole(*entered, static_cast<std::uint64_t>(range.lo),
                                            static_cast<std::uint64_t>(range.hi))) {
        take(*number);
    } else {
        field.problem = "must be " + lm::describe(range);
    }
}

void number_problem(Places& places, const NumberField& field, const std::string& place) {
    if (field.problem.empty()) {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, error_colour);
    ImGui::PushTextWrapPos(0.0f);  // at the window's edge
    ImGui::TextUnformatted(field.problem.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    mark(places, (place + "/problem").c_str());
}
