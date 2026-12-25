#include "process_panel.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "help.hpp"
#include "io/settings_help.hpp"
#include "places.hpp"
#include "run_controls.hpp"
#include "session/process_settings.hpp"

namespace {

using lm::NumberSetting;

// In font sizes. The numbers stand below one another, clear of the longest name.
constexpr float number_at = 12.4f;
constexpr float number_width = 4.4f;
constexpr float item_gap = 0.35f;
constexpr float reset_pad = 0.2f;

std::string control_name(const NumberSetting& setting, const char* part = "") {
    return "processes/" + std::string(setting.section) + "." + std::string(setting.key) + part;
}

std::string name_on_screen(const NumberSetting& setting) {
    const lm::SettingHelp* help = lm::find_setting_help(setting.section, setting.key);
    return std::string(help != nullptr ? help->name : setting.key);
}

// Why next, in which setting has a new value, is refused, or nothing. With the defaults for all
// but the processes, so that a wrong value of the map does no harm here.
std::optional<std::string> refused(const ControlsState& state, const NumberSetting& setting,
                                   const lm::Config& next) {
    return lm::refusal(setting, lm::with_processes(state.defaults, next));
}

// Forgets the refusals that a change to another value has made out of date: some values are
// only refused together. Their fields then show the value in force, and take the other one.
void drop_outdated_refusals(ControlsState& state) {
    const std::span<const NumberSetting> settings = lm::process_settings();
    for (std::size_t k = 0; k < state.process_panel.fields.size(); ++k) {
        NumberField& field = state.process_panel.fields[k];
        const std::optional<double> number = lm::typed_number(field.typed);
        if (field.problem.empty() || !number) {
            continue;
        }
        lm::Config next = state.settings;
        lm::set_shown_value(settings[k], next, *number, state.defaults);
        if (!refused(state, settings[k], next)) {
            field.problem.clear();
        }
    }
}

// Takes next, in which setting has a new value, or returns why it is refused.
std::optional<std::string> take(ControlsState& state, const NumberSetting& setting,
                                const lm::Config& next) {
    auto problem = refused(state, setting, next);
    if (!problem) {
        problem = change_processes(state, next);
    }
    if (!problem) {
        drop_outdated_refusals(state);
    }
    return problem;
}

// The number with its slider, if it has one, its unit and "reset", and below it why it is
// refused.
void setting_row(ControlsState& state, const NumberSetting& setting, NumberField& field) {
    const float font = ImGui::GetFontSize();
    NumberRow row{.place = control_name(setting),
                  .shown = lm::shown_value(setting, state.settings),
                  .changed = lm::is_changed(setting, state.settings, state.defaults),
                  .number_at = ImGui::GetStyle().WindowPadding.x + number_at * font,
                  .number_width = number_width,
                  .explain = [&setting] { explain(setting); }};
    if (setting.slider) {
        row.slider = slider_of(*setting.slider, number_at - item_gap);
    }
    const double shown = number_row(state.places, field, row, [&](double value) {
        lm::Config next = state.settings;
        lm::set_shown_value(setting, next, value, state.defaults);
        return take(state, setting, next);
    });
    if (const std::string unit = lm::unit_text(setting, shown); !unit.empty()) {
        ImGui::SameLine(0.0f, item_gap * font);
        ImGui::TextUnformatted(unit.c_str());
    }
    if (row.changed) {
        ImGui::SameLine(0.0f, item_gap * font);
        ImGui::PushStyleVarX(ImGuiStyleVar_FramePadding, reset_pad * font);
        const bool reset = ImGui::Button("reset");
        ImGui::PopStyleVar();
        mark(state.places, control_name(setting, "/reset").c_str());
        if (reset) {
            lm::Config next = state.settings;
            lm::set_to_default(setting, next, state.defaults);
            field.typed = lm::number_text(lm::shown_value(setting, next));
            if (const auto problem = take(state, setting, next)) {
                field.problem = *problem;
            }
        }
    }
    number_problem(state.places, field, control_name(setting));
}

// "7 more" or "fewer" at the right of the group's heading; yellow while it hides a changed value.
void more_button(ControlsState& state, std::span<const NumberSetting> hidden) {
    const std::string_view group = hidden.front().group;
    const bool all = state.process_panel.all_of_group.contains(group);
    const std::string label = all ? "fewer" : std::to_string(hidden.size()) + " more";
    const bool changed = !all && std::ranges::any_of(hidden, [&](const NumberSetting& setting) {
        return lm::is_changed(setting, state.settings, state.defaults);
    });
    at_right_end(small_button_width(label.c_str()));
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
void group_rows(ControlsState& state, std::span<const NumberSetting> settings,
                std::span<NumberField> fields) {
    const NumberSetting& main = settings.front();
    const std::string group(main.group);
    ImGui::PushID(group.c_str());
    ImGui::TextColored(group_colour, "%s", group.c_str());
    ImGui::SameLine();
    ImGui::TextUnformatted(name_on_screen(main).c_str());
    explain(main);
    const bool all = state.process_panel.all_of_group.contains(main.group);
    if (settings.size() > 1) {
        more_button(state, settings.subspan(1));
    }
    setting_row(state, main, fields.front());
    for (std::size_t k = 1; all && k < settings.size(); ++k) {
        ImGui::PushID(static_cast<int>(k));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name_on_screen(settings[k]).c_str());
        explain(settings[k]);
        setting_row(state, settings[k], fields[k]);
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::Separator();
}

}  // namespace

std::size_t changed_processes(const ControlsState& state) {
    return static_cast<std::size_t>(
        std::ranges::count_if(lm::process_settings(), [&state](const NumberSetting& setting) {
            return lm::is_changed(setting, state.settings, state.defaults);
        }));
}

std::optional<std::string> change_processes(ControlsState& state, const lm::Config& next) {
    if (lm::with_processes(state.settings, next) == state.settings) {
        return std::nullopt;
    }
    return change_run(state,
                      [&next](lm::Config& config) { config = lm::with_processes(config, next); });
}

void process_panel(ControlsState& state) {
    const std::span<const NumberSetting> settings = lm::process_settings();
    std::vector<NumberField>& fields = state.process_panel.fields;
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
}
