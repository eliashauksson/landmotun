#include "pictures.hpp"

#include <cstddef>
#include <stdexcept>

#include <glad/gl.h>

Pictures::~Pictures() {
    clear();
    new_frame();
}

void Pictures::set(std::string_view name, int width, int height,
                   std::span<const std::uint8_t> rgb) {
    if (width <= 0 || height <= 0 ||
        rgb.size() != 3 * static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        throw std::invalid_argument("Pictures: the pixels do not fit the size");
    }
    unsigned int& texture = textures_.try_emplace(std::string(name), 0u).first->second;
    glDeleteTextures(1, &texture);  // zero is ignored
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    glTextureStorage2D(texture, 1, GL_RGB8, width, height);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTextureSubImage2D(texture, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
}

ImTextureID Pictures::get(std::string_view name) const {
    const auto found = textures_.find(name);
    return found == textures_.end() ? ImTextureID_Invalid
                                    : static_cast<ImTextureID>(found->second);
}

void Pictures::clear() {
    for (const auto& [name, texture] : textures_) {
        cleared_.push_back(texture);
    }
    textures_.clear();
}

void Pictures::new_frame() {
    glDeleteTextures(static_cast<GLsizei>(cleared_.size()), cleared_.data());
    cleared_.clear();
}
