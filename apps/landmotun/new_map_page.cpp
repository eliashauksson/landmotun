#include "new_map_page.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "core/units.hpp"
#include "help.hpp"
#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "pictures.hpp"
#include "places.hpp"
#include "process_panel.hpp"
#include "session/failure.hpp"
#include "session/new_map_settings.hpp"

namespace {

using lm::NumberSetting;
using lm::WholeSetting;

// In font sizes. The controls and the numbers stand below one another, clear of the names.
constexpr float settings_width = 31.0f;
constexpr float control_at = 11.2f;
constexpr float slider_width = 9.0f;
constexpr float number_at = 20.7f;
constexpr float number_width = 5.0f;
constexpr float seed_width = 10.5f;
constexpr float unit_gap = 0.35f;
constexpr float group_gap = 0.4f;
constexpr float title_size = 1.25f;
constexpr float edge_gap = 0.3f;
constexpr float scroll_bar = 0.7f;

constexpr float narrow_preview = 0.5f;  // of the window's height, at most

constexpr std::array cell_choices{256, 512, 1024, 2048};
constexpr std::uint64_t largest_new_seed = 999'999;

constexpr ImVec4 page_colour = rgb(23, 28, 35);
constexpr ImVec4 closed_colour = rgb(58, 42, 40);

constexpr const char* picture_name = "new map";
constexpr const char* edge_text(lm::EdgeKind kind) {
    return kind == lm::EdgeKind::outlet ? "water leaves" : "closed";
}

template <typename Setting>
std::string field_name(const Setting& setting) {
    return std::string(setting.section) + "." + std::string(setting.key);
}

const WholeSetting& whole(std::string_view key) {
    return *std::ranges::find(lm::new_map_whole_numbers(), key, &WholeSetting::key);
}

void group_title(std::string_view name) {
    ImGui::Dummy(ImVec2(0.0f, font_sizes(group_gap)));
    ImGui::TextColored(group_colour, "%s", std::string(name).c_str());
}

void row_name(const std::string& name) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name.c_str());
}

void number_setting(ControlsState& state, const NumberSetting& setting) {
    NewMapPage& page = state.new_map;
    const std::string name = field_name(setting);
    NumberField& field = page.fields[name];
    const std::string place = "page/" + name;
    ImGui::PushID(name.c_str());
    row_name(name_on_screen(setting.section, setting.key));
    explain(setting);
    NumberRow row{.place = place,
                  .shown = lm::shown_value(setting, page.config),
                  .number_at = font_sizes(number_at),
                  .number_width = number_width,
                  .setting = &setting};
    if (setting.slider) {
        row.slider = slider_of(*setting.slider, slider_width);
        ImGui::SameLine(font_sizes(control_at));
    }
    const double shown = number_row(state.places, field, row, [&](double value) {
        lm::Config next = page.config;
        lm::set_shown_value(setting, next, value);
        auto problem = lm::new_map_refusal(setting, lm::with_new_map(state.defaults, next));
        if (!problem) {
            page.config = next;
        }
        return problem;
    });
    // While it is dragged too: there is no run to disturb, and the picture follows.
    if (field.held && shown != row.shown) {
        lm::set_shown_value(setting, page.config, shown);
    }
    if (!setting.unit.empty()) {
        ImGui::SameLine(0.0f, font_sizes(unit_gap));
        ImGui::TextDisabled("%s", std::string(setting.unit).c_str());
    }
    number_problem(state.places, field, place);
    ImGui::PopID();
}

void whole_field(ControlsState& state, const WholeSetting& setting, float at, float width) {
    NewMapPage& page = state.new_map;
    const std::string name = field_name(setting);
    ImGui::PushID(name.c_str());
    row_name(name_on_screen(setting.section, setting.key));
    explain(setting.section, setting.key);
    ImGui::SameLine(font_sizes(at));
    whole_row(state.places, page.fields[name], "page/" + name, setting.value(page.config),
              lm::whole_range(setting), width,
              [&](std::uint64_t value) { setting.set(page.config, value); });
    explain(setting.section, setting.key);
    ImGui::PopID();
}

