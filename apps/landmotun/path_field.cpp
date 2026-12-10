#include "path_field.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

#include <imgui_internal.h>  // BringWindowToDisplayFront
#include <imgui_stdlib.h>

#include "io/path_complete.hpp"

namespace {

namespace fs = std::filesystem;

constexpr std::size_t listed_entries = 10;

void find_matches(PathField& field, const std::string& typed) {
    if (field.listed != typed) {
        field.matches = lm::path_matches(typed, ".lmsnap");
        field.listed = typed;
    }
}

int edit_path(ImGuiInputTextCallbackData* data) {
    PathField& field = *static_cast<PathField*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        const std::string typed(data->Buf, static_cast<std::size_t>(data->BufTextLen));
        find_matches(field, typed);
        const std::string completed = lm::common_completion(typed, field.matches);
        if (completed != typed) {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, completed.c_str());
        }
    } else if (field.cursor_to_end) {
        // Focus given by code selects everything, which typing would replace.
        data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
        field.cursor_to_end = false;
    }
    return 0;
}

// The matches, at bottom, or over top where the window has no room under bottom. In a window of their own, so that the
// buttons below do not move away from the pointer as the list goes.
void match_list(std::string& path, PathField& field, float left, float top, float bottom,
                float width) {
    const std::size_t shown = std::min(field.matches.size(), listed_entries);
    // The entries, "and n more" and "Tab completes".
    const std::size_t lines = shown + (shown < field.matches.size() ? 2 : 1);
    const float height = static_cast<float>(lines) * ImGui::GetTextLineHeightWithSpacing() +
                         2.0f * ImGui::GetStyle().WindowPadding.y;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const bool over = bottom + height > viewport->WorkPos.y + viewport->WorkSize.y;
    ImGui::SetNextWindowPos(ImVec2(left, over ? top : bottom), ImGuiCond_Always,
                            ImVec2(0.0f, over ? 1.0f : 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing;
    std::optional<std::string> clicked;
    if (ImGui::Begin("##path matches", nullptr, flags)) {
        // Without focus it could stay behind the panel.
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        field.list_hovered =
            ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        const std::size_t folder = path.rfind('/') + 1;  // 0 without one
        for (std::size_t k = 0; k < shown; ++k) {
            ImGui::PushID(static_cast<int>(k));
            if (ImGui::Selectable("##match")) {
                clicked = field.matches[k];
            }
            const ImVec2 low = ImGui::GetItemRectMin();
            const ImVec2 high = ImGui::GetItemRectMax();
            field.entry_centres.emplace_back(0.5f * (low.x + high.x), 0.5f * (low.y + high.y));
            // Not the label: "##" in a file's name would hide the rest of it.
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::TextUnformatted(field.matches[k].c_str() + folder);
            ImGui::PopID();
        }
        if (shown < field.matches.size()) {
            ImGui::TextDisabled("and %zu more", field.matches.size() - shown);
        }
        ImGui::TextDisabled("Tab completes");
    }
    ImGui::End();
    if (clicked) {
        path = *clicked;
        field.refocus = path.ends_with('/');
        field.list_hovered = false;
    }
}

}  // namespace

void replace_path(std::string& path, std::string next, PathField& field) {
    path = std::move(next);
    ++field.widget;  // a new widget, which holds nothing
    field.list_hovered = false;
}

void path_field(const char* label, std::string& path, PathField& field) {
    if (field.refocus) {
        ImGui::SetKeyboardFocusHere();
        field.refocus = false;
        field.cursor_to_end = true;
    }
    ImGui::PushID(field.widget);
    ImGui::InputText(label, &path,
                     ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackAlways,
                     edit_path, &field);
    ImGui::PopID();
    const ImVec2 low = ImGui::GetItemRectMin();
    const float width = ImGui::CalcItemWidth();
    const float bottom = ImGui::GetItemRectMax().y;
    field.centre = ImVec2(low.x + 0.5f * width, 0.5f * (low.y + bottom));

    if (ImGui::IsItemActivated()) {
        field.listed.reset();  // the folder may have changed since
    }
    // Open while typing and while the pointer is on it, to be clicked; Escape and
    // Enter close it even then.
    const bool dismissed = ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                                                          ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                                                          ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    // Not for a field scrolled out of the panel: the list would float on the map.
    const bool open = !dismissed && ImGui::IsItemVisible() &&
                      (ImGui::IsItemActive() || field.list_hovered || field.cursor_to_end);
    field.list_hovered = false;  // match_list says again
    field.entry_centres.clear();
    if (!open) {
        return;
    }
    find_matches(field, path);
    // Nothing to offer if the text is already the only match.
    if (!field.matches.empty() && (field.matches.size() > 1 || field.matches.front() != path)) {
        match_list(path, field, low.x, low.y, bottom + ImGui::GetFrameHeightWithSpacing(), width);
    }
}

void SDLCALL file_dialog_done(void* userdata, const char* const* filelist, int /*filter*/) {
    const std::unique_ptr<std::shared_ptr<PickedFile>> share(
        static_cast<std::shared_ptr<PickedFile>*>(userdata));
    PickedFile& picked = **share;
    const std::lock_guard<std::mutex> lock(picked.mutex);
    if (filelist == nullptr) {
        picked.error = SDL_GetError();
    } else if (filelist[0] != nullptr && filelist[0][0] != '\0') {
        // Cancel gives no file, or from SDL's zenity backend an empty one.
        picked.path = filelist[0];
    }
}

void open_snapshot_dialog(const std::shared_ptr<PickedFile>& picked, const std::string& current) {
    // Absolute, and with a '/' at its end so that it is not taken for a file.
    std::error_code error;
    fs::path folder = fs::absolute(fs::path(current), error);
    if (!error && !fs::is_directory(folder, error)) {
        folder = folder.parent_path();
    }
    const std::string start =
        fs::is_directory(folder, error) ? (folder / "").string() : std::string();
    // SDL reads the filters until the callback.
    static const SDL_DialogFileFilter filters[] = {{"Landmotun snapshot", "lmsnap"}};
    SDL_ShowOpenFileDialog(file_dialog_done, new std::shared_ptr<PickedFile>(picked),
                           SDL_GL_GetCurrentWindow(), filters, 1,
                           start.empty() ? nullptr : start.c_str(), false);
}
