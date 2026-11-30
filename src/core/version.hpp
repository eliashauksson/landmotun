#pragma once

#include <string>

namespace lm {

// Program version, e.g. "0.1.0".
std::string version();

// Output of `git describe --always --dirty` at build time, or "unknown".
std::string git_describe();

// Human-readable line, e.g. "landmotun 0.1.0 (git 3989c7f1a2b3-dirty)".
std::string version_string();

}  // namespace lm
