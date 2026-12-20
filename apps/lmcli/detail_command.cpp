#include "detail_command.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "core/timer.hpp"
#include "detail/ground.hpp"
#include "detail/tile.hpp"
#include "io/config.hpp"
#include "io/heights.hpp"
#include "io/preview.hpp"
#include "run_command.hpp"
#include "sim/drainage.hpp"
#include "sim/hillshade.hpp"
#include "sim/world.hpp"

namespace lmcli {
namespace {

namespace fs = std::filesystem;

constexpr int max_picture_side = 4096;

// A world with what its detail is made from.
struct DetailWorld {
    lm::World world;
    lm::Field2D<double> ground;
    lm::GroundWater water;

    DetailWorld(const fs::path& config_path, const std::optional<fs::path>& from) {
        const lm::Config config = lm::load_config(config_path);
        world = start_world(from, config).world;
        ground = world.elevation();
        std::vector<lm::Timing> timings;
        water = lm::ground_water(ground, config.boundary, world.forcing.rain_m_per_yr, timings);
    }

    lm::DetailSource source() const { return lm::detail_source(world, ground, water); }
};

// The milliseconds that make_tiles takes per tile, over `passes` times the patches.
double milliseconds_per_tile(const lm::DetailSource& source,
                             std::span<const lm::PatchId> patches, int passes) {
    const auto start = std::chrono::steady_clock::now();
    for (int pass = 0; pass < passes; ++pass) {
        lm::make_tiles(source, patches);
    }
    return 1000.0 * lm::seconds_since(start) / (passes * static_cast<double>(patches.size()));
}

constexpr double far_off_m = 1.0;

// How far some cells are off, in metres.
struct Offsets {
    std::size_t cells = 0;
    std::size_t far = 0;  // by over far_off_m
    double sum_squares_m2 = 0.0;
    double least_m = std::numeric_limits<double>::infinity();
    double most_m = -std::numeric_limits<double>::infinity();

    void add(double by_m) {
        add({.cells = 1,
             .far = std::abs(by_m) > far_off_m ? std::size_t{1} : std::size_t{0},
             .sum_squares_m2 = by_m * by_m,
             .least_m = by_m,
             .most_m = by_m});
    }
    void add(const Offsets& other) {
        cells += other.cells;
        far += other.far;
        sum_squares_m2 += other.sum_squares_m2;
        least_m = std::min(least_m, other.least_m);
        most_m = std::max(most_m, other.most_m);
    }
    double rms_m() const { return std::sqrt(sum_squares_m2 / static_cast<double>(cells)); }
    double largest_m() const { return std::max(-least_m, most_m); }
};

// The cells of one kind, and how far holding the ground at shores (SHORES,
// detail/ground.hpp) moves the means of those it holds.
struct HeldCells {
    std::size_t cells = 0;
    Offsets held;
};

constexpr std::array<const char*, 3> held_kinds = {"shore cells", "wet cells beside land",
                                                   "other wet cells"};
constexpr double mound_m = 5.0;

// What the cells beside water look like.
struct ShoreFigures {
    std::array<HeldCells, held_kinds.size()> kinds;
    // Shore cells drawn more than mound_m above every dry cell of their 3 x 3, themselves
    // included, and the most that any shore cell is.
    std::size_t mounds = 0;
    double highest_rise_m = -std::numeric_limits<double>::infinity();
    Offsets beds;  // of wet cells beside land: the free ground's mean from their height

