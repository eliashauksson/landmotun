// The page of saved worlds: a picture of every world in out/worlds, and the ways to save the one
// on screen, to open another and to export. Opened by the world's button at the top right
// (panels.hpp). Also the question that comes before a world that is not saved is replaced.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "panels.hpp"
#include "session/world_files.hpp"

struct ControlsState;
class Pictures;

struct WorldsPage {
    // The name to save under. Until something is typed it is the suggested one (name_to_save);
    // a save, a load and a new map end what was typed.
    std::string name;
    bool typed = false;
    int name_widget = 0;  // changed to drop what is being edited
    std::vector<lm::WorldFile> worlds;             // as read when the page opened or after a save
    std::vector<std::filesystem::path> elsewhere;  // opened in this session, not in out/worlds
    // What to do once the run has settled and, if the world would be lost, the user has said so.
    std::optional<std::function<void()>> waiting;
    std::string question;  // as ask_box drew it last
};

// Opens the page, which pauses the run and closes the panel, and reads the list.
void open_worlds(ControlsState& state);
// Draws the page, which has to be open. Recorded as page.hpp says, with "worlds/tiles",
// "worlds/tile/<path>" and the buttons in it.
void worlds_page(ControlsState& state, Pictures& pictures);

// The world on screen: its file's name, or its seed with "not saved" in yellow. The name is cut
// to width.
ColouredLine world_title(const ControlsState& state, float width);
// The name that a save now takes.
std::string name_to_save(const ControlsState& state);
// "Save", "Save first" and Ctrl+S: writes the world on screen and then its picture. False, with a
// message, if the world could not be saved. Nothing while a map is made.
bool save_world(ControlsState& state);
// What a new map and a loaded one change here: the world's name (none for a new one), the typed
// name, and for a file from another folder the list's end.
void name_world(ControlsState& state, const std::optional<std::filesystem::path>& path);

// Does what replaces the world on screen: at once if the run has settled and nothing would be
// lost, else once it has settled (go_on_when_settled) and the user has answered ask_box. The
// question stands on the page that is open, or on this one, which then opens. A later call
// takes the place of the one before.
void replace_world(ControlsState& state, std::function<void()> with);
// Goes on without a question if there is nothing to lose. Every frame.
void go_on_when_settled(ControlsState& state);
// The question, if there is one, and its three buttons at the cursor. ask_height is what it needs.
void ask_box(ControlsState& state, float width);
float ask_height(const ControlsState& state, float width);
