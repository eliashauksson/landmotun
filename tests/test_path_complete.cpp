#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "io/path_complete.hpp"

namespace {

namespace fs = std::filesystem;

using Paths = std::vector<std::string>;

// An empty folder of its own for one test.
struct Folder {
    explicit Folder(const char* name)
        : path(fs::path(LM_TEST_TMP_DIR) / (std::string("path_complete_") + name)) {
        fs::remove_all(path);
        fs::create_directories(path);
    }

    void file(const char* name) const { std::ofstream(path / name) << 'x'; }
    std::string at(const char* name = "") const { return path.string() + '/' + name; }

    fs::path path;
};

}  // namespace

TEST_CASE("path completion lists folders first, then files with the extension") {
    const Folder folder("lists");
    folder.file("world.lmsnap");
    folder.file("warm.lmsnap");
    folder.file("world.toml");
    fs::create_directory(folder.path / "wide");
    fs::create_directory(folder.path / "other");

    CHECK(lm::path_matches(folder.at("w"), ".lmsnap") ==
          Paths{folder.at("wide/"), folder.at("warm.lmsnap"), folder.at("world.lmsnap")});
    CHECK(lm::path_matches(folder.at(), ".lmsnap").size() == 4);
    CHECK(lm::path_matches(folder.at("x"), ".lmsnap").empty());
}

TEST_CASE("path completion lists hidden names only when asked") {
    const Folder folder("hidden");
    folder.file(".old.lmsnap");
    folder.file("new.lmsnap");

    CHECK(lm::path_matches(folder.at(), ".lmsnap") == Paths{folder.at("new.lmsnap")});
    CHECK(lm::path_matches(folder.at("."), ".lmsnap") == Paths{folder.at(".old.lmsnap")});
}

TEST_CASE("path completion of a folder that cannot be read is empty") {
    const Folder folder("missing");
    CHECK(lm::path_matches(folder.at("none/w"), ".lmsnap").empty());
}

TEST_CASE("Tab takes a path as far as its matches agree") {
    CHECK(lm::common_completion("o", {"out/"}) == "out/");
    CHECK(lm::common_completion("a/t", {"a/t100.lmsnap", "a/t10.lmsnap"}) == "a/t10");
    CHECK(lm::common_completion("a/x", {}) == "a/x");
    // 'ó' and 'ö' share their first byte, which alone is no character.
    CHECK(lm::common_completion("m", {"m\xc3\xb3.lmsnap", "m\xc3\xb6.lmsnap"}) == "m");
}
