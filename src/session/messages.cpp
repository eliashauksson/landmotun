#include "session/messages.hpp"

#include <cstddef>
#include <format>
#include <string_view>

namespace lm {

PlainMessage plain_words(const std::string& text) {
    constexpr std::string_view step_failed = "Step failed: ";
    constexpr std::string_view failed = " failed: ";
    const auto has = [&](const char* words) { return text.find(words) != std::string::npos; };
    if (text.starts_with(step_failed)) {
        PlainMessage message{"Play paused because the app refused a step",
                             text.substr(step_failed.size())};
        if (has("did not converge")) {
            message.advice = "Sediment in the rivers did not settle. Try a shorter step or lower "
                             "\"drop load on rock\" or \"drop load on sediment\" in Processes.";
        } else if (has("diffusion: one step would need more than")) {
            message.advice = "Soil creeps too fast for this step. Try a shorter step or lower "
                             "\"soil creeps downhill\" in Processes.";
        }
        return message;
    }
    if (const std::size_t at = text.find(failed); at != std::string::npos) {
        // The title keeps " failed", without the colon.
        return {text.substr(0, at + failed.size() - 2), text.substr(at + failed.size())};
    }
    const std::size_t line = text.find('\n');
    if (line == std::string::npos) {
        return {text, ""};
    }
    return {text.substr(0, line), text.substr(line + 1)};
}

bool message_visible(const MessageState& message) {
    if (message.problem) {
        return true;
    }
    return message.work ? message.age_s >= work_wait_s : message.age_s < good_news_s;
}

std::string scale_text(double exaggeration, std::optional<Look> rivers) {
    std::string text;
    if (exaggeration != 1.0) {
        text = std::format("heights {:.3g}x", exaggeration);
    }
    if (rivers == Look::scenic) {
        text += text.empty() ? "rivers wider" : ", rivers wider";
    }
    return text.empty() ? "true to scale" : text;
}

}  // namespace lm
