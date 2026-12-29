// Throwaway (S49d): S49c's flight2.cpp with the middle model of the trial app: how much of the ground is drawn
// coarser than wanted in loops, rolls and the tightest turns. No window. Usage: flight3 WORLD|N threads
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
#include "core/flight.hpp"
#include "detail/tile_cache.hpp"
#include "io/config.hpp"
#include "session/map_data.hpp"
namespace {
constexpr lm::ViewportPx picture{1920, 1200};
constexpr double heights = 2.0;
constexpr int frames = 420;  // 14 s at 30 a second
struct Result { double made = 0, share = 0, worst = 0, look = 0, roll = 0, low = 1e9, load = 0; int most = 0, coarser = 0; std::size_t needed = 0; };
struct Way { const char* name; double above, motor; lm::HeldKeys (*keys)(double); };
const Way ways[] = {
    {"level", 100, .75, [](double) { return lm::HeldKeys{}; }},
    {"loop", 300, 1, [](double) { return lm::HeldKeys{.up = true}; }},
    {"loop near the ground", 60, 1, [](double) { return lm::HeldKeys{.up = true}; }},
    {"rolls", 300, 1, [](double t) { return lm::HeldKeys{.right = true, .up = std::fmod(t, 4.8) < 1.0}; }},
    {"steep turn, pulling", 150, 1, [](double t) { return lm::HeldKeys{.right = t < 1.0, .up = t > 1.0}; }},
    {"half roll and down through", 700, .3, [](double t) { return lm::HeldKeys{.right = t < 2.4, .up = t > 2.4}; }}};
Result fly(const lm::MapData& map, const lm::DetailSource& source, const lm::MapExtent& extent, lm::HeightRange range, const Way& w, double u, double v, double heading) {
    const lm::WorldPoint start{extent.origin_x + u * extent.nx * extent.dx, extent.origin_y + v * extent.ny * extent.dx};
    lm::Flight plane = lm::start_flight({start.x, start.y, lm::drawn_level_at(source, 0, start) + w.above}, heading * lm::radians_per_degree);
    plane.motor = w.motor;
    lm::TileCache cache(lm::detail_cache_tiles, 48);
    const double sea = 0.0;
    Result r; lm::vec3 fwd, up;
    const auto draw = [&] {
        lm::FreeCamera camera = lm::chase_camera(plane, heights);
        camera.eye.z += lm::eye_lift(camera, heights * lm::drawn_level_at(source, 0, {camera.eye.x, camera.eye.y}));
        const lm::EyeView eye(camera);
        const auto turned = [](lm::vec3 a, lm::vec3 b) { return 30 * std::acos(std::clamp(lm::dot(a, b), -1.0, 1.0)) / lm::radians_per_degree; };
        if (lm::length(fwd) > 0) { r.look = std::max(r.look, turned(fwd, eye.basis.forward)); r.roll = std::max(r.roll, turned(up, eye.basis.up)); }
        fwd = eye.basis.forward; up = eye.basis.up;
        return cache.frame(&source, lm::detail_view(eye, picture, heights, extent, range, sea)).stats;
    };
    for (int k = 0; k < 600; ++k) if (draw().settled() && k > 20) break;
    for (int f = 0; f < frames; ++f) {
        lm::fly(plane, w.keys(f / 30.0), 1 / 30.0, [](lm::WorldPoint) { return std::optional<double>{}; });
        r.low = std::min(r.low, plane.at.z - lm::drawn_level_at(source, 0, {plane.at.x, plane.at.y})); r.load = std::max(r.load, plane.load);
        const lm::DetailStats d = draw(); const double share = d.wanted ? 100.0 * double(d.coarser_patches) / double(d.wanted) : 0.0;
        r.made += double(d.made) / frames; r.share += share / frames; r.worst = std::max(r.worst, share); r.most = std::max(r.most, int(d.coarsest_by)); r.coarser += d.coarser_patches > 0; r.needed = std::max(r.needed, d.needed);
    }
    return r;
}
}  // namespace
int main(int argc, char** argv) {
    const std::string what = argv[1]; lm::Config config = lm::load_config("configs/default.toml"); lm::MapData map;
    if (what.find('.') != std::string::npos) map = lm::load_map(what, config).map; else { config.map.nx = config.map.ny = std::stoi(what); map = lm::generate_map(config); }
    const lm::MapExtent extent = lm::map_extent(map.elevation); const lm::HeightRange range = lm::height_range(map.elevation); const lm::DetailSource source = lm::detail_of(map);
    std::printf("way;horizon;tiles_a_frame;coarser_pct;worst_pct;levels_most;coarser_frames_of_420;picture_deg_s;its_up_deg_s;lowest_m;load;needed\n");
    for (bool tilt : {true, false}) { lm::trial_tilts = tilt; std::vector<Result> results(12); std::atomic<std::size_t> next = 0; std::vector<std::thread> pool;
        for (int t = 0; t < std::stoi(argv[2]); ++t) pool.emplace_back([&] { for (std::size_t k; (k = next++) < 12;) results[k] = fly(map, source, extent, range, ways[k / 2], k % 2 ? .62 : .42, k % 2 ? .45 : .40, k % 2 ? 300 : 35); });
        for (auto& t : pool) t.join();
        for (int k = 0; k < 12; ++k) { const Result& r = results[k]; std::printf("%s;%s;%.1f;%.2f;%.1f;%d;%d;%.0f;%.0f;%.0f;%.1f;%zu\n", ways[k / 2].name, tilt ? "tilts" : "level", r.made, r.share, r.worst, r.most, r.coarser, r.look, r.roll, r.low, r.load, r.needed); } }
}
