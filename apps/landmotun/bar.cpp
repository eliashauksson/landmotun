#include "bar.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>

#include <imgui.h>
#include <imgui_internal.h>  // BringWindowToDisplayFront
#include <imgui_stdlib.h>

#include "controls.hpp"
#include "core/config.hpp"
#include "core/units.hpp"
#include "forcing_panel.hpp"
#include "help.hpp"
#include "places.hpp"
#include "run_controls.hpp"
#include "session/pace.hpp"

namespace {

// In font sizes.
constexpr float group_space = 1.0f;
constexpr float pace_width = 12.5f;
constexpr float step_width = 7.5f;
constexpr float remark_at = 6.2f;
constexpr float other_width = 7.0f;
constexpr float clock_size = 1.25f;

float font_sizes(float count) { return count * ImGui::GetFontSize(); }

// Of the entries of lm::step_sizes_yr (docs/studies/s57-values.md; README, "Choosing a cell
// size and time step").
constexpr std::array step_remarks{"slower, nearly the same land", "the usual one",
                                  "faster, rivers cut a little deep",
                                  "fastest, large rivers cut too deep"};
static_assert(step_remarks.size() == lm::step_sizes_yr.size());

std::string clock_note(const RunState& run) {
    if (run.status.busy) {
        return "making the map...";
    }
    if (run.status.playing) {
        const std::optional<double> reached = run.meter.yr_per_s();
        if (reached &&
            (run.pace_yr_per_s == 0.0 || lm::falls_short(run.pace_yr_per_s, *reached))) {
            return "playing, " + lm::years_text(lm::two_digits(*reached)) + " yr a second";
        }
        return "playing";
    }
    return run.status.idle ? "paused" : "finishing step...";
}

void play_button(ControlsState& state) {
    const bool playing = state.run.status.playing;
    // As wide as the wider word, so that nothing beside it moves.
    const float width =
        std::max(ImGui::CalcTextSize("Play").x, ImGui::CalcTextSize("Pause").x) +
        2.0f * ImGui::GetStyle().FramePadding.x;
    ImGui::PushStyleColor(ImGuiCol_Button, play_colour);
    if (ImGui::Button(playing ? "Pause###play" : "Play###play", ImVec2(width, 0.0f))) {
        toggle_run(state);
    }
    ImGui::PopStyleColor();
    mark(state.places, "bar/play");
    explain("run", "play", "Space");
}

// The height of the clock's two lines.
float clock_height() {
    return (clock_size + 1.0f) * ImGui::GetFontSize() + ImGui::GetStyle().ItemSpacing.y;
}

// Ends on the same line, clear of the widest usual note: the bar would else change its
// width, and its buttons their place, with every note.
void clock(const ControlsState& state) {
    const float left = ImGui::GetCursorPosX();
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * clock_size);
    ImGui::TextUnformatted(
        (lm::years_text(state.map.world.time_s / lm::seconds_per_year) + " yr").c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%s", clock_note(state.run).c_str());
    ImGui::EndGroup();
    const float width = std::max(ImGui::GetItemRectSize().x,
                                 ImGui::CalcTextSize("playing, 10,000 yr a second").x);
    ImGui::SameLine();
    ImGui::SetCursorPosX(left + width + font_sizes(group_space));
}

// A list that looks like a button. True while it is open; then call ImGui::EndCombo.
bool begin_list(const char* id, const std::string& shown, float width) {
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::GetStyleColorVec4(ImGuiCol_Button));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,
                          ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    ImGui::SetNextItemWidth(font_sizes(width));
    const bool open = ImGui::BeginCombo(id, shown.c_str());
    ImGui::PopStyleColor(2);
    if (open) {
        // A window shown for the first time, such as the message, comes in front of it.
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    }
    return open;
}

void pace_buttons(ControlsState& state) {
    const double pace = state.run.pace_yr_per_s;
    if (ImGui::Button("-##pace")) {
        set_pace(state, lm::slower_pace(pace));
    }
    mark(state.places, "bar/slower");
    explain("run", "pace", "-");
    ImGui::SameLine(0.0f, 1.0f);
    if (begin_list("##paces", lm::pace_text(pace), pace_width)) {
        for (const double choice : lm::paces_yr_per_s) {
            if (ImGui::Selectable(lm::pace_text(choice).c_str(), choice == pace)) {
                set_pace(state, choice);
            }
            mark(state.places, std::format("bar/pace/{:.0f}", choice).c_str());
        }
        ImGui::EndCombo();
    }
    mark(state.places, "bar/pace");
    explain("run", "pace");
    ImGui::SameLine(0.0f, 1.0f);
    if (ImGui::Button("+##pace")) {
        set_pace(state, lm::faster_pace(pace));
    }
    mark(state.places, "bar/faster");
    explain("run", "pace", "+");
}

