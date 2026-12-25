#include "help.hpp"

#include <string>
#include <string_view>

#include "controls.hpp"
#include "io/settings_help.hpp"
#include "panels.hpp"

namespace {

// In font sizes.
constexpr float tooltip_width = 24.0f;

void text(std::string_view shown) {
    ImGui::TextUnformatted(shown.data(), shown.data() + shown.size());
}

std::string heading(std::string_view section) {
    if (section == "view") {
        return "View controls";
    }
    if (section == "run") {
        return "Run controls";
    }
    return "[" + std::string(section) + "]";
}

// Its name on screen, or for a config key without one its key with its table.
std::string title(const lm::SettingHelp& entry) {
    if (!entry.name.empty()) {
        return std::string(entry.name);
    }
    if (std::holds_alternative<std::monostate>(entry.allowed)) {
        return std::string(entry.key);
    }
    return heading(entry.section) + " " + std::string(entry.key);
}

// The title, the config key if the title is a name, unit, allowed values and text of one
// entry, wrapped at the current text wrap position. For a number on screen with the unit and the
// values that it has there, else as in a config file.
void show_entry(const lm::SettingHelp& entry, const lm::NumberSetting* on_screen) {
    text(title(entry));
    if (!entry.name.empty() && !std::holds_alternative<std::monostate>(entry.allowed)) {
        ImGui::TextDisabled("%s", (heading(entry.section) + " " + std::string(entry.key)).c_str());
    }
    std::string unit(entry.unit);
    std::string allowed = lm::describe(entry.allowed);
    if (on_screen != nullptr) {
        unit = on_screen->unit;
        allowed = lm::allowed_values(*on_screen);
    }
    std::string details;
    if (!unit.empty()) {
        details = "unit: " + unit;
    }
    if (!allowed.empty()) {
        details += (details.empty() ? "" : "; ") + ("allowed: " + allowed);
    }
    if (!details.empty()) {
        ImGui::TextDisabled("%s", details.c_str());
    }
    text(entry.text);
}

bool matches(const ImGuiTextFilter& filter, const lm::SettingHelp& entry) {
    if (!filter.IsActive()) {
        return true;  // spares building the text each frame
    }
    const std::string searched = title(entry) + " " + heading(entry.section) + " " +
                                 std::string(entry.key) + " " + std::string(entry.unit) + " " +
                                 lm::describe(entry.allowed) + " " + std::string(entry.text);
    return filter.PassFilter(searched.c_str());
}

void entry_list(const ImGuiTextFilter& filter) {
    std::string_view section;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        if (!matches(filter, entry)) {
            continue;
        }
        if (entry.section != section) {
            section = entry.section;
            ImGui::SeparatorText(heading(section).c_str());
        }
        show_entry(entry, nullptr);
        ImGui::Spacing();
    }
    if (section.empty()) {
        ImGui::TextDisabled("nothing matches");
    }
}

void explain_entry(std::string_view section, std::string_view key, const char* shortcut,
                   const lm::NumberSetting* on_screen) {
    // The tooltip flags of ImGui include disabled items.
    if (!ImGui::BeginItemTooltip()) {
        return;
    }
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * tooltip_width);
    if (const lm::SettingHelp* entry = lm::find_setting_help(section, key)) {
        show_entry(*entry, on_screen);
    } else {
        ImGui::TextColored(error_colour, "(no help entry for %s %s)",
                           std::string(section).c_str(), std::string(key).c_str());
    }
    if (shortcut != nullptr) {
        ImGui::TextDisabled("Key: %s", shortcut);
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

}  // namespace

std::string name_on_screen(std::string_view section, std::string_view key) {
    const lm::SettingHelp* help = lm::find_setting_help(section, key);
    return std::string(help != nullptr ? help->name : key);
}

void explain(std::string_view section, std::string_view key, const char* shortcut) {
    explain_entry(section, key, shortcut, nullptr);
}

void explain(const lm::NumberSetting& setting) {
    explain_entry(setting.section, setting.key, nullptr, &setting);
}

void help_panel(ControlsState& state) {
    state.help.filter.Draw("search");
    if (ImGui::BeginChild("entries")) {
        ImGui::PushTextWrapPos(0.0f);  // at the window's edge
        entry_list(state.help.filter);
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
}
