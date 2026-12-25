// Pictures that Dear ImGui draws (ImGui::Image), kept as GL textures by name. It must be made
// after the GL context and destroyed before it.
#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

class Pictures {
public:
    Pictures() = default;
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    // rgb: three bytes a pixel, the upper row first, as ImGui::Image draws it. Replaces the
    // picture of this name; its ImTextureID changes.
    void set(std::string_view name, int width, int height, std::span<const std::uint8_t> rgb);
    ImTextureID get(std::string_view name) const;  // ImTextureID_Invalid if there is none
    // Drops all of them. What this frame draws still uses them, so they are freed by new_frame.
    void clear();
    void new_frame();

private:
    std::map<std::string, unsigned int, std::less<>> textures_;
    std::vector<unsigned int> cleared_;
};
