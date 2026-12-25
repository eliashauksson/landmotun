#include "help.hpp"

#include <algorithm>
#include <string>
#include <string_view>

#include "controls.hpp"
#include "io/settings_help.hpp"
#include "places.hpp"

namespace {

// In font sizes, like input_width.
constexpr float tooltip_width = 24.0f;
constexpr float window_width = 34.0f;
constexpr float window_height = 36.0f;
constexpr float min_window_height = 8.0f;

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

// A config key with its table, as in a config file; a control by its label.
std::string title(const lm::SettingHelp& entry) {
    if (std::holds_alternative<std::monostate>(entry.allowed)) {
        return std::string(entry.key);
    }
    return heading(entry.section) + " " + std::string(entry.key);
}

// The title, unit, allowed values and text of one entry, wrapped at the current
// text wrap position.
void show_entry(const lm::SettingHelp& entry) {
    text(title(entry));
    std::string details;
    if (!entry.unit.empty()) {
        details = "unit: " + std::string(entry.unit);
    }
    if (const std::string allowed = lm::describe(entry.allowed); !allowed.empty()) {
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
                                 std::string(entry.unit) + " " + lm::describe(entry.allowed) +
                                 " " + std::string(entry.text);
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
        show_entry(entry);
        ImGui::Spacing();
    }
    if (section.empty()) {
        ImGui::TextDisabled("nothing matches");
    }
}

}  // namespace

void explain(const char* section, const char* key, const char* shortcut) {
    // The tooltip flags of ImGui include disabled items.
    if (!ImGui::BeginItemTooltip()) {
        return;
    }
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * tooltip_width);
    if (const lm::SettingHelp* entry = lm::find_setting_help(section, key)) {
        show_entry(*entry);
    } else {
        ImGui::TextColored(error_colour, "(no help entry for %s %s)", section, key);
    }
    if (shortcut != nullptr) {
        ImGui::TextDisabled("Key: %s", shortcut);
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void help_marker(const char* section, const char* key) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    explain(section, key);
}

void help_window(HelpState& help) {
    if (!help.open) {
        return;
    }
    const float font = ImGui::GetFontSize();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    // At the right edge, clear of the settings panel on the left.
    const float top = place_gap();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 10.0f,
                                   viewport->WorkPos.y + top),
                            ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f));
    // No taller than what is left of a low application window. Kept above 0,
    // which ImGui would take as "fit the contents".
    const float height = std::clamp(viewport->WorkSize.y - top, font * min_window_height,
                                    font * window_height);
    ImGui::SetNextWindowSize(ImVec2(font * window_width, height), ImGuiCond_FirstUseEver);
    // Behind the groups of controls, the messages and the lists.
    if (ImGui::Begin("Settings help", &help.open, ImGuiWindowFlags_NoBringToFrontOnFocus)) {
        help.filter.Draw("search");
        if (ImGui::BeginChild("entries")) {
            ImGui::PushTextWrapPos(0.0f);  // at the window's edge
            entry_list(help.filter);
            ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();
    }
    ImGui::End();
}
