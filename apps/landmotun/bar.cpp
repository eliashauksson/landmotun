#include "bar.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "controls.hpp"
#include "core/config.hpp"
#include "core/number_text.hpp"
#include "forcing_panel.hpp"
#include "help.hpp"
#include "places.hpp"
#include "run_controls.hpp"
#include "session/pace.hpp"
#include "session/sea_text.hpp"

namespace {

// In font sizes.
constexpr float group_space = 1.0f;
constexpr float pace_width = 12.5f;
constexpr float step_width = 7.5f;
constexpr float remark_at = 6.2f;
constexpr float other_width = 7.0f;
constexpr float clock_size = 1.25f;
// The one-row bar with the sea's level is up to 77 wide; without it narrow_window() decides.
constexpr float one_row_with_sea = 80.0f;

// Of the entries of lm::step_sizes_yr (docs/studies/s57-values.md; README, "Choosing a cell
// size and time step").
constexpr std::array step_remarks{"slower, nearly the same land", "usual step size",
                                  "faster, rivers cut a little too deep",
                                  "fastest, large rivers cut too deep"};
static_assert(step_remarks.size() == lm::step_sizes_yr.size());

std::string clock_note(const RunState& run) {
    if (run.status.busy) {
        return "preparing the world...";
    }
    if (run.status.playing) {
        const std::optional<double> reached = run.meter.yr_per_s();
        if (reached &&
            (run.pace_yr_per_s == 0.0 || lm::falls_short(run.pace_yr_per_s, *reached))) {
            return "playing, " + lm::grouped_text(lm::two_digits(*reached)) + " yr a second";
        }
        return "playing";
    }
    return run.status.idle ? "paused" : "finishing step...";
}

void play_button(ControlsState& state) {
    const bool playing = state.run.status.playing;
    // As wide as the wider word, so that nothing beside it moves.
    const float width = std::max(small_button_width("Play"), small_button_width("Pause"));
    if (button_in(play_colour, playing ? "Pause###play" : "Play###play", ImVec2(width, 0.0f))) {
        toggle_run(state);
    }
    mark_explained(state.places, "bar/play", "run", "play");
}

// The height of the clock's two lines.
float clock_height() {
    return (clock_size + 1.0f) * ImGui::GetFontSize() + ImGui::GetStyle().ItemSpacing.y;
}

struct TwoLines {
    std::string above;  // in the clock's size
    std::string below;  // soft
};

// Ends on the same line, clear of the widest texts given too: the bar would else change its
// width, and its buttons their place, with every text.
void two_lines(ControlsState& state, const char* name, const TwoLines& shown,
               const TwoLines& widest) {
    const float left = ImGui::GetCursorPosX();
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * clock_size);
    ImGui::TextUnformatted(shown.above.c_str());
    const float widest_above = ImGui::CalcTextSize(widest.above.c_str()).x;
    ImGui::PopFont();
    ImGui::TextDisabled("%s", shown.below.c_str());
    ImGui::EndGroup();
    mark(state.places, name);
    const float width = std::max({ImGui::GetItemRectSize().x, widest_above,
                                  ImGui::CalcTextSize(widest.below.c_str()).x});
    ImGui::SameLine();
    ImGui::SetCursorPosX(left + width + font_sizes(group_space));
}

void clock(ControlsState& state) {
    two_lines(state, "bar/clock",
              {lm::grouped_text(age_yr(state)) + " yr", clock_note(state.run)},
              {"", "playing, 10,000 yr a second"});  // the widest usual note
}

// The level of a sea that moves and what it does.
void sea(ControlsState& state) {
    const lm::SeaText shown = lm::sea_text(state.map);
    const lm::SeaText widest = lm::widest_sea_text(state.map.world.sea);
    two_lines(state, "bar/sea", {shown.level, shown.part}, {widest.level, widest.part});
    state.sea_shown = shown.level;
}

