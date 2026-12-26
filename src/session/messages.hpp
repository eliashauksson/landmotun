#pragma once

// What the app's message box says, and when it shows. The texts come from the engine and
// from the app's actions (failure_of, session/failure.hpp); the engine's own words for a
// refused step stay as they are for lmcli and are put more plainly here. Also what the 3D
// view's corner says.

#include <optional>
#include <string>

#include "core/view3d.hpp"

namespace lm {

struct PlainMessage {
    std::string title;
    std::string advice;  // may be empty
};

// text as a title and what stands below it. A refused step gets advice where its cause is
// known by the words of the error; tests/test_messages.cpp has the engine throw them.
PlainMessage plain_words(const std::string& text);

struct MessageState {
    bool problem = false;
    bool work = false;  // under way: "making the new map..."
    double age_s = 0.0;
};

inline constexpr double good_news_s = 4.0;
inline constexpr double work_wait_s = 0.4;  // shorter work shows no message

// A problem stays until it is closed; good news goes by itself.
bool message_visible(const MessageState& message);

// What is not to scale in the 3D view, "heights 2x, rivers wider", or "true to scale". rivers
// is the look they were drawn in (DrawStats::rivers), nothing where none are drawn.
std::string scale_text(double exaggeration, std::optional<Look> rivers);

}  // namespace lm
