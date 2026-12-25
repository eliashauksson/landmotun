#include "process_panel.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "help.hpp"
#include "io/settings_help.hpp"
#include "panels.hpp"
#include "places.hpp"
#include "run_controls.hpp"
#include "session/process_settings.hpp"

namespace {

using lm::ProcessSetting;

// In font sizes. The numbers stand below one another, clear of the longest name.
constexpr float number_at = 12.4f;
constexpr float number_width = 4.4f;
constexpr float item_gap = 0.35f;
constexpr float scroll_bar = 0.7f;
constexpr float reset_pad = 0.2f;

constexpr ImVec4 group_colour = rgb(143, 193, 245);

std::string control_name(const ProcessSetting& setting, const char* part = "") {
    return "processes/" + std::string(setting.section) + "." + std::string(setting.key) + part;
}

std::string name_on_screen(const ProcessSetting& setting) {
    const lm::SettingHelp* help = lm::find_setting_help(setting.section, setting.key);
    return std::string(help != nullptr ? help->name : setting.key);
}

void explain_setting(const ProcessSetting& setting) {
    explain(std::string(setting.section).c_str(), std::string(setting.key).c_str());
}

// What stands after the number: its unit, or for the slope of a landslide its angle.
std::string unit_text(const ProcessSetting& setting, double shown) {
    if (setting.section != "landslides") {
        return std::string(setting.unit);
    }
    if (shown == 0.0 && setting.key == "sediment_slope") {
        return "off";
    }
    const double degrees = std::atan(shown) * 180.0 / std::numbers::pi;
    return std::to_string(std::lround(degrees)) + "\u00b0";
}

// Takes next, in which setting has a new value, or leaves the value refused in its field.
void take(ControlsState& state, const ProcessSetting& setting, NumberField& field,
          const lm::Config& next) {
    // With the defaults for all else, so that a wrong value of the map does no harm here.
    if (const auto problem = lm::refusal(setting, lm::with_processes(state.defaults, next))) {
        field.typed = number_text(lm::shown_value(setting, next));
        field.problem = *problem;
        return;
    }
    change_processes(state, next);
}

void take_shown(ControlsState& state, const ProcessSetting& setting, NumberField& field,
                double shown) {
    lm::Config next = state.settings;
    lm::set_shown_value(setting, next, shown, state.defaults);
    take(state, setting, field, next);
}

void main_slider(ControlsState& state, const ProcessSetting& setting, NumberField& field) {
    const double value = lm::shown_value(setting, state.settings);
    float place =
        field.held.value_or(static_cast<float>(lm::slider_place(*setting.slider, value)));
    ImGui::SetNextItemWidth((number_at - item_gap) * ImGui::GetFontSize());
    const bool moved =
        ImGui::SliderFloat("##slider", &place, 0.0f, 100.0f, "", ImGuiSliderFlags_NoInput);
    mark(state.places, control_name(setting, "/slider").c_str());
    const std::optional<float> chosen = slider_let_go(field, place, moved);
    explain_setting(setting);
    if (chosen) {
        take_shown(state, setting, field,
                   lm::slider_value(*setting.slider, static_cast<double>(*chosen)));
    }
}

// The number, its unit and "reset", on the line begun, and below it why it is refused.
void number_and_unit(ControlsState& state, const ProcessSetting& setting, NumberField& field) {
    const float font = ImGui::GetFontSize();
    // While the slider is dragged only this number moves.
    const double shown =
        field.held ? lm::slider_value(*setting.slider, static_cast<double>(*field.held))
                   : lm::shown_value(setting, state.settings);
    const bool changed = lm::is_changed(setting, state.settings, state.defaults);
    ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + number_at * font);
    const std::optional<double> entered =
        number_field("##number", field, number_text(shown), changed, number_width);
    mark(state.places, control_name(setting).c_str());
    explain_setting(setting);
    if (entered) {
        take_shown(state, setting, field, *entered);
    }
    if (const std::string unit = unit_text(setting, shown); !unit.empty()) {
        ImGui::SameLine(0.0f, item_gap * font);
        ImGui::TextUnformatted(unit.c_str());
    }
    if (changed) {
        ImGui::SameLine(0.0f, item_gap * font);
        ImGui::PushStyleVarX(ImGuiStyleVar_FramePadding, reset_pad * font);
        const bool reset = ImGui::Button("reset");
        ImGui::PopStyleVar();
        mark(state.places, control_name(setting, "/reset").c_str());
        if (reset) {
            lm::Config next = state.settings;
            lm::set_to_default(setting, next, state.defaults);
            take(state, setting, field, next);
        }
    }
    if (!field.problem.empty()) {
        number_problem(field);
        mark(state.places, control_name(setting, "/problem").c_str());
    }
}

