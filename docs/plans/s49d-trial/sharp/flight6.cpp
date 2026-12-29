// S49d, on the finished code: how much of the ground is drawn coarser than wanted in loops, rolls and tight
// turns, from flight5.cpp of the trial. No window. Usage: flight6 WORLD|N way(0-6) reserve(0|1) start(0|1)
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
struct Result { double made = 0, share = 0, worst = 0, look = 0, roll = 0, low = 1e9, load = 0; int most = 0, coarser = 0; std::size_t needed = 0, ahead = 0; double ms = 0; };
struct Way { const char* name; double above, motor; lm::HeldKeys (*keys)(double); };
lm::HeldKeys random_keys(double t);
const Way ways[] = {
    {"level", 100, .75, [](double) { return lm::HeldKeys{}; }},
    {"loop", 300, 1, [](double) { return lm::HeldKeys{.up = true}; }},
    {"loop near the ground", 60, 1, [](double) { return lm::HeldKeys{.up = true}; }},
    {"rolls", 300, 1, [](double t) { return lm::HeldKeys{.right = true, .up = std::fmod(t, 4.8) < 1.0}; }},
    {"steep turn, pulling", 150, 1, [](double t) { return lm::HeldKeys{.right = t < 1.0, .up = t > 1.0}; }},
    {"half roll and down through", 700, .3, [](double t) { return lm::HeldKeys{.right = t < 2.4, .up = t > 2.4}; }},
    {"other keys every 0.7 s", 500, 1, [](double t) { return random_keys(t); }}};
lm::HeldKeys random_keys(double t) {  // other keys every 0.7 s, the same in every run
    unsigned h = unsigned(t / 0.7) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return {.left = (h & 7) == 1, .right = (h & 7) == 2 || (h & 7) == 3, .down = (h >> 3 & 3) == 1 && (h >> 5 & 1), .up = (h >> 3 & 3) >= 2};
}
bool reserve = true;
Result fly(const lm::MapData& map, const lm::DetailSource& source, const lm::MapExtent& extent, lm::HeightRange range, const Way& w, double u, double v, double heading) {
    const lm::WorldPoint start{extent.origin_x + u * extent.nx * extent.dx, extent.origin_y + v * extent.ny * extent.dx};
    lm::Flight plane = lm::start_flight({start.x, start.y, lm::drawn_level_at(source, 0, start) + w.above}, heading * lm::radians_per_degree);
    plane.motor = w.motor;
    lm::TileCache cache(lm::detail_cache_tiles, 48);
    const double sea = 0.0;
    Result r; lm::vec3 fwd, up; lm::HeldKeys held{}; 
    const auto draw = [&] {
        lm::FreeCamera camera = lm::chase_camera(plane, heights);
        camera.eye.z += lm::eye_lift(camera, heights * lm::drawn_level_at(source, 0, {camera.eye.x, camera.eye.y}));
        const lm::EyeView eye(camera);
        const auto turned = [](lm::vec3 a, lm::vec3 b) { return 30 * std::acos(std::clamp(lm::dot(a, b), -1.0, 1.0)) / lm::radians_per_degree; };
        if (lm::length(fwd) > 0) { r.look = std::max(r.look, turned(fwd, eye.basis.forward)); r.roll = std::max(r.roll, turned(up, eye.basis.up)); }
        fwd = eye.basis.forward; up = eye.basis.up;
        lm::FreeCamera c = lm::camera_ahead(plane, held, heights);
        c.eye.z += lm::eye_lift(c, heights * lm::drawn_level_at(source, 0, {c.eye.x, c.eye.y}));
        const lm::DetailView ahead = lm::detail_view(lm::EyeView(c), picture, heights, extent, range, sea);
        const lm::DetailStats d = cache.frame(&source, lm::detail_view(eye, picture, heights, extent, range, sea), reserve ? &ahead : nullptr).stats;
        r.ahead = std::max(r.ahead, d.ahead_needed);
        return d;
    };
    for (int k = 0; k < 600; ++k) if (draw().settled() && k > 20) break;
    for (int f = 0; f < frames; ++f) {
        held = w.keys(f / 30.0);
        lm::fly(plane, held, 1 / 30.0, [](lm::WorldPoint) { return std::optional<double>{}; });
        r.low = std::min(r.low, plane.at.z - lm::drawn_level_at(source, 0, {plane.at.x, plane.at.y})); r.load = std::max(r.load, lm::load_g(plane));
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
    const int w = std::stoi(argv[2]);
    reserve = std::stoi(argv[3]) != 0;
    const int k = std::stoi(argv[4]);
    const Result r = fly(map, source, extent, range, ways[w], k ? .62 : .42, k ? .45 : .40, k ? 300 : 35);
    std::printf("%s;%s;%d;made %.1f;share %.2f;worst %.1f;levels %d;frames %d;needed %zu;ahead %zu;load %.2f;low %.0f\n", ways[w].name, reserve ? "reserve" : "none", k, r.made, r.share, r.worst, r.most, r.coarser, r.needed, r.ahead, r.load, r.low);
}
