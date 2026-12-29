#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "io/screenshot.hpp"

namespace {

std::tm some_time() {
    std::tm time{};
    time.tm_year = 126;  // 2026
    time.tm_mon = 0;     // January: single digits must be padded
    time.tm_mday = 5;
    time.tm_hour = 7;
    time.tm_min = 3;
    time.tm_sec = 9;
    return time;
}

}  // namespace

TEST_CASE("flip_rows reverses the rows and keeps each row's bytes in order") {
    // 2 pixels wide, 3 channels, 3 rows: each byte is 10 * row + position.
    const std::vector<std::uint8_t> bottom_first{0,  1,  2,  3,  4,  5,   //
                                                 10, 11, 12, 13, 14, 15,  //
                                                 20, 21, 22, 23, 24, 25};
    const std::vector<std::uint8_t> top_first{20, 21, 22, 23, 24, 25,  //
                                              10, 11, 12, 13, 14, 15,  //
                                              0,  1,  2,  3,  4,  5};
    CHECK(lm::flip_rows(bottom_first, 2, 3, 3) == top_first);
    CHECK(lm::flip_rows(top_first, 2, 3, 3) == bottom_first);

    const std::vector<std::uint8_t> one_row{1, 2, 3};
    CHECK(lm::flip_rows(one_row, 1, 1, 3) == one_row);
}

TEST_CASE("flip_rows rejects sizes that do not match the buffer") {
    const std::vector<std::uint8_t> pixels(12);
    CHECK_THROWS_AS(lm::flip_rows(pixels, 2, 2, 4), std::invalid_argument);
    CHECK_THROWS_AS(lm::flip_rows(pixels, 0, 2, 3), std::invalid_argument);
    CHECK_THROWS_AS(lm::flip_rows(pixels, 2, -2, -3), std::invalid_argument);
}

TEST_CASE("shrunk gives each pixel the mean of those it stands for") {
    // 4 x 2 pixels to 2 x 1. By hand: red (0 + 10 + 20 + 31) / 4 = 15.25 and 255 all over; green
    // (1 + 1 + 1 + 0) / 4 = 0.75 and 0; blue 7 and (0 + 0 + 0 + 2) / 4 = 0.5, rounded up.
    const std::vector<std::uint8_t> pixels{0,  1, 7, 10, 1, 7, 255, 0, 0, 255, 0, 0,  //
                                           20, 1, 7, 31, 0, 7, 255, 0, 0, 255, 0, 2};
    CHECK(lm::shrunk(pixels, 4, 2, 2) == std::vector<std::uint8_t>{15, 1, 7, 255, 0, 1});
    CHECK(lm::shrunk(pixels, 4, 2, 1) == pixels);
    // Two rows: the upper one stays above.
    CHECK(lm::shrunk(std::vector<std::uint8_t>{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  //
                                               9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9},
                     2, 4, 2) == std::vector<std::uint8_t>{1, 1, 1, 9, 9, 9});
    CHECK_THROWS_AS(lm::shrunk(pixels, 4, 2, 3), std::invalid_argument);
    CHECK_THROWS_AS(lm::shrunk(pixels, 4, 2, 0), std::invalid_argument);
    CHECK_THROWS_AS(lm::shrunk(pixels, 2, 2, 2), std::invalid_argument);
}

TEST_CASE("a screenshot's name gives the time, the view, the exaggeration and the look") {
    const std::tm time = some_time();
    CHECK(lm::screenshot_file_name(time, false, 1.0, false) == "landmotun-20260105-070309.png");
    // The 2D map has no exaggeration.
    CHECK(lm::screenshot_file_name(time, false, 5.0, true) == "landmotun-20260105-070309.png");
    CHECK(lm::screenshot_file_name(time, true, 1.0, false) == "landmotun-20260105-070309-3d.png");
    CHECK(lm::screenshot_file_name(time, true, 5.0, false) == "landmotun-20260105-070309-3d-ve5.0.png");
    CHECK(lm::screenshot_file_name(time, true, 1.1, false) ==
          "landmotun-20260105-070309-3d-ve1.1.png");
    CHECK(lm::screenshot_file_name(time, true, 1.0, true) ==
          "landmotun-20260105-070309-3d-scenic.png");
    CHECK(lm::screenshot_file_name(time, true, 2.0, true) ==
          "landmotun-20260105-070309-3d-ve2.0-scenic.png");
}

TEST_CASE("unused_path does not offer an existing file") {
    const std::filesystem::path folder =
        std::filesystem::path(LM_TEST_TMP_DIR) / "screenshot_unused_path";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    CHECK(lm::unused_path(folder, "shot.png") == folder / "shot.png");
    std::ofstream(folder / "shot.png") << "x";
    CHECK(lm::unused_path(folder, "shot.png") == folder / "shot-2.png");
    std::ofstream(folder / "shot-2.png") << "x";
    CHECK(lm::unused_path(folder, "shot.png") == folder / "shot-3.png");

    // A stem with a point in it stays whole, for a folder too.
    CHECK(lm::unused_path(folder, "seed-1-1.25Myr", {""}) == folder / "seed-1-1.25Myr");
    std::filesystem::create_directories(folder / "seed-1-1.25Myr");
    CHECK(lm::unused_path(folder, "seed-1-1.25Myr", {""}) == folder / "seed-1-1.25Myr-2");
    CHECK(lm::unused_path(folder, "seed-1-1.25Myr", {".lmsnap"}) ==
          folder / "seed-1-1.25Myr.lmsnap");

    // Files that share a name: free only if all of them are.
    std::ofstream(folder / "trip.png") << "x";
    std::ofstream(folder / "trip-2.lmsnap") << "x";
    CHECK(lm::unused_path(folder, "trip", {".lmsnap", ".png"}) == folder / "trip-3.lmsnap");
}
