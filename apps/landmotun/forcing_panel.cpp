#include "forcing_panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "help.hpp"
#include "panels.hpp"
#include "places.hpp"
#include "run_controls.hpp"

namespace {

// In font sizes.
constexpr float slider_width = 11.0f;
constexpr float number_width = 4.5f;
constexpr float button_text = 0.85f;  // of the font

constexpr std::array uplift_stops{0.0, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0};  // mm/yr
constexpr std::array rain_stops{0.0, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0};          // m/yr

// One of the two, as the app shows it.
struct Rate {
    lm::CommandKind kind;
    const char* name;  // of its places: "forcing/uplift"
    const char* title;
    const char* unit;
    double per_world_unit;  // shown = the world's * this
    std::span<const double> stops;
    const char* text;
};

constexpr Rate uplift{lm::CommandKind::set_uplift_rate, "uplift", "Uplift", "mm/yr", 1000.0,
                      uplift_stops,
                      "How fast the land rises. More gives higher, steeper mountains; at 0 the "
                      "land only wears down."};
constexpr Rate rain{lm::CommandKind::set_rain, "rain", "Rain", "m/yr", 1.0, rain_stops,
                    "How wide rivers and valley floors get. More rain does not make rivers cut "
                    "faster yet."};

double of_world(const ControlsState& state, lm::CommandKind kind) {
    const lm::Forcing& forcing = state.map.world.forcing;
    return kind == lm::CommandKind::set_uplift_rate ? forcing.uplift_m_per_yr
                                                    : forcing.rain_m_per_yr;
}

const std::optional<double>& waiting(const ControlsState& state, lm::CommandKind kind) {
    return kind == lm::CommandKind::set_uplift_rate ? state.run.waiting_uplift
                                                    : state.run.waiting_rain;
}

std::string with_unit(const Rate& rate, double value) {
    return number_text(value * rate.per_world_unit) + " " + rate.unit;
}

int nearest_stop(std::span<const double> stops, double shown) {
    const auto at = std::ranges::min_element(
        stops, {}, [shown](double stop) { return std::abs(stop - shown); });
    return static_cast<int>(at - stops.begin());
}

void rate_rows(ControlsState& state, const Rate& rate, NumberField& field) {
    const std::string place = std::string("forcing/") + rate.name;
    const std::optional<double> next = waiting(state, rate.kind);
    const double now = of_world(state, rate.kind);
    const double value = next.value_or(now) * rate.per_world_unit;
    ImGui::PushID(rate.name);
    ImGui::TextUnformatted(rate.title);

    int stop = field.held ? static_cast<int>(*field.held) : nearest_stop(rate.stops, value);
    ImGui::SetNextItemWidth(slider_width * ImGui::GetFontSize());
    const bool moved = ImGui::SliderInt("##slider", &stop, 0,
                                        static_cast<int>(rate.stops.size()) - 1, "",
                                        ImGuiSliderFlags_NoInput);
    mark(state.places, (place + "/slider").c_str());
    const auto shown_at = [&rate](float at) { return rate.stops[static_cast<std::size_t>(at)]; };
    const std::optional<float> chosen = slider_let_go(field, static_cast<float>(stop), moved);
    if (chosen) {
        change_forcing(state, rate.kind, shown_at(*chosen) / rate.per_world_unit);
    }
    ImGui::SameLine();
    const std::optional<double> entered =
        number_field("##number", field, number_text(field.held ? shown_at(*field.held) : value),
                     next.has_value(), number_width);
    mark(state.places, place.c_str());
    if (entered && *entered < 0.0) {
        field.problem = "must be at least 0";
    } else if (entered) {
        change_forcing(state, rate.kind, *entered / rate.per_world_unit);
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(rate.unit);
    if (!field.problem.empty()) {
        number_problem(field);
        mark(state.places, (place + "/problem").c_str());
    }
    ImGui::PushTextWrapPos(0.0f);  // at the window's edge
    if (next) {
        ImGui::TextColored(changed_colour, "from the next step, now %s",
                           with_unit(rate, now).c_str());
    } else {
        ImGui::TextDisabled("%s", rate.text);
    }
    ImGui::PopTextWrapPos();
    ImGui::PopID();
}

ColouredLine button_line(const ControlsState& state, const Rate& rate, const char* name) {
    const std::optional<double> next = waiting(state, rate.kind);
    return {{name, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)},
            {with_unit(rate, next.value_or(of_world(state, rate.kind))),
             next ? changed_colour : ImGui::GetStyleColorVec4(ImGuiCol_Text)}};
}

}  // namespace

void forcing_button(ControlsState& state) {
    const std::array lines{button_line(state, uplift, "uplift "),
                           button_line(state, rain, "rain   ")};
    if (panel_button("##forcing", lines, state.open_panel == Panel::forcing, button_text)) {
        toggle_panel(state, Panel::forcing);
    }
    mark(state.places, "bar/forcing");
    if (state.open_panel != Panel::forcing) {  // else it would cover the panel
        explain("run", "forcing");
    }
}

float forcing_button_height() {
    return 2.0f * (button_text * ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y);
}

void forcing_panel(ControlsState& state) {
    begin_panel(state, "forcing", "Uplift and rain");
    if (ImGui::IsWindowAppearing()) {
        state.forcing_panel = {};  // what was refused is not kept
    }
    ImGui::BeginDisabled(state.run.status.busy);
    rate_rows(state, uplift, state.forcing_panel.uplift);
    ImGui::Separator();
    rate_rows(state, rain, state.forcing_panel.rain);
    ImGui::EndDisabled();
    end_panel(state, "forcing");
}

void change_forcing(ControlsState& state, lm::CommandKind kind, double value) {
    std::optional<double>& waits = kind == lm::CommandKind::set_uplift_rate
                                       ? state.run.waiting_uplift
                                       : state.run.waiting_rain;
    if (value == waits.value_or(of_world(state, kind))) {
        return;
    }
    state.sim.set_forcing_now(kind, value);
    waits = value;
}
