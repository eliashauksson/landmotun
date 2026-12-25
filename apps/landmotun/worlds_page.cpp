#include "worlds_page.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_stdlib.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "core/units.hpp"
#include "help.hpp"
#include "io/png.hpp"
#include "io/toml_write.hpp"
#include "page.hpp"
#include "path_field.hpp"
#include "pictures.hpp"
#include "places.hpp"
#include "session/failure.hpp"

namespace {

namespace fs = std::filesystem;

// In font sizes.
constexpr float least_tile = 14.0f;
constexpr float tile_gap = 0.8f;
constexpr float tile_pad = 0.35f;
constexpr float name_width = 18.0f;
constexpr float least_path = 5.0f;
constexpr float header_name_width = 24.0f;
constexpr float title_gap = 1.0f;
constexpr float scroll_bar = 0.7f;
constexpr float tooltip_width = 24.0f;

constexpr float picture_shape = 0.8f;  // the height of a tile's picture over its width
constexpr int widest_picture = 4096;   // pixels; a larger file is not one of ours

constexpr ImVec4 no_picture = rgb(58, 64, 72);

struct Answer {
    const char* label;
    const char* place;
};
constexpr std::array answers{Answer{"Save first", "worlds/save first"},
                             Answer{"Don't save", "worlds/don't save"},
                             Answer{"Cancel", "worlds/cancel"}};

// ---- the world on screen ---------------------------------------------------

double age_yr(const ControlsState& state) {
    return state.map.world.time_s / lm::seconds_per_year;
}

// "seed 1"; a world without one has 0.
std::string seed_text(const ControlsState& state) {
    const std::uint64_t seed = state.map.world.seed;
    return seed == 0 ? "world" : "seed " + std::to_string(seed);
}

void refresh_worlds(ControlsState& state) {
    WorldsPage& page = state.worlds;
    page.worlds = lm::list_worlds(state.worlds_dir);
    for (const fs::path& path : page.elsewhere) {
        page.worlds.push_back(lm::world_file(path));
    }
}

bool in_worlds_folder(const ControlsState& state, const fs::path& path) {
    std::error_code error;
    const fs::path folder = path.has_parent_path() ? path.parent_path() : fs::path(".");
    return fs::equivalent(folder, state.worlds_dir, error) && !error;
}

// Why the picture could not be written, or nothing.
std::string write_picture(const ControlsState& state, const fs::path& path) {
    const std::string name = "Picture";
    const auto failure = lm::failure_of(name, [&] {
        const lm::WorldPicture picture = lm::world_picture(state.map);
        lm::write_png8(lm::world_picture_path(path), picture.width, picture.height, 3,
                       picture.rgb);
    });
    // Without "Picture failed: ", which would make a title of its own (lm::plain_words).
    return failure ? failure->substr((name + " failed: ").size()) : "";
}

// ---- the question ----------------------------------------------------------

void go_on(ControlsState& state) {
    const std::function<void()> with = std::move(*state.worlds.waiting);
    state.worlds.waiting.reset();
    with();
}

std::string question_text(const ControlsState& state) {
    if (!state.run.status.idle) {
        return "finishing step...";
    }
    const std::string of =
        state.map.world.seed == 0 ? std::string("this world") : seed_text(state);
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

// ---- the tiles -------------------------------------------------------------

std::string size_text(std::uintmax_t bytes) {
    const double kb = static_cast<double>(bytes) / 1e3;
    if (kb < 1e3) {
        return std::format("{:.0f} kB", kb);
    }
    return std::format("{:.{}f} MB", kb / 1e3, kb < 1e4 ? 1 : 0);
}

struct Tile {
    std::string name;
    std::array<std::string, 2> details;
    ImTextureID picture = ImTextureID_Invalid;
    float shape = 1.0f;  // the height of the picture's map over its width
};

float tile_height(float width) {
    return picture_shape * width + 3.0f * ImGui::GetTextLineHeight() +
           3.0f * font_sizes(tile_pad);
}

// The picture as large as fits, in the middle of its part of the tile, or a grey field.
void tile_picture(const Tile& tile, ImVec2 at, ImVec2 room) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (tile.picture == ImTextureID_Invalid) {
        draw->AddRectFilled(at, ImVec2(at.x + room.x, at.y + room.y),
                            ImGui::GetColorU32(no_picture));
        return;
    }
    const float width = std::max(std::min(room.x, room.y / tile.shape), 1.0f);
    const float height = std::max(std::min(width * tile.shape, room.y), 1.0f);
    const ImVec2 corner(std::floor(at.x + 0.5f * (room.x - width)),
                        std::floor(at.y + 0.5f * (room.y - height)));
    draw->AddImage(tile.picture, corner, ImVec2(corner.x + width, corner.y + height),
                   ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                   ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 1.0f)));
}

