#pragma once

// THE MODEL FILE, models/<name>.model: a 3D model (core/model.hpp) as text, written by
// models/make.py and never by hand. One item a line, numbers separated by single spaces:
//
//   landmotun model 1
//   made from <16 hex digits>                 FNV-1a 64 of the scripts (core/hash.hpp)
//   then for each part:
//   part <name> <corners> <triangles> still
//   part <name> <corners> <triangles> turns <x y z of a point> <x y z of the way>
//   <x y z> <x y z of the normal> <r g b>     a line for each corner, colours 0 to 1
//   <a b c>                                   a line for each triangle: its corners, from 0
//   and at the end:
//   end

#include <filesystem>
#include <istream>

#include "core/model.hpp"

namespace lm {

// Throws std::runtime_error with the line's number for anything that is not as above: also for a
// number that is not finite, a normal or a way that is not 1 long within 0.001, a colour outside
// 0 to 1, a triangle with a corner that is not there, no part or an empty one, and for text
// after the end.
Model read_model(std::istream& in);

// The same of a file, with its name in the message.
Model read_model(const std::filesystem::path& path);

}  // namespace lm
