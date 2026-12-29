// Loading, compiling and linking GLSL. Needs a current context with the GL
// functions loaded (render/gl_context.hpp).
#pragma once

#include <array>
#include <filesystem>

namespace lm {

// A linked vertex + fragment shader program. Must be destroyed while its GL
// context is still current.
class ShaderProgram {
public:
    // Reads and builds the two files. A line `#include "<name>"` in one stands for the
    // text of that file beside it, which has none of its own. Throws std::runtime_error
    // naming the file, with the driver's log for a compile or link error.
    ShaderProgram(const std::filesystem::path& vertex_path,
                  const std::filesystem::path& fragment_path);
    ~ShaderProgram();
    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;

    unsigned id() const { return id_; }  // the GL program name

private:
    unsigned id_ = 0;
};

// Sets a program's uniform float or vec3. A program keeps its uniforms.
void set_uniform(unsigned program, const char* name, double value);
void set_uniform(unsigned program, const char* name, const std::array<double, 3>& value);

// The constants of shaders/haze.glsl.
void set_haze(unsigned program);

}  // namespace lm