    void add(const ShoreFigures& other) {
        for (std::size_t kind = 0; kind < kinds.size(); ++kind) {
            kinds[kind].cells += other.kinds[kind].cells;
            kinds[kind].held.add(other.kinds[kind].held);
        }
        mounds += other.mounds;
        highest_rise_m = std::max(highest_rise_m, other.highest_rise_m);
        beds.add(other.beds);
    }
};

// The mean of height_m(u, v) over a cell, from the middles of the level's squares: the
// level's own points start on the cell's border, and would lean to its side.
template <typename Height>
double mean_over_cell_m(int per_cell, int i, int j, Height height_m) {
    double sum_m = 0.0;
    for (int b = 0; b < per_cell; ++b) {
        for (int a = 0; a < per_cell; ++a) {
            sum_m += height_m(i - 0.5 + (a + 0.5) / per_cell, j - 0.5 + (b + 0.5) / per_cell);
        }
    }
    return sum_m / (per_cell * per_cell);
}

// One cell, from the level's points within it.
void add_cell(const lm::DetailGround& surface, int per_cell, int i, int j,
              ShoreFigures& figures) {
    const double side = surface.side(i, j);
    if (side < 0.0) {
        return;
    }
    double highest_dry_m = -std::numeric_limits<double>::infinity();
    for (int dj = -1; dj <= 1; ++dj) {
        for (int di = -1; di <= 1; ++di) {
            if (surface.side(i + di, j + dj) < 1.0) {
                highest_dry_m =
                    std::max(highest_dry_m, surface.cells_mesh(i + di, j + dj).ground_m);
            }
        }
    }
    const bool beside_land = std::isfinite(highest_dry_m);
    bool held = false;
    double moved_m = 0.0;
    double highest_m = -std::numeric_limits<double>::infinity();
    for (int b = 0; b < per_cell; ++b) {
        for (int a = 0; a < per_cell; ++a) {
            const double u = i - 0.5 + static_cast<double>(a) / per_cell;
            const double v = j - 0.5 + static_cast<double>(b) / per_cell;
            const double ground_m = surface.at(u, v).ground_m;
            const double by = ground_m - surface.channel_ground(u, v);
            held = held || by != 0.0;
            moved_m += by;
            highest_m = std::max(highest_m, ground_m);
        }
    }
    HeldCells& kind = figures.kinds[side < 1.0 ? 0 : beside_land ? 1 : 2];
    ++kind.cells;
    if (held) {
        kind.held.add(moved_m / (per_cell * per_cell));
    }
    if (side < 1.0) {
        const double rise_m = highest_m - highest_dry_m;
        figures.mounds += rise_m > mound_m ? 1 : 0;
        figures.highest_rise_m = std::max(figures.highest_rise_m, rise_m);
    } else if (beside_land) {
        figures.beds.add(mean_over_cell_m(per_cell, i, j, [&](double u, double v) {
                             return surface.free_ground(u, v);
                         }) - surface.cells_mesh(i, j).ground_m);
    }
}

// Calls body(surface, row, j) for each row j of the cells from `first` to `last`, on the thread
// pool. surface is the level's, on the row and the cells around it.
template <typename Body>
void for_rows(const lm::DetailSource& source, int level, lm::CellIndex first,
              lm::CellIndex last, Body body) {
    const std::size_t rows = static_cast<std::size_t>(last.j - first.j + 1);
    lm::parallel_for(rows, 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t row = begin; row < end; ++row) {
            const int j = first.j + static_cast<int>(row);
            const lm::DetailGround surface(source, level, {first.i - 1.0, j - 1.0},
                                           {last.i + 1.0, j + 1.0});
            body(surface, row, j);
        }
    });
}

template <typename Figures>
Figures added_up(const std::vector<Figures>& rows) {
    Figures total;
    for (const Figures& row : rows) {
        total.add(row);
    }
    return total;
}

// The cells from `first` to `last`, both included.
ShoreFigures shore_figures(const lm::DetailSource& source, int level, lm::CellIndex first,
                           lm::CellIndex last) {
    std::vector<ShoreFigures> rows(static_cast<std::size_t>(last.j - first.j + 1));
    for_rows(source, level, first, last,
             [&](const lm::DetailGround& surface, std::size_t row, int j) {
                 for (int i = first.i; i <= last.i; ++i) {
                     add_cell(surface, 1 << -level, i, j, rows[row]);
                 }
             });
    return added_up(rows);
}

// The lines between the centres of neighbouring shore cells, and how much of them the drawn
// water comes up to. Where a shore is held on those lines it is straight and along the grid.
struct ShoreLines {
    int lines = 0;
    int points = 0;       // with the drawn water's edge within shore_line_reach
    int over_half = 0;    // lines where more than half the points have it
    int longest_run = 0;  // of such lines, end to end in one row or column
};

constexpr double shore_line_reach = 1.0 / 64.0;  // cells

