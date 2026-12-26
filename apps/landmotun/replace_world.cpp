#include "replace_world.hpp"

#include <array>
#include <cmath>
#include <utility>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "page.hpp"
#include "places.hpp"
#include "worlds_page.hpp"

namespace {

struct Answer {
    const char* label;
    const char* place;
};
constexpr std::array answers{Answer{"Save first", "worlds/save first"},
                             Answer{"Don't save", "worlds/don't save"},
                             Answer{"Cancel", "worlds/cancel"}};

void go_on(ControlsState& state) {
    const std::function<void()> with = std::move(*state.question.waiting);
    state.question.waiting.reset();
    with();
}

std::string question_text(const ControlsState& state) {
    if (!state.run.status.idle) {
        return "finishing step...";
    }
    const std::string of = state.map.world.seed == 0 ? "this world" : seed_text(state);
    const double years = std::round(age_yr(state));
    return years > 0.0 ? lm::grouped_text(years) + " yr of " + of + " are not saved."
                       : "A step of " + of + " is not saved.";
}

// Whether the buttons have room beside one another; else each has its own line.
bool answers_fit(float width) {
    float needed = -ImGui::GetStyle().ItemSpacing.x;
    for (const Answer& answer : answers) {
        needed += small_button_width(answer.label) + ImGui::GetStyle().ItemSpacing.x;
    }
    return needed <= width;
}

}  // namespace

void replace_world(ControlsState& state, std::function<void()> with) {
    if (state.open_page == Page::none &&
        (!state.run.status.idle || world_would_be_lost(state))) {
        open_worlds(state);
    }
    state.question.waiting = std::move(with);
    go_on_when_settled(state);
}

void go_on_when_settled(ControlsState& state) {
    if (state.question.waiting && state.run.status.idle && !world_would_be_lost(state)) {
        go_on(state);
    }
}

float ask_height(const ControlsState& state, float width) {
    const float rows = answers_fit(width) ? 1.0f : static_cast<float>(answers.size());
    return ImGui::CalcTextSize(question_text(state).c_str(), nullptr, false, width).y +
           rows * ImGui::GetFrameHeightWithSpacing();
}

void ask_box(ControlsState& state, float width) {
    if (!state.question.waiting) {
        return;
    }
    state.question.text = question_text(state);
    const bool fit = answers_fit(width);
    std::array<bool, answers.size()> pressed{};
    ImGui::BeginGroup();
    wrapped_text(state.question.text, ImGui::GetCursorPosX() + width, changed_colour);
    // What is on screen is not yet what would be saved or lost.
    ImGui::BeginDisabled(!state.run.status.idle);
    for (std::size_t k = 0; k < answers.size(); ++k) {
        if (fit && k > 0) {
            ImGui::SameLine();
        }
        pressed[k] = ImGui::Button(answers[k].label);
        mark(state.places, answers[k].place);
    }
    ImGui::EndDisabled();
    ImGui::EndGroup();
    mark(state.places, "worlds/question");
    const auto [save_first, do_not_save, cancel] = pressed;
    if (do_not_save) {
        go_on(state);
    } else if (save_first) {
        save_world(state);  // go_on_when_settled goes on if nothing would be lost any more
    } else if (cancel) {
        state.question.waiting.reset();
    }
}