// The list's last entry, which opens a field to type in.
void other_step_size(ControlsState& state, bool chosen) {
    OtherStepSize& other = state.other_step;
    if (ImGui::Selectable("Other...", chosen, ImGuiSelectableFlags_NoAutoClosePopups)) {
        other = {.shown = true,
                 .focus = true,
                 .typed = std::format("{}", state.settings.time.dt_yr),  // every digit
                 .problem = {}};
    }
    mark(state.places, "bar/step size/other");
    if (!other.shown) {
        return;
    }
    if (other.focus) {
        ImGui::SetKeyboardFocusHere();
        other.focus = false;
    }
    ImGui::SetNextItemWidth(font_sizes(other_width));
    if (ImGui::InputText("yr, then Enter", &other.typed, ImGuiInputTextFlags_EnterReturnsTrue)) {
        const std::optional<double> years = lm::typed_years(other.typed);
        const std::optional<std::string> problem =
            years ? set_step_size(state, *years)
                  : std::optional<std::string>("not a number, such as 2,500 or 0.5");
        if (problem) {
            other.problem = *problem;
            other.focus = true;
        } else {
            ImGui::CloseCurrentPopup();
        }
    }
    if (!other.problem.empty()) {
        ImGui::TextColored(error_colour, "%s", other.problem.c_str());
        mark(state.places, "bar/step size/problem");
    }
}

void step_size_list(ControlsState& state) {
    const double size = state.settings.time.dt_yr;
    const bool usual = size == lm::usual_step_yr;
    if (!usual) {
        ImGui::PushStyleColor(ImGuiCol_Text, changed_colour);
    }
    const bool open = begin_list("##step sizes", lm::years_text(size) + " yr", step_width);
    if (!usual) {
        ImGui::PopStyleColor();
    }
    if (open) {
        if (ImGui::IsWindowAppearing()) {
            state.other_step = {};
        }
        for (std::size_t k = 0; k < lm::step_sizes_yr.size(); ++k) {
            const double choice = lm::step_sizes_yr[k];
            if (ImGui::Selectable((lm::years_text(choice) + " yr").c_str(), choice == size)) {
                set_step_size(state, choice);  // never refused: the run's config was not
            }
            mark(state.places, std::format("bar/step size/{:.0f}", choice).c_str());
            ImGui::SameLine(font_sizes(remark_at));
            // The soft text is hard to read on the chosen entry's blue.
            ImGui::TextColored(ImGui::GetStyleColorVec4(choice == size ? ImGuiCol_Text
                                                                       : ImGuiCol_TextDisabled),
                               "%s", step_remarks[k]);
        }
        other_step_size(state, std::ranges::find(lm::step_sizes_yr, size) ==
                                   lm::step_sizes_yr.end());
        ImGui::EndCombo();
    }
    mark(state.places, "bar/step size");
    explain("run", "step size");
}

}  // namespace

void toggle_run(ControlsState& state) {
    if (state.run.status.busy) {
        return;
    }
    if (state.run.status.playing) {
        state.sim.pause();
    } else {
        start_run(state);
    }
}

void set_pace(ControlsState& state, double pace_yr_per_s) {
    state.run.pace_yr_per_s = pace_yr_per_s;
    state.run.meter.clear();
    state.sim.set_max_steps_per_second(
        lm::steps_per_second(pace_yr_per_s, state.settings.time.dt_yr));
}

std::optional<std::string> set_step_size(ControlsState& state, double years) {
    if (!(std::isfinite(years) && years > 0.0)) {
        return "a step must be longer than 0 yr";
    }
    if (state.run.status.playing && state.run.started_with) {
        lm::Config config = *state.run.started_with;
        config.time.dt_yr = years;
        if (const auto problem = config_problem(config)) {
            return problem;
        }
        play_with(state, config);
    }
    state.settings.time.dt_yr = years;
    return std::nullopt;
}

void bar(ControlsState& state) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    begin_place("bar",
                ImVec2(window->WorkPos.x + 0.5f * window->WorkSize.x,
                       window->WorkPos.y + window->WorkSize.y - place_gap()),
                ImVec2(0.5f, 1.0f));
    const lm::SimStatus& status = state.run.status;
    ImGui::BeginDisabled(status.busy);
    // The buttons stand at the middle of the clock's height.
    const float top = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(top + 0.5f * (clock_height() - ImGui::GetFrameHeight()));
    ImGui::BeginDisabled(status.playing);
    if (ImGui::Button("Step")) {
        step_action(state);
    }
    ImGui::EndDisabled();
    mark(state.places, "bar/step");
    explain("run", "step", ". (full stop)");
    ImGui::SameLine();
    play_button(state);
    ImGui::SameLine(0.0f, font_sizes(group_space));
    ImGui::SetCursorPosY(top);
    clock(state);
    pace_buttons(state);
    if (narrow_window()) {  // a second row, in the middle
        // The last button's place is taken from the last frame, as its text has any length.
        const auto forcing = state.places.last.find("bar/forcing");
        const float forcing_width =
            forcing != state.places.last.end()
                ? forcing->second.max.x - forcing->second.min.x + font_sizes(group_space)
                : 0.0f;
        const float row = ImGui::CalcTextSize("step").x + ImGui::GetStyle().ItemSpacing.x +
                          font_sizes(step_width) + forcing_width;
        ImGui::SetCursorPosX(0.5f * (ImGui::GetWindowWidth() - row));
    } else {
        ImGui::SameLine(0.0f, font_sizes(group_space));
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("step");
    ImGui::SameLine();
    step_size_list(state);
    ImGui::EndDisabled();
    // Taller than the rest, and so begun higher.
    ImGui::SameLine(0.0f, font_sizes(group_space));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() -
                         0.5f * (forcing_button_height() - ImGui::GetFrameHeight()));
    forcing_button(state);
    end_place(state.places, "bar");
}