// "7 more" or "fewer" at the right of the group's heading; yellow while it hides a changed value.
void more_button(ControlsState& state, std::span<const ProcessSetting> hidden) {
    const std::string_view group = hidden.front().group;
    const bool all = state.process_panel.all_of_group.contains(group);
    const std::string label = all ? "fewer" : std::to_string(hidden.size()) + " more";
    const bool changed = !all && std::ranges::any_of(hidden, [&](const ProcessSetting& setting) {
        return lm::is_changed(setting, state.settings, state.defaults);
    });
    const float width =
        ImGui::CalcTextSize(label.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
    if (changed) {
        ImGui::PushStyleColor(ImGuiCol_Text, changed_colour);
    }
    const bool pressed = ImGui::SmallButton((label + "###more").c_str());
    if (changed) {
        ImGui::PopStyleColor();
    }
    mark(state.places, ("processes/" + std::string(group) + "/more").c_str());
    if (pressed && all) {
        state.process_panel.all_of_group.erase(group);
    } else if (pressed) {
        state.process_panel.all_of_group.insert(group);
    }
}

// A group's settings, the main one first, with their fields.
void group_rows(ControlsState& state, std::span<const ProcessSetting> settings,
                std::span<NumberField> fields) {
    const ProcessSetting& main = settings.front();
    const std::string group(main.group);
    ImGui::PushID(group.c_str());
    ImGui::TextColored(group_colour, "%s", group.c_str());
    ImGui::SameLine();
    ImGui::TextUnformatted(name_on_screen(main).c_str());
    explain_setting(main);
    const bool all = state.process_panel.all_of_group.contains(main.group);
    if (settings.size() > 1) {
        more_button(state, settings.subspan(1));
    }
    main_slider(state, main, fields.front());
    number_and_unit(state, main, fields.front());
    for (std::size_t k = 1; all && k < settings.size(); ++k) {
        ImGui::PushID(static_cast<int>(k));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name_on_screen(settings[k]).c_str());
        explain_setting(settings[k]);
        number_and_unit(state, settings[k], fields[k]);
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::Separator();
}

}  // namespace

std::size_t changed_processes(const ControlsState& state) {
    return static_cast<std::size_t>(
        std::ranges::count_if(lm::process_settings(), [&state](const ProcessSetting& setting) {
            return lm::is_changed(setting, state.settings, state.defaults);
        }));
}

void change_processes(ControlsState& state, const lm::Config& next) {
    const lm::Config settings = lm::with_processes(state.settings, next);
    if (settings == state.settings) {
        return;
    }
    if (state.run.status.playing && state.run.started_with) {
        play_with(state, lm::with_processes(*state.run.started_with, next));
    }
    state.settings = settings;
}

void process_panel(ControlsState& state) {
    const std::span<const ProcessSetting> settings = lm::process_settings();
    std::vector<NumberField>& fields = state.process_panel.fields;
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scroll_bar * ImGui::GetFontSize());
    begin_panel(state, "processes", "Processes");
    ImGui::PopStyleVar();
    if (ImGui::IsWindowAppearing() || fields.size() != settings.size()) {
        fields.assign(settings.size(), {});  // what was refused is not kept
    }
    ImGui::BeginDisabled(state.run.status.busy);
    for (std::size_t first = 0; first < settings.size();) {
        std::size_t end = first + 1;
        while (end < settings.size() && settings[end].group == settings[first].group) {
            ++end;
        }
        group_rows(state, settings.subspan(first, end - first),
                   std::span(fields).subspan(first, end - first));
        first = end;
    }
    ImGui::TextDisabled("Changes count from the next step.");
    if (changed_processes(state) > 0) {
        if (ImGui::Button("all defaults")) {
            change_processes(state, state.defaults);
            fields.assign(settings.size(), {});
        }
        mark(state.places, "processes/all defaults");
    }
    ImGui::EndDisabled();
    end_panel(state, "processes");
}