void whole_setting(ControlsState& state, const WholeSetting& setting) {
    whole_field(state, setting, number_at, number_width);
    const std::string name = field_name(setting);
    number_problem(state.places, state.new_map.fields[name], "page/" + name);
}

void seed_row(ControlsState& state) {
    NewMapPage& page = state.new_map;
    const WholeSetting& seed = whole("seed");
    whole_field(state, seed, control_at, seed_width);
    ImGui::SameLine();
    if (ImGui::Button("new seed")) {
        std::random_device source;
        page.config.terrain.seed =
            std::uniform_int_distribution<std::uint64_t>(1, largest_new_seed)(source);
        page.fields.erase(field_name(seed));
    }
    mark(state.places, "page/new seed");
    explain("run", "new seed");
    number_problem(state.places, page.fields[field_name(seed)], "page/" + field_name(seed));
}

void cells_row(ControlsState& state) {
    NewMapPage& page = state.new_map;
    lm::MapConfig& map = page.config.map;
    row_name(name_on_screen("run", "cells"));
    explain("run", "cells");
    ImGui::SameLine(font_sizes(control_at));
    for (const int cells : cell_choices) {
        const std::string label = std::to_string(cells);
        if (lit_button(label.c_str(), std::max(map.nx, map.ny) == cells, ImVec2())) {
            if (page.cells_given != std::array{map.nx, map.ny}) {
                page.cells_from = {map.nx, map.ny};
            }
            map.nx = page.cells_from[0];
            map.ny = page.cells_from[1];
            map = lm::with_cells(map, cells);
            page.cells_given = {map.nx, map.ny};
            page.fields.erase(field_name(whole("nx")));
            page.fields.erase(field_name(whole("ny")));
        }
        mark(state.places, ("page/cells/" + label).c_str());
        explain("run", "cells");
        ImGui::SameLine(0.0f, 1.0f);
    }
    ImGui::NewLine();
    const double dx = map.dx_m();
    ImGui::SetCursorPosX(font_sizes(control_at));
    ImGui::TextDisabled("%s", std::format("{:.6g} m cells, map {:.6g} x {:.6g} km", dx,
                                          map.width_m / 1000.0, map.ny * dx / 1000.0)
                                  .c_str());
}

// Of these settings those of one group.
void group_rows(ControlsState& state, std::span<const NumberSetting> settings,
                std::string_view group) {
    for (const NumberSetting& setting : settings) {
        if (setting.group == group) {
            number_setting(state, setting);
        }
    }
}

void main_rows(ControlsState& state) {
    const std::span<const NumberSetting> settings = lm::new_map_main_numbers();
    ImGui::TextColored(group_colour, "Land");
    seed_row(state);
    group_rows(state, settings, "Land");
    group_title("Size");
    group_rows(state, settings, "Size");
    cells_row(state);
    group_title("Rock");
    group_rows(state, settings, "Rock");
    group_title(settings.back().group);
    group_rows(state, settings, settings.back().group);
}

void more_rows(ControlsState& state) {
    const std::span<const NumberSetting> settings = lm::new_map_more_numbers();
    group_title("Land");
    whole_setting(state, whole("octaves"));
    group_rows(state, settings, "Land");
    group_title("Size");
    whole_setting(state, whole("nx"));
    whole_setting(state, whole("ny"));
    group_title("Rock");
    group_rows(state, settings, "Rock");
    group_title(settings.back().group);
    group_rows(state, settings, settings.back().group);
}