// Of the level's vertices on the line from a cell's centre to the next one along x or y, those
// that the drawn water comes within shore_line_reach of, going straight across the line; -1 if
// the two are not both shore cells. Water is drawn where the depth, interpolated between the
// vertices, is above 0 (shaders/terrain.frag).
int points_beside_water(const lm::DetailGround& surface, int per_cell, lm::CellIndex cell,
                        lm::CellIndex along) {
    if (surface.side(cell.i, cell.j) != 0.0 ||
        surface.side(cell.i + along.i, cell.j + along.j) != 0.0) {
        return -1;
    }
    const double spacing = 1.0 / per_cell;
    int points = 0;
    for (int k = 0; k < per_cell; ++k) {
        const auto depth_m = [&](int across) {
            return surface.at(cell.i + spacing * (k * along.i + across * along.j),
                              cell.j + spacing * (k * along.j + across * along.i))
                .water_depth_m;
        };
        const double on_line_m = depth_m(0);
        const auto comes_near = [&](double beside_m) {
            return beside_m > 0.0 &&
                   spacing * -on_line_m / (beside_m - on_line_m) <= shore_line_reach;
        };
        points += on_line_m <= 0.0 && (comes_near(depth_m(-1)) || comes_near(depth_m(1))) ? 1 : 0;
    }
    return points;
}

// The lines inside the box of cells from `first` to `last`, both included.
ShoreLines shore_lines(const lm::DetailSource& source, int level, lm::CellIndex first,
                       lm::CellIndex last) {
    const int per_cell = 1 << -level;
    const std::size_t columns = static_cast<std::size_t>(last.i - first.i + 1);
    const std::size_t rows = static_cast<std::size_t>(last.j - first.j + 1);
    // Of the lines from each cell to the next along x and along y.
    std::vector<std::array<int, 2>> points(columns * rows, {-1, -1});
    for_rows(source, level, first, last,
             [&](const lm::DetailGround& surface, std::size_t row, int j) {
                 for (int i = first.i; i <= last.i; ++i) {
                     auto& [east, north] =
                         points[row * columns + static_cast<std::size_t>(i - first.i)];
                     if (i < last.i) {
                         east = points_beside_water(surface, per_cell, {i, j}, {1, 0});
                     }
                     if (j < last.j) {
                         north = points_beside_water(surface, per_cell, {i, j}, {0, 1});
                     }
                 }
             });
    ShoreLines total;
    const auto add = [&](int line, int& run) {
        const bool over_half = 2 * line > per_cell;
        run = over_half ? run + 1 : 0;
        total.lines += line >= 0 ? 1 : 0;
        total.points += std::max(line, 0);
        total.over_half += over_half ? 1 : 0;
        total.longest_run = std::max(total.longest_run, run);
    };
    std::vector<int> runs_north(columns, 0);
    for (std::size_t row = 0; row < rows; ++row) {
        int run_east = 0;
        for (std::size_t column = 0; column < columns; ++column) {
            const auto& [east, north] = points[row * columns + column];
            add(east, run_east);
            add(north, runs_north[column]);
        }
    }
    return total;
}

// The channels' ground at some distance beyond their edges, at the steps of the parts, on both
// sides. Points nearer to another part are left out.
struct BesideFigures {
    std::size_t points = 0;
    std::size_t low = 0;  // more than low_m below the part's bed there
    double lowest_m = std::numeric_limits<double>::infinity();  // above the bed
    double largest_change_m = 0.0;  // of the height above the bed, from step to step

    void add(const BesideFigures& other) {
        points += other.points;
        low += other.low;
        lowest_m = std::min(lowest_m, other.lowest_m);
        largest_change_m = std::max(largest_change_m, other.largest_change_m);
    }
};

constexpr std::array<double, 2> beside_cells = {0.1, 0.3};

// The channels of a box of cells (CHANNELS, detail/ground.hpp).
struct ChannelFigures {
    std::size_t parts = 0;  // of river lines, with both ends in the box
    // Of the steps_per_part steps along each, those that the ground rises downstream by more
    // than rise_m, and the most it rises.
    std::size_t rises = 0;
    double largest_rise_m = 0.0;
    std::array<BesideFigures, beside_cells.size()> beside;

    void add(const ChannelFigures& other) {
        parts += other.parts;
        rises += other.rises;
        largest_rise_m = std::max(largest_rise_m, other.largest_rise_m);
        for (std::size_t k = 0; k < beside.size(); ++k) {
            beside[k].add(other.beside[k]);
        }
    }
};

constexpr int steps_per_part = 8;
constexpr double rise_m = 1e-3;
constexpr double low_m = 0.5;

