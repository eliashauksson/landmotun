#include "help.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <span>
#include <tuple>
#include <utility>
#include <variant>

#include <imgui_stdlib.h>

#include "controls.hpp"
#include "panels.hpp"
#include "places.hpp"
#include "session/new_map_settings.hpp"
#include "session/process_settings.hpp"

namespace {

constexpr float keys_width = 15.0f;  // font sizes
constexpr const char* keys_title = "Keys and mouse";
// In the order of lm::HelpTopic.
constexpr std::array topic_titles{"Running", "Looking", "Processes", "A new map", "Worlds"};
static_assert(static_cast<std::size_t>(lm::HelpTopic::worlds) + 1 == topic_titles.size());
static_assert(std::tuple_size_v<decltype(HelpState::open)> == topic_titles.size() + 1);

void text(std::string_view shown) {
    ImGui::TextUnformatted(shown.data(), shown.data() + shown.size());
}

void soft_text(const std::string& shown) {
    ImGui::TextDisabled("%s", shown.c_str());
}

bool is_config_key(const lm::SettingHelp& entry) {
    return !std::holds_alternative<std::monostate>(entry.allowed);
}

// Its number on screen, or nullptr if it is none.
const lm::NumberSetting* number_of(const lm::SettingHelp& entry) {
    for (const std::span<const lm::NumberSetting> settings :
         {lm::process_settings(), lm::new_map_main_numbers(), lm::new_map_more_numbers()}) {
        const auto found = std::ranges::find_if(settings, [&entry](const auto& setting) {
            return setting.section == entry.section && setting.key == entry.key;
        });
        if (found != settings.end()) {
            return &*found;
        }
    }
    return nullptr;
}

// The name, and beside it softly the unit and the allowed values: for a number on screen those
// that it has there, else as in a config file.
void name_line(const lm::SettingHelp& entry, const lm::NumberSetting* on_screen) {
    text(lm::shown_name(entry));
    const std::string unit(on_screen != nullptr ? on_screen->unit : entry.unit);
    const std::string allowed =
        on_screen != nullptr ? lm::allowed_values(*on_screen) : lm::describe(entry.allowed);
    if (!unit.empty() || !allowed.empty()) {
        ImGui::SameLine();
        soft_text(unit + (unit.empty() || allowed.empty() ? "" : ", ") + allowed);
    }
}

// ---- the panel -------------------------------------------------------------

struct Found {
    const lm::SettingHelp* entry;
    const lm::NumberSetting* number;