// Returns whether it was pressed.
bool draw_tile(const Tile& tile, float width) {
    const bool pressed = ImGui::Button("##tile", ImVec2(width, tile_height(width)));
    const float pad = font_sizes(tile_pad);
    ImVec2 at = ImGui::GetItemRectMin();
    at.x += pad;
    at.y += pad;
    const ImVec2 room(width - 2.0f * pad, picture_shape * width - pad);
    tile_picture(tile, at, room);
    at.y += room.y + pad;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), shortened(tile.name, room.x).c_str());
    for (const std::string& line : tile.details) {
        at.y += ImGui::GetTextLineHeight();
        draw->AddText(at, ImGui::GetColorU32(ImGuiCol_TextDisabled),
                      shortened(line, room.x).c_str());
    }
    return pressed;
}

struct SurfaceDeleter {
    void operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }
};
using Surface = std::unique_ptr<SDL_Surface, SurfaceDeleter>;

// Reads the file into pictures; false if it is no picture that can be shown.
bool read_picture(Pictures& pictures, const std::string& name, const fs::path& path) {
    const Surface file(SDL_LoadPNG(path.c_str()));
    if (!file || std::max(file->w, file->h) > widest_picture) {
        return false;
    }
    const Surface rgb(SDL_ConvertSurface(file.get(), SDL_PIXELFORMAT_RGB24));
    if (!rgb) {
        return false;
    }
    const auto row_bytes = 3 * static_cast<std::size_t>(rgb->w);
    std::vector<std::uint8_t> pixels(row_bytes * static_cast<std::size_t>(rgb->h));
    for (std::size_t row = 0; row < static_cast<std::size_t>(rgb->h); ++row) {
        const auto* from = static_cast<const std::uint8_t*>(rgb->pixels) +
                           row * static_cast<std::size_t>(rgb->pitch);
        std::copy_n(from, row_bytes, pixels.data() + row * row_bytes);
    }
    pictures.set(name, rgb->w, rgb->h, pixels);
    return true;
}

// Read when the tile is first seen. By the file's time too: a deleted world's name can be used
// again.
ImTextureID picture_of(lm::WorldFile& world, Pictures& pictures) {
    const std::string name =
        world.path.string() + " " + std::to_string(world.written.time_since_epoch().count());
    if (pictures.get(name) == ImTextureID_Invalid && world.has_picture) {
        world.has_picture = read_picture(pictures, name, lm::world_picture_path(world.path));
    }
    return pictures.get(name);
}

void path_tooltip(const std::string& text) {
    if (ImGui::BeginItemTooltip()) {
        wrapped_text(text, font_sizes(tooltip_width));
        ImGui::EndTooltip();
    }
}

void world_tile(ControlsState& state, Pictures& pictures, lm::WorldFile& world, float width) {
    Tile tile{.name = world.name, .details = {"cannot be read", size_text(world.bytes)}};
    if (world.head) {
        const lm::SnapshotHead& head = *world.head;
        tile.details = {std::format("{} x {} cells", head.nx, head.ny),
                        lm::grouped_text(std::round(head.time_s / lm::seconds_per_year)) +
                            " yr, " + size_text(world.bytes)};
        tile.shape = static_cast<float>(head.ny) / static_cast<float>(head.nx);
        if (ImGui::IsRectVisible(ImVec2(width, tile_height(width)))) {
            tile.picture = picture_of(world, pictures);
        }
    }
    ImGui::BeginDisabled(!world.head || state.run.status.busy);
    const bool pressed = draw_tile(tile, width);
    ImGui::EndDisabled();
    const std::string path = world.path.string();
    mark(state.places, ("worlds/tile/" + path).c_str());
    path_tooltip(world.head ? path : world.problem);
    if (pressed) {
        open_world(state, path);
    }
}

