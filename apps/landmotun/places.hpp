// Where the groups of controls over the picture stand, and how they look.
//
// Each group is a window of Dear ImGui without a title bar that cannot be moved, sizes
// itself to its content and is placed every frame. Its place follows from where its
// neighbour was drawn in the last frame (Places::last), never from a fixed number, so that
// a larger font or a longer text pushes the neighbours along. Sizes are in font sizes.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

constexpr ImVec4 rgb(int r, int g, int b, float alpha = 1.0f) {
    return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
            static_cast<float>(b) / 255.0f, alpha};
}

inline constexpr ImVec4 play_colour = rgb(47, 113, 70);
inline constexpr ImVec4 changed_colour = rgb(255, 210, 100);  // of a value that is not the usual one
inline constexpr ImVec4 group_colour = rgb(143, 193, 245);    // of the title of some settings
inline constexpr ImVec4 error_colour{1.0f, 0.45f, 0.40f, 1.0f};  // of what reports something wrong

struct ColouredText {
    std::string text;
    ImVec4 colour;
};
using ColouredLine = std::vector<ColouredText>;

// A window that stays where it is put and sizes itself to its content.
inline constexpr ImGuiWindowFlags fixed_window =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
    ImGuiWindowFlags_NoFocusOnAppearing;

struct Box {
    ImVec2 min;
    ImVec2 max;
};

// Where groups ("bar", "message", "notice") and controls ("bar/play") were drawn, by name.
// Neighbours are placed by last; --smoke clicks a control where both agree.
struct Places {
    std::map<std::string, Box, std::less<>> last;  // the whole frame before
    std::map<std::string, Box, std::less<>> now;
    void new_frame();  // now becomes last
};

// Colours, rounding, spacing and the font, for a display of this scale. Once, at the start.
// The soft text is ImGui's disabled text.
void app_style(float scale);

bool window_below(float count);  // whether the window is less than this many font sizes wide
bool narrow_window();            // window_below(75)
float font_sizes(float count);
float place_gap();     // 0.8 font sizes: from the window's edge and between groups

// Where this group or control was in the last frame; nothing if it was not drawn.
std::optional<Box> last_box(const Places& places, const char* name);

// The lower edge for what stands above this group: place_gap() above its top, or above the
// window's lower edge if it was not drawn in the last frame.
float edge_above(const Places& places, const char* name);

// The same for what stands below it: place_gap() below its lower edge, or the window's upper.
float edge_below(const Places& places, const char* name);
// place_gap() from the window's.
float left_edge();
float right_edge();

// A fixed window that sizes itself to its content; width 0: as wide as that needs. Its
// point pivot, from (0, 0) for the upper left corner to (1, 1), is put at at. With a
// most_height it scrolls instead of becoming higher; it then needs a width. more: further flags
// of the window.
void begin_place(const char* name, ImVec2 at, ImVec2 pivot, float width = 0.0f,
                 float most_height = 0.0f, ImGuiWindowFlags more = 0);
void end_place(Places& places, const char* name);

void mark(Places& places, const char* name);  // the last item drawn

float small_button_width(const char* label);
// Goes on in the last item's line, for an item of this width at the line's right end, or beside
// the last one if there is no more room.
void at_right_end(float width);
// A button of this colour, and one that is lit while it stands for what is chosen or open.
// Both return whether they were pressed.
bool button_in(ImVec4 colour, const char* label, ImVec2 size = {});
bool lit_button(const char* label, bool lit, ImVec2 size);

// A list that looks like a button of this width and shows this text. True while it is open;
// then call ImGui::EndCombo.
bool begin_list(const char* id, const std::string& shown, float width);

// The small x at the right end of the last item's line, recorded as "<name>/close". Returns
// whether it was pressed.
bool close_button(Places& places, const char* name);

// The text, or its start with "..." after it if it is wider.
std::string shortened(const std::string& text, float width);

// Text that wraps at right, or for 0 at the end of the window or column. And one that leaves
// room for the close_button of its line.
void wrapped_text(const std::string& text, float right);
void wrapped_text(const std::string& text, float right, ImVec4 colour);
void wrapped_title(const std::string& text);

// Two columns in the window being drawn: what, softly, and its value, which wraps at the
// window's edge. The first is names_width font sizes wide. If begin_rows gives true, call
// value_row for each and then end_rows.
bool begin_rows(const char* id, float names_width);
void value_row(const char* name, const std::string& value);
void end_rows();

// What lies over what, whichever was shown or clicked last: the numbers at the back, then the
// pinned card, a page, the panels at the right, the groups, the corner button, the message, that
// of a crash, and in front the open lists. A new window gets its line in places.cpp. Call it once
// all windows of a frame are built.
void order_windows();
