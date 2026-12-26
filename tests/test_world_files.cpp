#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/parallel.hpp"
#include "core/view3d.hpp"
#include "io/config.hpp"
#include "io/preview.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "same_world.hpp"
#include "session/sim_thread.hpp"
#include "session/world_files.hpp"
#include "sim/evolution.hpp"
#include "sim/hillshade.hpp"

namespace {

namespace fs = std::filesystem;

using Catch::Matchers::ContainsSubstring;
using Pixel = std::array<int, 3>;

// An empty folder of this name.
fs::path new_folder(const std::string& name) {
    const fs::path folder = fs::path(LM_TEST_TMP_DIR) / name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

std::string file_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

lm::Snapshot small_snapshot(int nx, int ny) {
    lm::Snapshot snapshot;
    snapshot.nx = nx;
    snapshot.ny = ny;
    snapshot.dx_m = 100.0;
    snapshot.time_s = 1.0;
    snapshot.rng_state = {1, 2, 3, 4};
    return snapshot;
}

// Of cells of 1 km, dry ground of another height in every cell, each draining itself.
struct MadeMap {
    lm::MapData map;
    std::shared_ptr<lm::GroundWater> water = std::make_shared<lm::GroundWater>();

    MadeMap(int nx, int ny) {
        map.elevation = lm::Field2D<double>(nx, ny, 1000.0);
        water->fill.lake_depth = lm::Field2D<double>(nx, ny, 1000.0);
        water->fill.sea = lm::Field2D<std::uint8_t>(nx, ny, 1000.0);
        water->drainage.area_m2 = lm::Field2D<double>(nx, ny, 1000.0);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                map.elevation(i, j) = 100.0 + 37.0 * i + 83.0 * j + 11.0 * ((i * j) % 3);
                water->drainage.area_m2(i, j) = 1e6;
            }
        }
        map.water = water;
    }
    void sea(int i, int j) {
        map.elevation(i, j) = -20.0 - i - 10.0 * j;
        water->fill.sea(i, j) = 1;
    }
};

Pixel pixel_of(const std::array<double, 3>& colour, double light) {
    Pixel pixel{};
    for (std::size_t c = 0; c < pixel.size(); ++c) {
        pixel[c] = static_cast<int>(std::lround(255.0 * colour[c] * light));
    }
    return pixel;
}

const Pixel water_pixel = pixel_of(lm::terrain_water_colour, 1.0);
const Pixel river_pixel = pixel_of({0.16, 0.36, 0.75}, 1.0);

// column from the west, row from the north.
Pixel pixel(const lm::WorldPicture& picture, int column, int row) {
    const auto at = static_cast<std::size_t>(3 * (row * picture.width + column));
    return {picture.rgb.at(at), picture.rgb.at(at + 1), picture.rgb.at(at + 2)};
}

}  // namespace

TEST_CASE("the worlds of a folder are listed newest first", "[session][world_files]") {
    const fs::path folder = new_folder("world_files_list");
    const auto now = fs::file_time_type::clock::now();
    const auto written = [&](const char* name, int hours_ago) {
        fs::last_write_time(folder / name, now - std::chrono::hours(hours_ago));
    };
    for (const char* name : {"a.lmsnap", "b.lmsnap", "c.lmsnap"}) {
        lm::write_snapshot(folder / name, small_snapshot(name[0] - 'a' + 2, 3));
    }
    std::ofstream(folder / "text.lmsnap")
        << "this is no world, but longer than the 56 bytes of a head";
    std::ofstream(folder / "b.png") << "x";
    fs::create_directories(folder / "x.lmsnap");
    written("a.lmsnap", 4);
    written("b.lmsnap", 12);
    written("c.lmsnap", 0);
    written("text.lmsnap", 8);

    const std::vector<lm::WorldFile> worlds = lm::list_worlds(folder);
    REQUIRE(worlds.size() == 4);
    CHECK(worlds[0].name == "c");
    CHECK(worlds[1].name == "a");
    CHECK(worlds[2].name == "text");
    CHECK(worlds[3].name == "b");
    CHECK(worlds[0].path == folder / "c.lmsnap");
    CHECK(worlds[0].bytes == fs::file_size(folder / "c.lmsnap"));
    REQUIRE(worlds[0].head);
    CHECK(worlds[0].head->nx == 4);
    CHECK(worlds[0].problem.empty());
    CHECK(worlds[1].head);
    CHECK_FALSE(worlds[2].head);
    CHECK_FALSE(worlds[2].problem.empty());
    CHECK(worlds[3].head);
    for (const lm::WorldFile& world : worlds) {
        CHECK(world.has_picture == (world.name == "b"));
    }

    CHECK(lm::list_worlds(folder / "missing").empty());
}

