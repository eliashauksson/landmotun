#include "render/shader.hpp"

#include <glad/gl.h>

#include <cstddef>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "core/view3d.hpp"

namespace lm {
namespace {

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    if (!file || !(text << file.rdbuf())) {  // also fails for an empty file
        throw std::runtime_error("cannot read shader " + path.string());
    }
    return text.str();
}

// The shader's text with its #include lines replaced. The driver's messages go on counting the
// lines of the file itself.
std::string read_source(const std::filesystem::path& path) {
    std::istringstream lines(read_text(path));
    std::string source;
    int number = 1;
    for (std::string line; std::getline(lines, line); ++number) {
        constexpr std::string_view start = "#include \"";
        const std::size_t end = line.rfind('"');
        if (line.starts_with(start) && end >= start.size()) {
            const std::string name = line.substr(start.size(), end - start.size());
            source += read_text(path.parent_path() / name) + "\n#line " +
                      std::to_string(number + 1) + "\n";
        } else {
            source += line + "\n";
        }
    }
    return source;
}

// A compiled shader object, deleted when it goes out of scope. A program keeps
// what it needs once linked.
class Stage {
public:
    Stage(GLenum type, const std::filesystem::path& path) {
        const std::string source = read_source(path);  // before there is anything to leak
        id_ = glCreateShader(type);
        const GLchar* text = source.c_str();
        glShaderSource(id_, 1, &text, nullptr);
        glCompileShader(id_);

        GLint ok = GL_FALSE;
        glGetShaderiv(id_, GL_COMPILE_STATUS, &ok);
        if (ok != GL_TRUE) {
            GLint length = 0;
            glGetShaderiv(id_, GL_INFO_LOG_LENGTH, &length);
            std::string log(static_cast<std::size_t>(length), '\0');
            glGetShaderInfoLog(id_, length, nullptr, log.data());
            glDeleteShader(id_);  // the destructor does not run after a throw
            throw std::runtime_error("shader " + path.string() + " does not compile:\n" +
                                     log.c_str());
        }
    }
    ~Stage() { glDeleteShader(id_); }
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

    GLuint id() const { return id_; }

private:
    GLuint id_ = 0;
};

}  // namespace

ShaderProgram::ShaderProgram(const std::filesystem::path& vertex_path,
                             const std::filesystem::path& fragment_path) {
    const Stage vertex(GL_VERTEX_SHADER, vertex_path);
    const Stage fragment(GL_FRAGMENT_SHADER, fragment_path);

    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex.id());
    glAttachShader(program, fragment.id());
    glLinkProgram(program);
    glDetachShader(program, vertex.id());
    glDetachShader(program, fragment.id());

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(length), '\0');
        glGetProgramInfoLog(program, length, nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error("shaders " + vertex_path.string() + " and " +
                                 fragment_path.string() + " do not link:\n" + log.c_str());
    }
    id_ = program;
}

ShaderProgram::~ShaderProgram() { glDeleteProgram(id_); }

void set_uniform(unsigned program, const char* name, double value) {
    glProgramUniform1f(program, glGetUniformLocation(program, name), static_cast<float>(value));
}

void set_uniform(unsigned program, const char* name, const std::array<double, 3>& value) {
    glProgramUniform3f(program, glGetUniformLocation(program, name),
                       static_cast<float>(value[0]), static_cast<float>(value[1]),
                       static_cast<float>(value[2]));
}

void set_haze(unsigned program) {
    set_uniform(program, "u_haze_distance", haze_distance_m);
    set_uniform(program, "u_haze_scale_height", haze_scale_height_m);
    set_uniform(program, "u_haze_colour", sky_horizon_colour);
}

}  // namespace lm
