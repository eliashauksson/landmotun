// The page of saved worlds: a picture of every world in out/worlds, and the ways to save the one
// on screen, to open another and to export. Opened by the world's button at the top right
// (panels.hpp).
#pragma once

#include <filesystem>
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
};

// Opens the page, which pauses the run and closes the panel, and reads the list.
void open_worlds(ControlsState& state);
// Draws the page, which has to be open. Recorded as page.hpp says, with "worlds/tiles",
// "worlds/tile/<path>" and the buttons in it.
void worlds_page(ControlsState& state, Pictures& pictures);

// The world on screen: its file's name, or its seed with "not saved" in yellow. The name is cut
// to width.
ColouredLine world_title(const ControlsState& state, float width);
double age_yr(const ControlsState& state);
std::string seed_text(const ControlsState& state);  // "seed 1", or "world" without one
// The name that a save and an export now take. checked_name throws why no file can have it.
std::string name_to_save(const ControlsState& state);
std::string checked_name(const ControlsState& state);
// "Save", "Save first" and Ctrl+S: writes the world on screen and then its picture. Nothing while a
// map is made. world_saved (controls.hpp) says whether that is now the world on screen.
void save_world(ControlsState& state);
// After a save, a load and a new map: the world on screen is that of this file, or of none. Sets
// its name and what it is saved as, drops the typed name, and adds a file from another folder to
// the list's end.
void name_world(ControlsState& state, const std::optional<std::filesystem::path>& path);