void add_part(const lm::DetailGround& surface, const lm::ChannelPart& part,
              ChannelFigures& figures) {
    ++figures.parts;
    double before_m = surface.at(part.start.x, part.start.y).ground_m;
    for (int k = 1; k <= steps_per_part; ++k) {
        const lm::vec2 at =
            part.start + (static_cast<double>(k) / steps_per_part) * (part.end - part.start);
        const double ground_m = surface.at(at.x, at.y).ground_m;
        figures.rises += ground_m - before_m > rise_m ? 1 : 0;
        figures.largest_rise_m = std::max(figures.largest_rise_m, ground_m - before_m);
        before_m = ground_m;
    }
}

// The ground beside one part. `inside` says which points count.
template <typename Inside>
void add_beside(const lm::DetailSource& source, int level, const lm::ChannelPart& part,
                Inside inside, ChannelFigures& figures) {
    const lm::vec2 along = part.end - part.start;
    const lm::vec2 normal = lm::normalize(lm::vec2{-along.y, along.x});
    const double wide = part.half_width + beside_cells.back();
    const lm::vec2 least{std::min(part.start.x, part.end.x) - wide,
                         std::min(part.start.y, part.end.y) - wide};
    const lm::vec2 most{std::max(part.start.x, part.end.x) + wide,
                        std::max(part.start.y, part.end.y) + wide};
    const lm::DetailGround surface(source, level, least, most);
    const std::vector<lm::ChannelPart> around =
        lm::channel_parts(source, {lm::nearest_cell(least.x), lm::nearest_cell(least.y)},
                          {lm::nearest_cell(most.x), lm::nearest_cell(most.y)});
    for (std::size_t n = 0; n < beside_cells.size(); ++n) {
        BesideFigures& beside = figures.beside[n];
        for (const double side : {-1.0, 1.0}) {
            std::optional<double> before_m;
            for (int k = 0; k <= steps_per_part; ++k) {
                const double t = static_cast<double>(k) / steps_per_part;
                const lm::vec2 at = part.start + t * along +
                                    (side * (part.half_width + beside_cells[n])) * normal;
                const bool nearer = std::ranges::any_of(around, [&](const lm::ChannelPart& other) {
                    return lm::beyond_edge(other, at) < beside_cells[n] - 1e-9;
                });
                if (nearer || !inside(at)) {
                    before_m.reset();
                    continue;
                }
                const double above_m = surface.channel_ground(at.x, at.y) -
                                       lm::mix(part.start_bed_m, part.end_bed_m, t);
                ++beside.points;
                beside.low += above_m < -low_m ? 1 : 0;
                beside.lowest_m = std::min(beside.lowest_m, above_m);
                if (before_m) {
                    beside.largest_change_m =
                        std::max(beside.largest_change_m, std::abs(above_m - *before_m));
                }
                before_m = above_m;
            }
        }
    }
}

// The cells from `first` to `last`, both included.
ChannelFigures channel_figures(const lm::DetailSource& source, int level, lm::CellIndex first,
                               lm::CellIndex last) {
    const std::vector<lm::ChannelPart> parts = lm::channel_parts(source, first, last);
    const auto inside = [&](lm::vec2 at) {
        return at.x >= first.i && at.x <= last.i && at.y >= first.j && at.y <= last.j;
    };
    std::vector<ChannelFigures> rows(static_cast<std::size_t>(last.j - first.j + 1));
    for_rows(source, level, first, last,
             [&](const lm::DetailGround& surface, std::size_t row, int j) {
                 ChannelFigures& figures = rows[row];
                 for (const lm::ChannelPart& part : parts) {
                     if (inside(part.start) && inside(part.end) &&
                         lm::nearest_cell(part.start.y) == j) {
                         add_part(surface, part, figures);
                         add_beside(source, level, part, inside, figures);
                     }
                 }
             });
    return added_up(rows);
}

// The dry cells that are not held, and how far the ground is off their heights.
struct DryFigures {
    Offsets means;
    Offsets centres;

    void add(const DryFigures& other) {
        means.add(other.means);
        centres.add(other.centres);
    }
};

// The cells from `first` to `last`, both included.
DryFigures dry_figures(const lm::DetailSource& source, int level, lm::CellIndex first,
                       lm::CellIndex last) {
    std::vector<DryFigures> rows(static_cast<std::size_t>(last.j - first.j + 1));
    for_rows(source, level, first, last,
             [&](const lm::DetailGround& surface, std::size_t row, int j) {
                 for (int i = first.i; i <= last.i; ++i) {
                     if (surface.side(i, j) == 1.0) {
                         continue;
                     }
                     bool held = false;
                     const double mean_m =
                         mean_over_cell_m(1 << -level, i, j, [&](double u, double v) {
                             const double ground_m = surface.at(u, v).ground_m;
                             held = held || ground_m != surface.channel_ground(u, v);
                             return ground_m;
                         });
                     if (!held) {
                         const double cell_m = surface.cells_mesh(i, j).ground_m;
                         rows[row].means.add(mean_m - cell_m);
                         rows[row].centres.add(surface.at(i, j).ground_m - cell_m);
                     }
                 }
             });
    return added_up(rows);
}