void more_button(ControlsState& state) {
    NewMapPage& page = state.new_map;
    const std::span<const NumberSetting> numbers = lm::new_map_more_numbers();
    const std::span<const WholeSetting> wholes = lm::new_map_whole_numbers().subspan(1);
    const auto is_refused = [&page](const auto& setting) {
        return !page.fields[field_name(setting)].problem.empty();
    };
    // A refused number cannot be hidden.
    const bool refused = std::ranges::any_of(numbers, is_refused) ||
                         std::ranges::any_of(wholes, is_refused);
    ImGui::Dummy(ImVec2(0.0f, font_sizes(group_gap)));
    ImGui::BeginDisabled(page.more && refused);
    const std::string label =
        page.more ? "fewer settings"
                  : std::format("more settings ({})", numbers.size() + wholes.size());
    if (ImGui::Button((label + "###more").c_str())) {
        page.more = !page.more;
    }
    ImGui::EndDisabled();
    mark(state.places, "page/more");
    explain("run", "more settings");
}

void settings(ControlsState& state, ImVec2 size) {
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, font_sizes(scroll_bar));
    // It scrolls sideways too, in a window narrower than the rows.
    ImGui::BeginChild("settings", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PopStyleVar();
    main_rows(state);
    more_button(state);
    if (state.new_map.more) {
        more_rows(state);
    }
    ImGui::Dummy(ImVec2(0.0f, font_sizes(group_gap)));
    std::string processes = "The settings under Processes stay as they are.";
    if (const std::size_t changed = changed_processes(state); changed > 0) {
        processes += std::format(" {} {} from the defaults.", changed,
                                 changed == 1 ? "differs" : "differ");
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    wrapped_text(processes, 0.0f);
    ImGui::PopStyleColor();
    ImGui::EndChild();
    mark(state.places, "page/settings");
}

void update_preview(NewMapPage& page, Pictures& pictures) {
    if (page.previewed_map == page.config.map && page.previewed_terrain == page.config.terrain) {
        return;
    }
    page.previewed_map = page.config.map;
    page.previewed_terrain = page.config.terrain;
    page.preview_problem.clear();
    // A map of an extreme width has no heights (map_preview).
    if (const auto failure = lm::failure_of("Preview", [&] {
            lm::MapPreview made = lm::map_preview(page.config);
            pictures.set(picture_name, made.nx, made.ny, made.rgb);
            page.shown = std::move(made);
            page.shape = static_cast<float>(page.config.map.ny) /
                         static_cast<float>(page.config.map.nx);
        })) {
        page.preview_problem = *failure;
    }
}

void edge_button(ControlsState& state, const lm::EdgeSetting& edge, ImVec2 at, ImVec2 size) {
    lm::EdgeKind& kind = state.new_map.config.boundary.*edge.edge;
    const std::string key(edge.key);
    ImGui::SetCursorScreenPos(at);
    ImGui::PushStyleColor(ImGuiCol_Button, kind == lm::EdgeKind::closed
                                               ? closed_colour
                                               : ImGui::GetStyleColorVec4(ImGuiCol_Button));
    if (ImGui::Button((std::string(edge_text(kind)) + "###" + key).c_str(), size)) {
        kind = kind == lm::EdgeKind::outlet ? lm::EdgeKind::closed : lm::EdgeKind::outlet;
    }
    ImGui::PopStyleColor();
    mark(state.places, ("page/edge/" + key).c_str());
    explain("boundary", key);
}

void centred_text(const std::string& text, float middle, float y) {
    ImGui::SetCursorScreenPos(ImVec2(middle - 0.5f * ImGui::CalcTextSize(text.c_str()).x, y));
    ImGui::TextDisabled("%s", text.c_str());
}

// The picture with its edges' buttons around it and two lines below, as large as fits into the
// size at the cursor.
void preview(ControlsState& state, const Pictures& pictures, ImVec2 size) {
    const NewMapPage& page = state.new_map;
    if (!page.shown) {
        return;
    }
    const float gap = font_sizes(edge_gap);
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 button(small_button_width(edge_text(lm::EdgeKind::outlet)),
                        ImGui::GetFrameHeight());
    const float beside = 2.0f * (button.x + gap);
    const float above = button.y + gap;
    const float below = button.y + 2.0f * gap + 2.0f * line;
    const float width = std::min(size.x - beside, (size.y - above - below) / page.shape);
    // A long, thin map is still seen.
    const float least = ImGui::GetFontSize();
    const ImVec2 picture(std::max(width, least), std::max(width * page.shape, least));

    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float middle_x = start.x + 0.5f * size.x;
    const ImVec2 at(middle_x - 0.5f * picture.x, start.y + above);
    const float middle_y = at.y + 0.5f * picture.y;
    ImGui::BeginGroup();
    const float side_y = middle_y - 0.5f * button.y;
    const float middle_button = middle_x - 0.5f * button.x;
    const std::array<ImVec2, 4> places{ImVec2(at.x - gap - button.x, side_y),
                                       ImVec2(at.x + picture.x + gap, side_y),
                                       ImVec2(middle_button, at.y + picture.y + gap),
                                       ImVec2(middle_button, start.y)};
    const std::span<const lm::EdgeSetting> edges = lm::new_map_edges();
    for (std::size_t k = 0; k < edges.size(); ++k) {
        edge_button(state, edges[k], places[k], button);
    }
    ImGui::SetCursorScreenPos(at);
    ImGui::Image(pictures.get(picture_name), picture);
    mark(state.places, "page/picture");
    const float text_y = at.y + picture.y + 2.0f * gap + button.y;
    centred_text(std::format("highest {} m, {} % below sea level",
                             lm::grouped_text(std::round(page.shown->highest_m)),
                             std::lround(100.0 * page.shown->sea_share)),
                 middle_x, text_y);
    centred_text("Rivers have yet to cut into the land. Hard rock is not shown.", middle_x,
                 text_y + line);
    ImGui::EndGroup();
    mark(state.places, "page/preview");
}

void header(ControlsState& state) {
    constexpr const char* defaults = "default values";
    NewMapPage& page = state.new_map;
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * title_size);
    ImGui::TextUnformatted("New map");
    ImGui::PopFont();
    at_right_end(small_button_width(defaults) + ImGui::GetStyle().ItemSpacing.x +
                 small_button_width("x"));
    if (ImGui::Button(defaults)) {
        page.config = lm::with_new_map(page.config, state.defaults);
        page.fields.clear();  // with what was refused
    }
    mark(state.places, "page/defaults");
    explain("run", "default values");
    ImGui::SameLine();
    if (ImGui::Button("x")) {
        page.open = false;
    }
    mark(state.places, "page/close");
    explain("run", "back", "Esc");
    ImGui::EndGroup();
    mark(state.places, "page/header");
    ImGui::Separator();
}