void new_map_tile(ControlsState& state, float width) {
    ImGui::BeginDisabled(state.run.status.busy);
    const bool pressed = ImGui::Button("##new map", ImVec2(width, tile_height(width)));
    // Each line in the middle, which a label of several lines is not.
    const ImVec2 low = ImGui::GetItemRectMin();
    const ImVec2 high = ImGui::GetItemRectMax();
    float y = 0.5f * (low.y + high.y) - 1.5f * ImGui::GetTextLineHeight();
    for (const char* line : {"+", "", "New map..."}) {
        const float x = 0.5f * (low.x + high.x - ImGui::CalcTextSize(line).x);
        ImGui::GetWindowDrawList()->AddText(ImVec2(std::floor(x), std::floor(y)),
                                            ImGui::GetColorU32(ImGuiCol_Text), line);
        y += ImGui::GetTextLineHeight();
    }
    ImGui::EndDisabled();
    mark(state.places, "worlds/new map");
    explain("run", "new map");
    if (pressed) {
        open_new_map(state);
    }
}

void tiles(ControlsState& state, Pictures& pictures, ImVec2 size) {
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, font_sizes(scroll_bar));
    ImGui::BeginChild("tiles", size);
    ImGui::PopStyleVar();
    const float gap = font_sizes(tile_gap);
    const float room = ImGui::GetContentRegionAvail().x;
    const int columns =
        std::max(static_cast<int>((room + gap) / (font_sizes(least_tile) + gap)), 1);
    const float width =
        std::floor((room + gap) / static_cast<float>(columns) - gap);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    new_map_tile(state, width);
    int column = 1;
    for (lm::WorldFile& world : state.worlds.worlds) {
        if (column < columns) {
            ImGui::SameLine();
        } else {
            column = 0;
        }
        ++column;
        ImGui::PushID(world.path.c_str());
        world_tile(state, pictures, world, width);
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    mark(state.places, "worlds/tiles");
}

// ---- the page's rows -------------------------------------------------------

void header(ControlsState& state) {
    constexpr const char* back = "Back to the land";
    begin_page("Worlds");
    float gap = font_sizes(title_gap);
    for (const ColouredText& part : world_title(state, font_sizes(header_name_width))) {
        ImGui::SameLine(0.0f, gap);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(part.colour, "%s", part.text.c_str());
        gap = 0.0f;
    }
    at_right_end(small_button_width(back));
    end_page_header(state, back);
}

void save_row(ControlsState& state) {
    WorldsPage& page = state.worlds;
    page.name = name_to_save(state);
    ImGui::SetNextItemWidth(font_sizes(name_width));
    ImGui::PushID(page.name_widget);
    if (ImGui::InputText("##name", &page.name)) {
        page.typed = true;
    }
    ImGui::PopID();
    mark(state.places, "worlds/name");
    explain("run", "save", "Ctrl+S");
    ImGui::SameLine();
    ImGui::BeginDisabled(state.run.status.busy);
    ImGui::PushStyleColor(ImGuiCol_Button, play_colour);
    const bool save = ImGui::Button("Save");
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    mark(state.places, "worlds/save");
    explain("run", "save", "Ctrl+S");
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    wrapped_text("in out/worlds, never over an existing file", 0.0f);
    ImGui::PopStyleColor();
    if (save) {
        save_world(state);
    }
}

void foot(ControlsState& state) {
    begin_foot(ImGui::GetFrameHeight());
    if (ImGui::Button("Picture (F12)")) {
        state.screenshot_requested = true;
    }
    mark(state.places, "worlds/picture");
    explain("run", "picture", "F12");
    ImGui::SameLine();
    if (ImGui::Button("Export heights")) {
        export_action(state);
    }
    mark(state.places, "worlds/export");
    explain("run", "export heights");
    ImGui::SameLine();
    const float buttons = small_button_width("Open") + small_button_width("Browse...") +
                          2.0f * ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(
        std::max(ImGui::GetContentRegionAvail().x - buttons, font_sizes(least_path)));
    bool open = path_field(state.places, "worlds/path", state.snapshot_path, state.snapshot_field);
    ImGui::SameLine();
    ImGui::BeginDisabled(state.run.status.busy || state.snapshot_path.empty());
    open = ImGui::Button("Open") || open;
    ImGui::EndDisabled();
    mark(state.places, "worlds/open");
    explain("run", "open");
    ImGui::SameLine();
    ImGui::BeginDisabled(state.run.status.busy);
    if (ImGui::Button("Browse...")) {
        browse_action(state);
    }
    ImGui::EndDisabled();
    mark(state.places, "worlds/browse");
    explain("run", "open");
    if (open) {
        load_action(state);
    }
}

}  // namespace