TEST_CASE("a grid that the app does not load cannot be read", "[session][world_files]") {
    const fs::path folder = new_folder("world_files_grid");
    lm::write_snapshot(folder / "thin.lmsnap", small_snapshot(1, 3));
    CHECK_FALSE(lm::world_file(folder / "thin.lmsnap").head);
    lm::write_snapshot(folder / "least.lmsnap", small_snapshot(2, 2));
    CHECK(lm::world_file(folder / "least.lmsnap").head);
}

TEST_CASE("a world's name comes from its file", "[session][world_files]") {
    CHECK(lm::world_name("out/seed-1-1.25Myr.lmsnap") == "seed-1-1.25Myr");
    CHECK(lm::world_name("out/seed-1-1.25Myr") == "seed-1-1.25Myr");
    CHECK(lm::world_picture_path("out/seed-1-1.25Myr.lmsnap") == "out/seed-1-1.25Myr.png");
}

TEST_CASE("a name is suggested from the seed and the age", "[session][world_files]") {
    CHECK(lm::suggested_name(1, 0.0) == "seed-1-0yr");
    CHECK(lm::suggested_name(1, 500.0) == "seed-1-500yr");
    CHECK(lm::suggested_name(1, 400'000.0) == "seed-1-400kyr");
    CHECK(lm::suggested_name(1, 399'999.9999) == "seed-1-400kyr");
    CHECK(lm::suggested_name(1, 400'500.0) == "seed-1-400.5kyr");
    CHECK(lm::suggested_name(1, 999'960.0) == "seed-1-1Myr");
    CHECK(lm::suggested_name(1, 1.25e6) == "seed-1-1.25Myr");
    CHECK(lm::suggested_name(1, 1'236'000.0) == "seed-1-1.24Myr");
    CHECK(lm::suggested_name(1, 2e6) == "seed-1-2Myr");
    CHECK(lm::suggested_name(0, 400'000.0) == "world-400kyr");
}

TEST_CASE("the app takes 2 to 16384 cells a side", "[session][world_files]") {
    CHECK_FALSE(lm::grid_problem(2, 16384));
    CHECK_FALSE(lm::grid_problem(16384, 2));
    for (const auto& [nx, ny] : {std::pair{1, 2}, std::pair{2, 1}, std::pair{16385, 2},
                                 std::pair{2, 16385}}) {
        INFO(nx << " x " << ny);
        CHECK(lm::grid_problem(nx, ny));
    }
}

TEST_CASE("a name that no file can have is refused", "[session][world_files]") {
    for (const std::string& name :
         {std::string("a"), std::string("seed 1"), std::string(100, 'n')}) {
        INFO(name);
        CHECK_FALSE(lm::name_problem(name));
    }
    for (const std::string& name : {std::string(), std::string(".x"), std::string("a/b"),
                                    std::string(101, 'n'), std::string("a\nb")}) {
        INFO(name);
        const std::optional<std::string> problem = lm::name_problem(name);
        REQUIRE(problem);
        CHECK_FALSE(problem->empty());
    }
}

TEST_CASE("a world's picture shows its water, rivers and land", "[session][world_files]") {
    MadeMap made(6, 4);
    // The block in the north-west has three sea cells of four, the one beside it two, one of
    // which has all of the map's water.
    made.sea(0, 2);
    made.sea(0, 3);
    made.sea(1, 3);
    made.sea(3, 2);
    made.sea(3, 3);
    made.water->drainage.area_m2(3, 3) = 5e9;
    made.water->drainage.area_m2(5, 3) = 500e6;
    made.water->drainage.area_m2(0, 1) = 399e6;
    const lm::WorldPicture picture = lm::world_picture(made.map, 3);
    REQUIRE(picture.width == 3);
    REQUIRE(picture.height == 2);
    REQUIRE(picture.rgb.size() == 3 * 6);
    CHECK(pixel(picture, 0, 0) == water_pixel);
    CHECK(pixel(picture, 2, 0) == river_pixel);

    const lm::Field2D<double>& z = made.map.elevation;
    lm::Field2D<double> corners(3, 2, 2000.0 / 4.0);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 3; ++x) {
            corners(x, y) = z(2 * x, 2 * y);
        }
    }
    const lm::Field2D<double> shade = lm::hillshade(corners);
    const double highest = *std::ranges::max_element(z.values());
    for (const auto& [x, y] :
         {std::pair{1, 1}, std::pair{0, 0}, std::pair{1, 0}, std::pair{2, 0}}) {
        INFO("block " << x << ", " << y);
        const double light = std::min(1.0, 0.42 + 0.82 * shade(x, y));
        CHECK(pixel(picture, x, 1 - y) ==
              pixel_of(lm::ramp_colour(corners(x, y) / highest), light));
    }
}

TEST_CASE("a world's picture has every cell of a small map, and cuts the last blocks",
          "[session][world_files]") {
    MadeMap small(6, 4);
    small.water->fill.lake_depth(2, 1) = 5.0;
    small.water->fill.lake_depth(3, 1) = 0.5 * lm::min_drawn_depth_m;
    const lm::WorldPicture every = lm::world_picture(small.map, 6);
    CHECK(every.width == 6);
    CHECK(every.height == 4);
    REQUIRE(every.rgb.size() == 3 * 24);
    CHECK(pixel(every, 2, 2) == water_pixel);
    CHECK(pixel(every, 3, 2) != water_pixel);

    MadeMap odd(5, 3);
    odd.sea(4, 2);  // alone in its block
    odd.sea(4, 0);  // one of two
    const lm::WorldPicture cut = lm::world_picture(odd.map, 3);
    CHECK(cut.width == 3);
    CHECK(cut.height == 2);
    REQUIRE(cut.rgb.size() == 3 * 6);
    CHECK(pixel(cut, 2, 0) == water_pixel);
    CHECK(pixel(cut, 2, 1) != water_pixel);
}

TEST_CASE("threads do not change a world's picture", "[session][world_files]") {
    const lm::MapData map =
        lm::generate_map(lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml"));
    lm::set_thread_count(1);
    const lm::WorldPicture alone = lm::world_picture(map, 32);
    lm::set_thread_count(8);
    const lm::WorldPicture shared = lm::world_picture(map, 32);
    lm::set_thread_count(0);
    CHECK((alone.rgb == shared.rgb));
}

TEST_CASE("worlds whose sea moves open and are made", "[session][world_files]") {
    const lm::Config still = lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml");
    lm::Config moving = still;
    moving.sea.fall_m = 120.0;
    REQUIRE(moving.sea.fall_yr == 16'000.0);
    const std::string moving_text = lm::format_config(moving, "");
    const fs::path folder = new_folder("world_files_sea");

    // Half of the fall.
    lm::World world = lm::generate_world(moving);
    const lm::RunSettings settings = lm::run_settings(moving);
    lm::CommandQueue commands;
    lm::run(world, commands, settings.boundary, settings.processes, settings.dt_s,
            lm::whole_steps(8'000.0, moving.time.dt_yr));
    const fs::path moves = folder / "moves.lmsnap";
    lm::write_snapshot(moves, lm::to_snapshot(world, moving_text));
    const lm::LoadedMap loaded = lm::load_map(moves, still);
    CHECK_THAT(loaded.map.water->fill.sea_level_m, Catch::Matchers::WithinAbs(-60.0, 1e-9));
    CHECK(loaded.settings == moving);
    const lm::MapData made = lm::generate_map(loaded.settings);
    CHECK(made.world.sea == moving.sea);
    CHECK(made.water->fill.sea_level_m == 0.0);

    // A world with a fixed sea whose config moves it keeps its own sea.
    const fs::path fixed = folder / "fixed.lmsnap";
    lm::write_snapshot(fixed, lm::to_snapshot(lm::generate_world(still), moving_text));
    const lm::LoadedMap opened = lm::load_map(fixed, still);
    CHECK((opened.map.config_text == moving_text));
    CHECK_FALSE(opened.map.world.sea.moves());
    CHECK(opened.map.water->fill.sea_level_m == 0.0);
    CHECK(opened.settings == moving);
}

TEST_CASE("a world's picture has its colours from the lowest level of its sea",
          "[session][world_files]") {
    MadeMap high(12, 8);
    high.sea(0, 0);
    high.sea(1, 0);
    MadeMap low = high;
    low.water = std::make_shared<lm::GroundWater>(*high.water);
    low.water->fill.sea_level_m = -60.0;
    low.map.water = low.water;
    low.map.world.sea = {60.0, 16'000.0, 8'000.0, 4'000.0};
    for (double& z : low.map.elevation.values()) {
        z -= 60.0;
    }
    // The same place keeps its colour while the sea moves.
    MadeMap falling = low;
    falling.water = std::make_shared<lm::GroundWater>(*low.water);
    falling.water->fill.sea_level_m = -30.0;
    falling.map.water = falling.water;
    CHECK((lm::world_picture(falling.map, 12).rgb == lm::world_picture(low.map, 12).rgb));

    const std::vector<unsigned char> want = lm::world_picture(high.map, 12).rgb;
    const std::vector<unsigned char> got = lm::world_picture(low.map, 12).rgb;
    REQUIRE(want.size() == 3 * 96);
    REQUIRE(got.size() == want.size());
    int most = 0;
    for (std::size_t k = 0; k < want.size(); ++k) {
        most = std::max(most, std::abs(int{want[k]} - int{got[k]}));
    }
    CHECK(most <= 1);
}

TEST_CASE("a saved world is the snapshot of its map", "[session][world_files]") {
    lm::Config config = lm::load_config(LM_SOURCE_DIR "/configs/check-64.toml");
    lm::MapData map = lm::generate_map(config);
    const std::string generated = map.config_text;
    config.erosion.k *= 2.0;
    const lm::RunSettings settings = lm::run_settings(config);
    lm::CommandQueue commands;
    lm::run(map.world, commands, settings.boundary, settings.processes, settings.dt_s, 2);
    map.elevation = map.world.elevation();
    map.config_text = settings.config_text;
    REQUIRE(map.config_text != generated);
    lm::hydrology_map(map, settings.boundary);

    const fs::path folder = new_folder("world_files_write") / "worlds";  // not there yet
    const fs::path first = lm::write_world(map, folder, "seed-1-1.25Myr");
    CHECK(first == folder / "seed-1-1.25Myr.lmsnap");
    lm::Snapshot snapshot = lm::to_snapshot(map.world, map.config_text);
    lm::add_drainage_fields(snapshot, map.water->drainage);
    lm::add_lake_depth_field(snapshot, map.water->fill);
    lm::write_snapshot(folder / "expected", snapshot);
    const std::string bytes = file_bytes(first);
    CHECK((bytes == file_bytes(folder / "expected")));

    const lm::LoadedMap loaded = lm::load_map(first, config);
    check_same(loaded.map.world, map.world);
    CHECK((loaded.map.config_text == map.config_text));
    // West is closed in that file.
    CHECK(loaded.message.starts_with("opened " + first.string() +
                                     "\nedges where water leaves: east, south, north\n"));

    // Settings that parse_config refuses are named as on screen.
    const std::string k = "\nk = " + lm::toml_float(config.erosion.k) + "\n";
    REQUIRE(snapshot.config_text.find(k) != std::string::npos);
    snapshot.config_text.replace(snapshot.config_text.find(k), k.size(), "\nk = -1.0\n");
    lm::write_snapshot(folder / "refused", snapshot);
    const std::string message = lm::load_map(folder / "refused", config).message;
    CHECK_THAT(message, ContainsSubstring("\nThe settings saved with this world were not used ("));
    CHECK_THAT(message, ContainsSubstring(": cut rock must be"));

    CHECK(lm::write_world(map, folder, "seed-1-1.25Myr") == folder / "seed-1-1.25Myr-2.lmsnap");
    CHECK((file_bytes(first) == bytes));

    // The picture that stands under a name is somebody's too.
    std::ofstream(folder / "trip.png") << "x";
    CHECK(lm::write_world(map, folder, "trip") == folder / "trip-2.lmsnap");
}