void print_dry_figures(const DryFigures& figures) {
    const auto print = [](const char* what, const Offsets& off) {
        std::cout << "dry cells not held: " << what << " is off their height by " << off.rms_m()
                  << " m rms, from " << off.least_m << " to " << off.most_m << " m, by over "
                  << far_off_m << " m in " << off.far << " of " << off.cells << '\n';
    };
    if (figures.means.cells > 0) {
        print("the mean of their ground", figures.means);
        print("the ground at their centre", figures.centres);
    }
}

void print_channel_figures(const ChannelFigures& figures) {
    std::cout << "channels: " << figures.parts << " parts of river lines, "
              << lm::river_line_parts << " to a cell's piece\n";
    if (figures.parts == 0) {
        return;
    }
    std::cout << "on their lines: the ground rises downstream by over " << rise_m << " m in "
              << figures.rises << " of " << figures.parts * steps_per_part << " steps, by "
              << figures.largest_rise_m << " m at most\n";
    for (std::size_t n = 0; n < beside_cells.size(); ++n) {
        const BesideFigures& beside = figures.beside[n];
        if (beside.points > 0) {
            std::cout << beside_cells[n] << " cells beside them: " << beside.low << " of "
                      << beside.points << " points over " << low_m
                      << " m below the river's bed, the lowest " << beside.lowest_m
                      << " m above it; the height above it changes by " << beside.largest_change_m
                      << " m at most from step to step\n";
        }
    }
}

void print_shore_figures(const ShoreFigures& figures) {
    for (std::size_t kind = 0; kind < figures.kinds.size(); ++kind) {
        const auto& [cells, held] = figures.kinds[kind];
        std::cout << held_kinds[kind] << ": " << held.cells << " of " << cells
                  << " held at the water level";
        if (held.cells > 0) {
            std::cout << ", their means off by " << held.rms_m() << " m rms, "
                      << held.largest_m() << " m at most";
        }
        std::cout << '\n';
    }
    if (figures.kinds[0].cells > 0) {
        std::cout << "shore cells: " << figures.mounds << " drawn more than " << mound_m
                  << " m above every dry cell around them, the highest by "
                  << figures.highest_rise_m << " m\n";
    }
    if (figures.beds.cells > 0) {
        std::cout << "wet cells beside land: their bed's mean is off their height by "
                  << figures.beds.rms_m() << " m rms, " << figures.beds.largest_m()
                  << " m at most\n";
    }
}

void print_shore_lines(const ShoreLines& straight, int per_cell) {
    std::cout << "shore lines: the drawn water comes within 1/" << 1.0 / shore_line_reach
              << " cell of " << static_cast<double>(straight.points) / per_cell << " of "
              << straight.lines << " cell lengths between shore cells' centres; "
              << straight.over_half << " lines over half, the longest straight run "
              << straight.longest_run << " cells\n";
}

}  // namespace

int cmd_tile(const fs::path& config_path, const std::optional<fs::path>& from,
             lm::PatchId patch, const fs::path& out_path) {
    const DetailWorld detail(config_path, from);
    const lm::Tile tile = lm::make_tile(detail.source(), patch);
    const double spacing_m = std::ldexp(detail.ground.dx(), patch.level);
    lm::Field2D<double> ground(lm::patch_quads + 1, lm::patch_quads + 1, spacing_m);
    for (std::size_t k = 0; k < tile.vertices.size(); ++k) {
        ground.values()[k] = tile.vertices[k].own.ground_m;
    }
    if (!out_path.parent_path().empty()) {
        fs::create_directories(out_path.parent_path());
    }
    lm::write_heights(out_path, ground);
    const auto cell = [&](int index, int n) {
        return lm::level_vertex_cell(index * lm::patch_quads, n, patch.level);
    };
    const int nx = detail.ground.nx();
    const int ny = detail.ground.ny();
    std::cout << "wrote " << out_path.string() << '\n'
              << "tile (" << patch.level << ", " << patch.x << ", " << patch.y << "), "
              << spacing_m << " m between points\n"
              << "from cell coordinate (" << cell(patch.x, nx) << ", " << cell(patch.y, ny)
              << ") to (" << cell(patch.x + 1, nx) << ", " << cell(patch.y + 1, ny) << ")\n"
              << "drawn levels " << tile.levels.min_m << " to " << tile.levels.max_m << " m\n";
    return 0;
}