    std::string_view group() const { return number != nullptr ? number->group : ""; }
};

// Whether text has searched in it, small and capital letters being the same.
bool has(std::string_view text, std::string_view searched) {
    const auto small = [](char c) { return std::tolower(static_cast<unsigned char>(c)); };
    return searched.empty() ||
           !std::ranges::search(text, searched, {}, small, small).empty();
}

bool matches(const Found& found, const char* topic, std::string_view searched) {
    const lm::SettingHelp& entry = *found.entry;
    return has(lm::shown_name(entry), searched) || has(entry.text, searched) ||
           has(entry.more, searched) || has(topic, searched) || has(found.group(), searched) ||
           (is_config_key(entry) && has(lm::config_key(entry.section, entry.key), searched));
}

// A topic's line. Returns whether the topic is open.
bool topic_line(ControlsState& state, const char* title, bool& open) {
    const bool searching = !state.help.searched.empty();
    ImGui::SetNextItemOpen(searching || open);
    // Not the blue that says that something is on.
    ImGui::PushStyleColor(ImGuiCol_Header, ImGui::GetStyleColorVec4(ImGuiCol_Button));
    const bool now = ImGui::CollapsingHeader(title);
    ImGui::PopStyleColor();
    mark(state.places, (std::string("help/") + title).c_str());
    if (!searching) {
        open = now;
    }
    return searching || now;
}

// Returns whether there is anything to show, open or not.
bool keys_topic(ControlsState& state) {
    HelpState& help = state.help;
    std::vector<const lm::KeyHelp*> found;
    for (const lm::KeyHelp& key : lm::key_help()) {
        if (has(key.keys, help.searched) || has(key.does, help.searched) ||
            has(keys_title, help.searched)) {
            found.push_back(&key);
        }
    }
    if (found.empty()) {
        return false;
    }
    if (topic_line(state, keys_title, help.open.front()) && begin_rows("keys", keys_width)) {
        for (const lm::KeyHelp* key : found) {
            value_row(std::string(key->keys).c_str(), std::string(key->does));
        }
        end_rows();
    }
    return true;
}

void show_entry(HelpState& help, const Found& found) {
    const lm::SettingHelp& entry = *found.entry;
    name_line(entry, found.number);
    text(entry.text);
    if (!entry.more.empty()) {
        text(entry.more);
    }
    if (is_config_key(entry)) {
        soft_text(lm::config_key(entry.section, entry.key));
    }
    ImGui::Spacing();
    help.shown.push_back(&entry);
}

// Group by group: a new map's numbers come back to a group.
void show_groups(HelpState& help, const std::vector<Found>& found,
                 const std::vector<std::string_view>& groups) {
    for (const std::string_view group : groups) {
        bool first = true;
        for (const Found& one : found) {
            if (one.group() != group) {
                continue;
            }
            if (!std::exchange(first, false)) {
                ImGui::Separator();
            } else if (!group.empty()) {
                ImGui::TextColored(group_colour, "%s", std::string(group).c_str());
            }
            show_entry(help, one);
        }
    }
}

// As keys_topic.
bool settings_topic(ControlsState& state, std::size_t topic) {
    HelpState& help = state.help;
    const char* title = topic_titles.at(topic);
    std::vector<Found> found;
    // First the entries without one, then in the order of the groups' first entries, whether
    // those are found or not.
    std::vector<std::string_view> groups{""};
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        if (static_cast<std::size_t>(entry.topic) != topic) {
            continue;
        }
        const Found one{&entry, number_of(entry)};
        if (std::ranges::find(groups, one.group()) == groups.end()) {
            groups.push_back(one.group());
        }
        if (matches(one, title, help.searched)) {
            found.push_back(one);
        }
    }
    if (found.empty()) {
        return false;
    }
    if (topic_line(state, title, help.open.at(topic + 1))) {
        show_groups(help, found, groups);
    }
    return true;
}

// ---- at the mouse ----------------------------------------------------------

void explain_entry(std::string_view section, std::string_view key,
                   const lm::NumberSetting* on_screen) {
    // The tooltip flags of ImGui include disabled items.
    if (!ImGui::BeginItemTooltip()) {
        return;
    }
    ImGui::PushTextWrapPos(font_sizes(tooltip_width));
    if (const lm::SettingHelp* entry = lm::find_setting_help(section, key)) {
        name_line(*entry, on_screen);
        if (is_config_key(*entry)) {
            soft_text(lm::config_key(section, key));
        }
        text(entry->text);
        if (!entry->shortcut.empty()) {
            soft_text("Key: " + std::string(entry->shortcut));
        }
    } else {
        ImGui::TextColored(error_colour, "(no help entry for %s %s)",
                           std::string(section).c_str(), std::string(key).c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

}  // namespace

std::string name_on_screen(std::string_view section, std::string_view key) {
    const lm::SettingHelp* help = lm::find_setting_help(section, key);
    return std::string(help != nullptr ? lm::shown_name(*help) : key);
}

void explain(std::string_view section, std::string_view key) {
    explain_entry(section, key, nullptr);
}

void explain(const lm::NumberSetting& setting) {
    explain_entry(setting.section, setting.key, &setting);
}

void mark_explained(Places& places, const char* place, std::string_view section,
                    std::string_view key) {
    mark(places, place);
    explain(section, key);
}

void help_panel(ControlsState& state) {
    HelpState& help = state.help;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (ImGui::InputTextWithHint("##search", "search keys and settings", &help.searched)) {
        ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));  // of the entries
    }
    mark(state.places, "help/search");
    help.shown.clear();
    if (ImGui::BeginChild("entries")) {
        ImGui::PushTextWrapPos(0.0f);  // at the window's edge
        bool any = keys_topic(state);
        for (std::size_t topic = 0; topic < topic_titles.size(); ++topic) {
            any = settings_topic(state, topic) || any;
        }
        if (!any) {
            soft_text("Nothing found for \"" + help.searched + "\".");
            mark(state.places, "help/nothing");
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
}
