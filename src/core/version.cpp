#include "core/version.hpp"

#include "lm_git_version.h"

namespace lm {

std::string version() { return LM_VERSION; }

std::string git_describe() { return LM_GIT_DESCRIBE; }

std::string version_string() {
    return "landmotun " + version() + " (git " + git_describe() + ")";
}

}  // namespace lm
