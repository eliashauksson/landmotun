// Pictures that Dear ImGui draws (ImGui::Image), kept as GL textures by name. It must be made
// after the GL context and destroyed before it.
#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

#include <imgui.h>

class Pictures {
public:
    Pictures() = default;
    ~Pictures() { clear(); }
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    // rgb: three bytes a pixel, the upper row first, as ImGui::Image draws it. Replaces the
    // picture of this name; its ImTextureID changes.
    void set(std::string_view name, int width, int height, std::span<const std::uint8_t> rgb);
    ImTextureID get(std::string_view name) const;  // ImTextureID_Invalid if there is none
    void clear();

private:
    std::map<std::string, unsigned int, std::less<>> textures_;
};