// Why no map can be made from the page's settings, or nothing.
std::string problem_of(ControlsState& state) {
    NewMapPage& page = state.new_map;
    for (const auto& [name, field] : page.fields) {
        if (!field.problem.empty()) {
            const std::size_t dot = name.find('.');
            return name_on_screen(name.substr(0, dot), name.substr(dot + 1)) + ": " +
                   field.problem;
        }
    }
    if (std::ranges::none_of(lm::new_map_edges(), [&page](const lm::EdgeSetting& edge) {
            return page.config.boundary.*edge.edge == lm::EdgeKind::outlet;
        })) {
        return "At least one edge has to let water leave.";
    }
    lm::Config wanted = lm::with_new_map(state.settings, page.config);
    if (page.asked != wanted) {
        page.answer = lm::config_problem(wanted);
        page.asked = std::move(wanted);
    }
    return page.answer.value_or(page.preview_problem);
}

// What stands in the foot, and works out whether a map can be made.
ColouredText foot_text(ControlsState& state) {
    NewMapPage& page = state.new_map;
    const std::string problem = problem_of(state);
    page.can_create = problem.empty() && !state.run.status.busy;
    if (!problem.empty()) {
        return {problem, error_colour};
    }
    if (state.run.status.busy) {
        return {"a map is being made or loaded...",
                ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)};
    }
    if (world_would_be_lost(state)) {
        return {"Create replaces your unsaved world. It is " +
                    lm::grouped_text(state.map.world.time_s / lm::seconds_per_year) +
                    " yr old.",
                changed_colour};
    }
    return {"", {}};
}