ColouredLine world_title(const ControlsState& state, float width) {
    const ImVec4 colour = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    if (world_saved(state)) {
        return {{shortened(state.world_name, width), colour}};
    }
    return {{shortened(seed_text(state), width) + ", ", colour}, {"not saved", changed_colour}};
}

std::string name_to_save(const ControlsState& state) {
    return state.worlds.typed ? state.worlds.name
                              : lm::suggested_name(state.map.world.seed, age_yr(state));
}

bool save_world(ControlsState& state) {
    if (state.run.status.busy) {
        return false;
    }
    bool saved = false;
    run_action(state, "Save", [&] {
        const std::string name = name_to_save(state);
        if (const auto problem = lm::name_problem(name)) {
            throw std::runtime_error(*problem);
        }
        const fs::path path = lm::write_world(state.map, state.worlds_dir, name);
        saved = true;
        state.saved_at_steps = shown_steps(state.run);
        name_world(state, path);
        const std::string reason = write_picture(state, path);
        if (!reason.empty()) {
            return "saved " + path.string() + ", but without a picture\n" + reason;
        }
        // While a run plays, the map is the last picture of it.
        return "saved " + path.string() + " (at " + lm::toml_float(age_yr(state)) + " yr)";
    });
    if (state.open_page == Page::worlds) {
        refresh_worlds(state);
    }
    return saved;
}

void name_world(ControlsState& state, const std::optional<fs::path>& path) {
    WorldsPage& page = state.worlds;
    page.typed = false;
    ++page.name_widget;
    state.world_name = path ? lm::world_name(*path) : "";
    if (!path || in_worlds_folder(state, *path)) {
        return;
    }
    std::error_code error;
    const fs::path whole = fs::weakly_canonical(*path, error);
    if (!error && std::ranges::find(page.elsewhere, whole) == page.elsewhere.end()) {
        page.elsewhere.push_back(whole);
    }
}

void open_worlds(ControlsState& state) {
    show_page(state, Page::worlds);
    refresh_worlds(state);
}

void replace_world(ControlsState& state, std::function<void()> with) {
    if (state.open_page == Page::none &&
        (!state.run.status.idle || world_would_be_lost(state))) {
        open_worlds(state);
    }
    state.worlds.waiting = std::move(with);
    go_on_when_settled(state);
}

void go_on_when_settled(ControlsState& state) {
    if (state.worlds.waiting && state.run.status.idle && !world_would_be_lost(state)) {
        go_on(state);
    }
}

float ask_height(const ControlsState& state, float width) {
    const float rows = answers_fit(width) ? 1.0f : static_cast<float>(answers.size());
    return ImGui::CalcTextSize(question_text(state).c_str(), nullptr, false, width).y +
           rows * ImGui::GetFrameHeightWithSpacing();
}

void ask_box(ControlsState& state, float width) {
    if (!state.worlds.waiting) {
        return;
    }
    state.worlds.question = question_text(state);
    const bool fit = answers_fit(width);
    std::array<bool, answers.size()> pressed{};
    ImGui::BeginGroup();
    ImGui::PushStyleColor(ImGuiCol_Text, changed_colour);
    wrapped_text(state.worlds.question, ImGui::GetCursorPosX() + width);
    ImGui::PopStyleColor();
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
    if (do_not_save || (save_first && save_world(state))) {
        go_on(state);
    } else if (cancel) {
        state.worlds.waiting.reset();
    }
}

void worlds_page(ControlsState& state, Pictures& pictures) {
    header(state);
    save_row(state);
    ask_box(state, ImGui::GetContentRegionAvail().x);
    tiles(state, pictures, page_room(state.places));
    foot(state);
    end_page(state);
}
