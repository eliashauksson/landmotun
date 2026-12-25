// The snapshot path field, which completes what is typed (Tab, and a list to
// click), and the desktop's file dialog behind Browse...
//
// SDL may call a dialog's callback from another thread, and after the app is
// gone. So the callback (file_dialog_done) only writes into a PickedFile that it
// holds a share of, and the UI thread takes the outcome from there
// (take_picked_file, controls.hpp). It never touches the app's state.
#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>

#include "places.hpp"

// What the field remembers from one frame to the next.
struct PathField {
    std::optional<std::string> listed;  // the text matches are of; none: find them again
    std::vector<std::string> matches;   // lm::path_matches of it
    int widget = 0;                    // changed to drop what is being edited
    bool list_hovered = false;
    bool refocus = false;     // a folder was clicked: back to typing
    bool cursor_to_end = false;
    // Where the field and the list's entries were last drawn, for --smoke.
    ImVec2 centre{0.0f, 0.0f};
    std::vector<ImVec2> entry_centres;
};

struct PickedFile {
    std::mutex mutex;  // guards path and error
    std::optional<std::string> path;   // chosen and not yet taken
    std::optional<std::string> error;  // why the dialog failed
};

// Puts next in the path, also while the field is being typed in: Dear ImGui would
// otherwise write what it holds back over it.
void replace_path(std::string& path, std::string next, PathField& field);

// Draws the field for a snapshot's path, recorded as place, with its list. The list leaves clear
// the field and the row under it. Returns whether Enter was pressed in it.
bool path_field(Places& places, const char* place, std::string& path, PathField& field);

// Opens a dialog for a snapshot in current, or in its folder. One may be open
// already: a dialog whose callback never comes must not block the next, and of
// several answers the last wins.
void open_snapshot_dialog(const std::shared_ptr<PickedFile>& picked, const std::string& current);

// The dialog's callback. userdata is a std::shared_ptr<PickedFile> made with new,
// which this deletes.
void SDLCALL file_dialog_done(void* userdata, const char* const* filelist, int filter);