// At the window's lower edge.
void foot(ControlsState& state) {
    NewMapPage& page = state.new_map;
    const ColouredText text = foot_text(state);
    page.foot = text.text;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float buttons = small_button_width("Back") + style.ItemSpacing.x +
                          small_button_width("Create");
    const float text_width =
        ImGui::GetContentRegionAvail().x - buttons - 2.0f * style.ItemSpacing.x;
    const float text_height = ImGui::CalcTextSize(text.text.c_str(), nullptr, false, text_width).y;
    const float height = std::max(ImGui::GetFrameHeight(), text_height);
    const float top = ImGui::GetWindowHeight() - style.WindowPadding.y - height;
    ImGui::SetCursorPosY(top - style.ItemSpacing.y);
    ImGui::Separator();
    ImGui::SetCursorPosY(top);
    ImGui::BeginGroup();
    const float left = ImGui::GetCursorPosX();
    ImGui::SetCursorPosY(top + 0.5f * (height - text_height));
    ImGui::PushStyleColor(ImGuiCol_Text, text.colour);
    wrapped_text(text.text, left + text_width);
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - style.WindowPadding.x - buttons, top));
    if (ImGui::Button("Back")) {
        page.open = false;
    }
    mark(state.places, "page/back");
    explain("run", "back", "Esc");
    ImGui::SameLine();
    ImGui::BeginDisabled(!page.can_create);
    ImGui::PushStyleColor(ImGuiCol_Button, play_colour);
    const bool create = ImGui::Button("Create");
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    mark(state.places, "page/create");
    explain("run", "create");
    ImGui::EndGroup();
    mark(state.places, "page/foot");
    if (create) {
        state.settings = lm::with_new_map(state.settings, page.config);
        page.open = false;
        generate_action(state);
    }
}

}  // namespace

void open_new_map(ControlsState& state) {
    pause_run(state);
    state.open_panel = Panel::none;
    state.new_map = {};
    state.new_map.open = true;
    state.new_map.config = state.settings;
}

bool world_would_be_lost(const ControlsState& state) {
    // A step can be done before its picture is here.
    return !world_saved(state) &&
           (state.map.world.time_s > 0.0 || state.run.status.steps > 0);
}

void new_map_page(ControlsState& state, Pictures& pictures) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(window->WorkPos);
    ImGui::SetNextWindowSize(window->WorkSize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, page_colour);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("page", nullptr, fixed_window & ~ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    header(state);
    const ImVec2 start = ImGui::GetCursorPos();
    // The foot's height is known once it is drawn, and what it says once the settings are.
    const std::optional<Box> last_foot = last_box(state.places, "page/foot");
    const float bottom = (last_foot ? last_foot->min.y - window->WorkPos.y
                                    : window->WorkSize.y - 2.0f * ImGui::GetFrameHeight()) -
                         2.0f * ImGui::GetStyle().ItemSpacing.y;
    const float height = std::max(bottom - start.y, ImGui::GetFontSize());
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec2 settings_size(width, height);
    ImVec2 settings_at = start;
    ImVec2 preview_size(width, height);
    ImVec2 preview_at = start;
    if (narrow_window()) {
        preview_size.y = std::min(height, narrow_preview * window->WorkSize.y);
        settings_at.y += preview_size.y + place_gap();
        settings_size.y = std::max(height - preview_size.y - place_gap(), ImGui::GetFontSize());
    } else {
        settings_size.x = font_sizes(settings_width);
        preview_at.x += settings_size.x + place_gap();
        preview_size.x -= settings_size.x + place_gap();
    }
    ImGui::SetCursorPos(settings_at);
    settings(state, settings_size);
    update_preview(state.new_map, pictures);
    ImGui::SetCursorPos(preview_at);
    preview(state, pictures, preview_size);
    foot(state);
    end_place(state.places, "page");
}
