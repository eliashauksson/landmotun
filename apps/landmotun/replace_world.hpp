// What replaces the world on screen goes through here: a tile, a typed path and Browse on the page
// of worlds, and Create on the New map page. If the world is not saved, a question comes first, on
// the page that is open.
#pragma once

#include <functional>
#include <optional>
#include <string>

struct ControlsState;

struct Question {
    // What to do once the run has settled and, if the world would be lost, the user has said so.
    std::optional<std::function<void()>> waiting;
    std::string text;  // as ask_box drew it last
};

// Does what replaces the world on screen: at once if the run has settled and nothing would be
// lost, else once it has settled (go_on_when_settled) and the user has answered ask_box. Opens
// the page of worlds if no page is open. A later call takes the place of the one before, and
// show_page (page.hpp) drops what is waiting.
void replace_world(ControlsState& state, std::function<void()> with);
// Goes on without a question if there is nothing to lose. Every frame.
void go_on_when_settled(ControlsState& state);
// The question, if there is one, and its three buttons at the cursor. ask_height is what it needs.
void ask_box(ControlsState& state, float width);
float ask_height(const ControlsState& state, float width);