int cmd_detail(const fs::path& config_path, const std::optional<fs::path>& from, int level,
               lm::CellIndex first, lm::CellIndex last, const fs::path& out_dir) {
    if (level >= 0 || level < lm::detail_deepest_level) {
        throw std::runtime_error("--level must be -14 to -1");
    }
    const DetailWorld detail(config_path, from);
    if (!(detail.ground.in_bounds(first.i, first.j) && detail.ground.in_bounds(last.i, last.j) &&
          first.i < last.i && first.j < last.j)) {
        throw std::runtime_error("--cells: needs I0 < I1 and J0 < J1, inside the map");
    }
    const int per_cell = 1 << -level;
    if (std::max(last.i - first.i, last.j - first.j) > (max_picture_side - 1) / per_cell) {
        throw std::runtime_error("--cells: more than " + std::to_string(max_picture_side) +
                                 " points a side at this level");
    }

    // The patches that cover the picture, row by row.
    const lm::CellIndex from_vertex{first.i * per_cell, first.j * per_cell};
    const lm::CellIndex to_vertex{last.i * per_cell, last.j * per_cell};
    const lm::CellIndex from_patch{from_vertex.i / lm::patch_quads,
                                   from_vertex.j / lm::patch_quads};
    const lm::CellIndex to_patch{(to_vertex.i - 1) / lm::patch_quads,
                                 (to_vertex.j - 1) / lm::patch_quads};
    std::vector<lm::PatchId> patches;
    for (int y = from_patch.j; y <= to_patch.j; ++y) {
        for (int x = from_patch.i; x <= to_patch.i; ++x) {
            patches.push_back({level, x, y});
        }
    }
    const lm::DetailSource source = detail.source();
    const std::vector<lm::Tile> tiles = lm::make_tiles(source, patches);

    const double spacing_m = std::ldexp(detail.ground.dx(), level);
    lm::Field2D<double> levels(to_vertex.i - from_vertex.i + 1, to_vertex.j - from_vertex.j + 1,
                               spacing_m, detail.ground.cell_x(first.i) - 0.5 * spacing_m,
                               detail.ground.cell_y(first.j) - 0.5 * spacing_m);
    for (const lm::Tile& tile : tiles) {
        for (int row = 0; row <= lm::patch_quads; ++row) {
            for (int column = 0; column <= lm::patch_quads; ++column) {
                const int i = tile.patch.x * lm::patch_quads + column - from_vertex.i;
                const int j = tile.patch.y * lm::patch_quads + row - from_vertex.j;
                if (levels.in_bounds(i, j)) {
                    levels(i, j) = tile.vertices[static_cast<std::size_t>(
                                                     row * (lm::patch_quads + 1) + column)]
                                       .own.level_m;
                }
            }
        }
    }
    const lm::Field2D<double> shade = lm::hillshade(levels);
    for (const fs::path& path : lm::write_pictures(out_dir, levels, shade)) {
        std::cout << "wrote " << path.string() << '\n';
    }
    std::cout << "level " << level << ", " << spacing_m << " m between points, " << levels.nx()
              << " x " << levels.ny() << " points, " << tiles.size() << " tiles\n";

    print_dry_figures(dry_figures(source, level, first, last));
    print_channel_figures(channel_figures(source, level, first, last));
    print_shore_figures(shore_figures(source, level, first, last));
    print_shore_lines(shore_lines(source, level, first, last), per_cell);

    // About 400 tiles, for a steady figure whatever the size of the picture.
    const std::span<const lm::PatchId> timed =
        std::span(patches).first(std::min<std::size_t>(patches.size(), 400));
    const int passes = 1 + 400 / static_cast<int>(timed.size());
    lm::set_thread_count(1);
    const double one_thread = milliseconds_per_tile(source, timed, passes);
    lm::set_thread_count(0);
    const double all_threads = milliseconds_per_tile(source, timed, passes);
    std::cout << "time per tile: " << one_thread << " ms on one thread, " << all_threads
              << " ms on all\n";
    return 0;
}

}  // namespace lmcli
