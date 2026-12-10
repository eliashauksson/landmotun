// Completion of a file path as it is typed, for the app's path field.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace lm {

// The paths that typed may be the start of: in the folder that typed names up to
// its last '/' (the working directory if it has none), the sub-folders, each with
// a '/' at its end, and then the files ending in extension, both sorted, whose
// names start with what follows the '/'. Names starting with '.' are listed only
// if that does too. Each is typed's folder with the name, ready to take typed's
// place. Nothing if the folder cannot be read.
std::vector<std::string> path_matches(std::string_view typed, std::string_view extension);

// What Tab makes of typed: the longest start that all of matches (those of
// typed) share, ending on a whole UTF-8 character; typed if there are none.
std::string common_completion(std::string_view typed, const std::vector<std::string>& matches);

}  // namespace lm
