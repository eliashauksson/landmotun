#include "io/path_complete.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace lm {

namespace fs = std::filesystem;

std::vector<std::string> path_matches(std::string_view typed, std::string_view extension) {
    const std::size_t split = typed.rfind('/') + 1;  // 0 without one
    const std::string folder(typed.substr(0, split));
    const std::string_view start = typed.substr(split);

    std::vector<std::string> folders;
    std::vector<std::string> files;
    std::error_code error;
    for (fs::directory_iterator it(folder.empty() ? "." : folder, error), end;
         !error && it != end; it.increment(error)) {
        const std::string name = it->path().filename().string();
        if (!name.starts_with(start) || (name.starts_with('.') && !start.starts_with('.'))) {
            continue;
        }
        std::error_code unreadable;  // such an entry is taken as a file
        if (it->is_directory(unreadable)) {
            folders.push_back(folder + name + '/');
        } else if (name.ends_with(extension)) {
            files.push_back(folder + name);
        }
    }
    std::sort(folders.begin(), folders.end());
    std::sort(files.begin(), files.end());
    folders.insert(folders.end(), files.begin(), files.end());
    return folders;
}

std::string common_completion(std::string_view typed, const std::vector<std::string>& matches) {
    if (matches.empty()) {
        return std::string(typed);
    }
    const std::string& first = matches.front();
    std::size_t length = first.size();
    for (const std::string& match : matches) {
        const auto differ = std::mismatch(first.begin(), first.end(), match.begin(), match.end());
        length = std::min(length, static_cast<std::size_t>(differ.first - first.begin()));
    }
    // Back over continuation bytes, so that no character is cut in two.
    while (length > 0 && length < first.size() &&
           (static_cast<unsigned char>(first[length]) & 0xC0u) == 0x80u) {
        --length;
    }
    return first.substr(0, length);
}

}  // namespace lm
