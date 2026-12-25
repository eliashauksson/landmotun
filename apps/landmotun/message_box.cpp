#include "message_box.hpp"

#include <algorithm>

#include <imgui.h>

#include "controls.hpp"
#include "core/timer.hpp"
#include "places.hpp"
#include "session/messages.hpp"

namespace {

constexpr float widest = 34.0f;  // font sizes
constexpr ImVec4 problem_back{42 / 255.0f, 26 / 255.0f, 26 / 255.0f, 0.98f};
constexpr ImVec4 problem_border{224 / 255.0f, 86 / 255.0f, 75 / 255.0f, 1.0f};

void wrapped(const std::string& text, float right) {
    ImGui::PushTextWrapPos(right);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
}

}  // namespace

bool message_shown(const ControlsState& state) {
    if (state.status.empty() || (state.hidden && !state.status_is_error)) {
        return false;
    }
    return lm::message_visible({.problem = state.status_is_error,
                                .work = state.status_is_work,
                                .age_s = lm::seconds_since(state.status_since)});
}

void message_box(ControlsState& state) {
    if (!message_shown(state)) {
        return;
    }
    const lm::PlainMessage message = lm::plain_words(state.status);
    const ImGuiViewport* window = ImGui::GetMainViewport();
    const float width = std::min(widest * ImGui::GetFontSize(),
                                 window->WorkSize.x - 2.0f * place_gap());
    // In a narrow window it would cover the notice, so it stands above that.
    const bool above_notice = narrow_window() && state.places.last.contains("notice");
    const float bottom = edge_above(state.places, above_notice ? "notice" : "bar");
    if (state.status_is_error) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, problem_back);
        ImGui::PushStyleColor(ImGuiCol_Border, problem_border);
    }
    begin_place("message", ImVec2(window->WorkPos.x + 0.5f * window->WorkSize.x, bottom),
                ImVec2(0.5f, 1.0f), width);
    if (state.status_is_error) {
        ImGui::PopStyleColor(2);
    }
    const ImGuiStyle& style = ImGui::GetStyle();
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const float close_at = right - ImGui::CalcTextSize("x").x - 2.0f * style.FramePadding.x;
    wrapped(message.title, close_at - style.ItemSpacing.x);
    ImGui::SameLine(close_at);
    const bool close = ImGui::SmallButton("x");
    mark(state.places, "message/close");
    if (!message.advice.empty()) {
        wrapped(message.advice, right);
    }
    end_place(state.places, "message");
    if (close) {
        close_message(state);
    }
}

void close_message(ControlsState& state) {
    state.status.clear();
    state.status_is_error = false;
    state.status_is_work = false;
}