void pace_buttons(ControlsState& state) {
    const double pace = state.run.pace_yr_per_s;
    if (ImGui::Button("-##pace")) {
        set_pace(state, lm::slower_pace(pace));
    }
    mark_explained(state.places, "bar/slower", "run", "pace");
    ImGui::SameLine(0.0f, 1.0f);
    if (begin_list("##paces", lm::pace_text(pace), font_sizes(pace_width))) {
        for (const double choice : lm::paces_yr_per_s) {
            if (ImGui::Selectable(lm::pace_text(choice).c_str(), choice == pace)) {
                set_pace(state, choice);
            }
            mark(state.places, std::format("bar/pace/{:.0f}", choice).c_str());
        }
        ImGui::EndCombo();
    }
    mark_explained(state.places, "bar/pace", "run", "pace");
    ImGui::SameLine(0.0f, 1.0f);
    if (ImGui::Button("+##pace")) {
        set_pace(state, lm::faster_pace(pace));
    }
    mark_explained(state.places, "bar/faster", "run", "pace");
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
        const std::optional<double> years = lm::typed_number(other.typed);
        const std::optional<std::string> problem =
            years ? set_step_size(state, *years)
                  : std::optional<std::string>("enter a number, such as 2,500 or 0.5");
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
    const bool open = begin_list("##step sizes", lm::grouped_text(size) + " yr",
                                 font_sizes(step_width));
    if (!usual) {
        ImGui::PopStyleColor();
    }
    if (open) {
        if (ImGui::IsWindowAppearing()) {
            state.other_step = {};
        }
        for (std::size_t k = 0; k < lm::step_sizes_yr.size(); ++k) {
            const double choice = lm::step_sizes_yr[k];
            if (ImGui::Selectable((lm::grouped_text(choice) + " yr").c_str(), choice == size)) {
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
    mark_explained(state.places, "bar/step size", "run", "step size");
}

}  // namespace

void toggle_run(ControlsState& state) {
    if (state.run.status.busy || state.run.held) {
        return;
    }
    if (state.run.status.playing) {
        pause_run(state);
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
    return change_run(state, [years](lm::Config& config) { config.time.dt_yr = years; });
}

void begin_bar(ImGuiWindowFlags more) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    begin_place("bar",
                ImVec2(window->WorkPos.x + 0.5f * window->WorkSize.x,
                       window->WorkPos.y + window->WorkSize.y - place_gap()),
                ImVec2(0.5f, 1.0f), 0.0f, 0.0f, more);
}

void bar(ControlsState& state) {
    begin_bar();
    const lm::SimStatus& status = state.run.status;
    ImGui::BeginDisabled(status.busy || state.run.held);
    // The buttons stand at the middle of the clock's height.
    const float top = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(top + 0.5f * (clock_height() - ImGui::GetFrameHeight()));
    ImGui::BeginDisabled(status.playing);
    if (ImGui::Button("Step")) {
        step_action(state);
    }
    ImGui::EndDisabled();
    mark_explained(state.places, "bar/step", "run", "step");
    ImGui::SameLine();
    play_button(state);
    ImGui::SameLine(0.0f, font_sizes(group_space));
    ImGui::SetCursorPosY(top);
    clock(state);
    const bool with_sea = state.map.world.sea.moves();
    const bool two_rows = with_sea ? window_below(one_row_with_sea) : narrow_window();
    state.sea_shown.clear();
    if (with_sea && !two_rows) {
        ImGui::SetCursorPosY(top);
        sea(state);
    }
    pace_buttons(state);
    if (two_rows) {  // the second in the middle
        const std::optional<Box> row = last_box(state.places, "bar/second half");
        const float width = row ? row->max.x - row->min.x : 0.0f;
        ImGui::SetCursorPosX(0.5f * (ImGui::GetWindowWidth() - width));
    } else {
        ImGui::SameLine(0.0f, font_sizes(group_space));
    }
    ImGui::BeginGroup();
    if (with_sea && two_rows) {
        const float row_top = ImGui::GetCursorPosY();
        // The line of the buttons, which what follows the texts goes on in.
        ImGui::SetCursorPosY(row_top + 0.5f * (clock_height() - ImGui::GetFrameHeight()));
        ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::SetCursorPosY(row_top);
        sea(state);
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("step");
    ImGui::SameLine();
    step_size_list(state);
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, font_sizes(group_space));
    forcing_button(state);
    ImGui::EndGroup();
    mark(state.places, "bar/second half");
    end_place(state.places, "bar");
}
