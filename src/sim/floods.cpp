#include "sim/floods.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <limits>
#include <memory>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

#include "sim/cell_loops.hpp"
#include "sim/flow.hpp"
#include "sim/neighbours.hpp"

namespace lm::detail {
namespace {

constexpr double inf = std::numeric_limits<double>::infinity();

// A way between two labels, at its level.
struct Join {
    std::uint32_t a, b;
    double level;
};

// What the flood of one tile leaves for the joining.
struct Tile {
    std::vector<std::uint16_t> label;  // one a cell, its rows from south to north
    std::uint32_t labels = 1;          // label 0 is base level, in every tile
    std::vector<Join> joins;
};

struct TileGrid {
    int nx, ny, side;
    int across = (nx + side - 1) / side;
    int up = (ny + side - 1) / side;

    std::size_t size() const {
        return static_cast<std::size_t>(across) * static_cast<std::size_t>(up);
    }
    int x0(std::size_t t) const { return static_cast<int>(t) % across * side; }
    int y0(std::size_t t) const { return static_cast<int>(t) / across * side; }
    int width(std::size_t t) const { return std::min(side, nx - x0(t)); }
    int height(std::size_t t) const { return std::min(side, ny - y0(t)); }
    std::size_t cell(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(nx) +
               static_cast<std::size_t>(x);
    }
};

// ONE FLOOD of a tile, on its cells with a ring of cells around them that count as set, so
// that no neighbour needs a test against the edge. Kept from tile to tile.
class TileFlood {
public:
    explicit TileFlood(int side)
        : row_(side + 2),
          around_{-row_ - 1, -row_, -row_ + 1, -1, 1, row_ - 1, row_, row_ + 1} {
        const auto cells = static_cast<std::size_t>(row_) * static_cast<std::size_t>(row_);
        z_.resize(cells);
        level_.resize(cells);
        set_.resize(cells);
        label_.resize(cells);
    }

    // Fills `filled` in tile t with the levels of step 1, and returns its labels and joins.
    Tile run(const TileGrid& grid, std::size_t t, std::span<const double> z,
             std::span<const std::uint8_t> sea, std::span<const std::uint8_t> base,
             double sea_level_m, std::span<double> filled) {
        width_ = grid.width(t);
        height_ = grid.height(t);
        std::ranges::fill(set_, std::uint8_t{1});
        std::ranges::fill(label_, std::uint16_t{0});
        for_cells([&](int x, int y, std::uint32_t c) {
            const std::size_t k = grid.cell(grid.x0(t) + x, grid.y0(t) + y);
            z_[c] = z[k];
            set_[c] = base[k] != 0 ? 1 : 0;
            level_[c] = sea[k] != 0 ? sea_level_m : z[k];
        });
        FloodQueue queue;
        Tile tile;
        seed(queue, tile);
        flood(queue);
        tile.label.reserve(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_));
        for_cells([&](int x, int y, std::uint32_t c) {
            filled[grid.cell(grid.x0(t) + x, grid.y0(t) + y)] = level_[c];
            tile.label.push_back(label_[c]);
        });
        find_joins(tile);
        return tile;
    }

private:
    std::uint32_t place(int x, int y) const {
        return static_cast<std::uint32_t>((y + 1) * row_ + x + 1);
    }

    template <class Visit>
    void for_cells(Visit visit) const {
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                visit(x, y, place(x, y));
            }
        }
    }

    template <class Visit>
    void around(std::uint32_t c, Visit visit) const {
        for (const int d : around_) {
            visit(static_cast<std::uint32_t>(static_cast<int>(c) + d));
        }
    }

    bool has_neighbour_left(std::uint32_t c) const {
        bool left = false;
        around(c, [&](std::uint32_t n) { left = left || set_[n] == 0; });
        return left;
    }

    // Queues the base-level cells that have something to spread to, and the rim.
    void seed(FloodQueue& queue, Tile& tile) {
        rim_.clear();
        for_cells([&](int x, int y, std::uint32_t c) {
            if (set_[c] == 0) {
                if (x == 0 || y == 0 || x == width_ - 1 || y == height_ - 1) {
                    rim_.push_back(c);
                }
            } else if (has_neighbour_left(c)) {
                queue.push(level_[c], c);
            }
        });
        std::ranges::sort(rim_, [&](std::uint32_t a, std::uint32_t b) {
            return z_[a] < z_[b] || (z_[a] == z_[b] && a < b);
        });
        for (const std::uint32_t c : rim_) {
            std::uint16_t own = 0;
            around(c, [&](std::uint32_t n) { own = label_[n] != 0 ? label_[n] : own; });
            label_[c] = own != 0 ? own : static_cast<std::uint16_t>(tile.labels++);
        }
        for (const std::uint32_t c : rim_) {
            set_[c] = 1;
            queue.push(z_[c], c);
        }
    }

    // Sets every neighbour of c that is above `from`, and calls lower(n) for each other one
    // that is not set.
    template <class Lower>
    void set_higher(std::uint32_t c, double from, Lower lower) {
        around(c, [&](std::uint32_t n) {
            if (set_[n] != 0) {
                return;
            }
            if (z_[n] > from) {
                set_[n] = 1;
                level_[n] = z_[n];
                label_[n] = label_[c];
                grown_.push_back(n);
            } else {
                lower(n);
            }
        });
    }

    void spread(std::uint32_t c, double level) {
        set_higher(c, level, [&](std::uint32_t n) {
            set_[n] = 1;
            level_[n] = level;
            label_[n] = label_[c];
            flat_.push_back(n);
        });
    }

    // Lists and not recursion, which would overflow the call stack on a long slope.
    void flood(FloodQueue& queue) {
        const auto take_last = [](std::vector<std::uint32_t>& cells) {
            const std::uint32_t c = cells.back();
            cells.pop_back();
            return c;
        };
        while (!queue.empty()) {
            const Queued lowest = queue.pop();
            spread(lowest.index, lowest.level);
            while (!flat_.empty()) {
                spread(take_last(flat_), lowest.level);
            }
            while (!grown_.empty()) {
                const std::uint32_t c = take_last(grown_);
                bool left = false;
                set_higher(c, level_[c], [&](std::uint32_t) { left = true; });
                if (left) {
                    waiting_.push_back(c);
                }
            }
            for (const std::uint32_t c : waiting_) {
                if (has_neighbour_left(c)) {
                    queue.push(level_[c], c);
                }
            }
            waiting_.clear();
        }
    }

    // The lowest way between every two labels that touch in the tile.
    void find_joins(Tile& tile) {
        const std::size_t labels = tile.labels;
        lowest_.assign(labels * labels, inf);
        const auto join = [&](std::uint32_t a, std::uint32_t b) {
            if (label_[a] != label_[b]) {
                const auto [low, high] = std::minmax(label_[a], label_[b]);
                double& level = lowest_[low * labels + high];
                level = std::min(level, std::max(level_[a], level_[b]));
            }
        };
        const auto row = static_cast<std::uint32_t>(row_);
        for_cells([&](int x, int y, std::uint32_t c) {
            const bool right = x + 1 < width_;
            if (right) {
                join(c, c + 1);
            }
            if (y + 1 < height_) {
                if (x > 0) {
                    join(c, c + row - 1);
                }
                join(c, c + row);
                if (right) {
                    join(c, c + row + 1);
                }
            }
        });
        for (std::size_t a = 0; a < labels; ++a) {
            for (std::size_t b = a + 1; b < labels; ++b) {
                if (const double level = lowest_[a * labels + b]; level < inf) {
                    tile.joins.push_back(
                        {static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b), level});
                }
            }
        }
    }

    int row_;
    std::array<int, 8> around_;
    int width_ = 0;
    int height_ = 0;
    std::vector<double> z_, level_, lowest_;
    std::vector<std::uint8_t> set_;
    std::vector<std::uint16_t> label_;
    std::vector<std::uint32_t> rim_;
    std::vector<std::uint32_t> flat_;     // to spread from, at the level taken
    std::vector<std::uint32_t> grown_;    // to grow from, all above it
    std::vector<std::uint32_t> waiting_;  // grown from, with a neighbour then not set
};

// Step 2 of THE FILL IN TILES: the level of every label, those of a tile from first[t] on.
// Label 0 of every tile is the same one.
class LabelLevels {
public:
    LabelLevels(const TileGrid& grid, std::span<const Tile> tiles, std::span<const double> filled)
        : first_(tiles.size() + 1, 1) {
        for (std::size_t t = 0; t < tiles.size(); ++t) {
            first_[t + 1] = first_[t] + tiles[t].labels - 1;
        }
        std::vector<Join> joins;
        for (std::size_t t = 0; t < tiles.size(); ++t) {
            for (const Join& join : tiles[t].joins) {
                joins.push_back({of(t, join.a), of(t, join.b), join.level});
            }
        }
        join_across(grid, tiles, filled, joins);
        solve(joins);
    }

    double level(std::size_t t, std::uint16_t label) const { return level_[of(t, label)]; }

private:
    std::uint32_t of(std::size_t t, std::uint32_t label) const {
        return label == 0 ? 0 : first_[t] + label - 1;
    }

    void join_across(const TileGrid& grid, std::span<const Tile> tiles,
                     std::span<const double> filled, std::vector<Join>& joins) const {
        const int side = grid.side;
        const auto label_at = [&](int x, int y) {
            const auto t = static_cast<std::size_t>(y / side * grid.across + x / side);
            return of(t, tiles[t].label[static_cast<std::size_t>(y % side * grid.width(t) +
                                                                 x % side)]);
        };
        const auto join = [&](int x, int y, int i, int j) {
            if (i < 0 || j < 0 || i >= grid.nx || j >= grid.ny) {
                return;
            }
            const std::uint32_t a = label_at(x, y);
            const std::uint32_t b = label_at(i, j);
            if (a != b) {
                joins.push_back(
                    {a, b, std::max(filled[grid.cell(x, y)], filled[grid.cell(i, j)])});
            }
        };
        for (int x = side - 1; x + 1 < grid.nx; x += side) {
            for (int y = 0; y < grid.ny; ++y) {
                for (const int d : {-1, 0, 1}) {
                    join(x, y, x + 1, y + d);
                }
            }
        }
        for (int y = side - 1; y + 1 < grid.ny; y += side) {
            for (int x = 0; x < grid.nx; ++x) {
                for (const int d : {-1, 0, 1}) {
                    join(x, y, x + d, y + 1);
                }
            }
        }
    }

    // The lowest way from base level to every label: Dijkstra's search, with the highest
    // join of a way in the place of its length.
    void solve(std::span<const Join> joins) {
        const std::size_t labels = first_.back();
        std::vector<std::size_t> start(labels + 1, 0);
        for (const Join& join : joins) {
            ++start[join.a + 1];
            ++start[join.b + 1];
        }
        for (std::size_t l = 0; l < labels; ++l) {
            start[l + 1] += start[l];
        }
        using Way = std::pair<double, std::uint32_t>;  // a level, and a label
        std::vector<Way> ways(2 * joins.size());
        std::vector<std::size_t> next(start.begin(), start.end() - 1);
        for (const Join& join : joins) {
            ways[next[join.a]++] = {join.level, join.b};
            ways[next[join.b]++] = {join.level, join.a};
        }
        level_.assign(labels, inf);
        level_[0] = -inf;
        std::priority_queue<Way, std::vector<Way>, std::greater<>> queue;
        queue.push({level_[0], 0});
        while (!queue.empty()) {
            const auto [level, label] = queue.top();
            queue.pop();
            if (level != level_[label]) {
                continue;  // reached lower since
            }
            for (std::size_t w = start[label]; w < start[label + 1]; ++w) {
                const auto [join, to] = ways[w];
                if (const double reached = std::max(level, join); reached < level_[to]) {
                    level_[to] = reached;
                    queue.push({reached, to});
                }
            }
        }
    }

    std::vector<std::uint32_t> first_;
    std::vector<double> level_;
};

// What THE ROUTING SURFACE IN POOLS says of a cell.
enum Kind : std::uint8_t { keeps = 0, lifted = 1, perhaps = 2 };

// The pools, whose cells are one run of `cells` each.
struct Pools {
    std::vector<std::uint32_t> cells;
    std::vector<std::size_t> start{0};
    std::size_t size() const { return start.size() - 1; }
    std::span<const std::uint32_t> operator[](std::size_t p) const {
        return std::span(cells).subspan(start[p], start[p + 1] - start[p]);
    }
};

constexpr std::uint32_t no_pool = 0xFFFFFFFF;

class PoolSolver {
public:
    PoolSolver(int nx, int ny, std::span<const double> z, std::span<const std::uint8_t> base,
               std::span<const double> filled, std::span<double> s)
        : nx_(nx), ny_(ny), z_(z), base_(base), filled_(filled), s_(s), kind_(z.size()),
          pool_(z.size()) {}

    // Whether near_m was enough. Sets all of s.
    bool solve(double near_m) {
        const Pools pools = find_pools(near_m);
        parallel_for(pools.size(), 16, [&](std::size_t begin, std::size_t end) {
            Lists lists;
            for (std::size_t p = begin; p < end; ++p) {
                solve_pool(static_cast<std::uint32_t>(p), pools[p], lists);
            }
        });
        std::atomic<bool> enough{true};
        each_cell(pools.cells.size(), [&](std::size_t i) {
            for_neighbours(pools.cells[i], nx_, ny_, [&](std::uint32_t n) {
                if (pool_[n] == no_pool && base_[n] == 0 && !(z_[n] > lowest_around(n, s_))) {
                    enough = false;
                }
            });
        });
        return enough;
    }

private:
    using At = std::pair<double, std::uint32_t>;  // a level of s, and the cell
    struct Lists {
        std::vector<At> ground;  // cells that keep z, or may: sorted
        std::vector<At> raised;  // cells reached from below, in order as they come
    };

    double lowest_around(std::uint32_t c, std::span<const double> v) const {
        double lowest = inf;
        for_neighbours(c, nx_, ny_, [&](std::uint32_t n) { lowest = std::min(lowest, v[n]); });
        return lowest;
    }

    Pools find_pools(double near_m) {
        std::vector<std::vector<std::uint32_t>> of_block(cell_blocks(z_.size()));
        parallel_for(z_.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
            auto& seeds = of_block[begin / cells_per_task];
            for (std::size_t k = begin; k < end; ++k) {
                const auto c = static_cast<std::uint32_t>(k);
                s_[k] = base_[k] != 0 ? filled_[k] : z_[k];
                pool_[k] = no_pool;
                kind_[k] = keeps;
                if (base_[k] != 0) {
                    continue;
                }
                const double over_m = z_[k] - lowest_around(c, filled_);
                if (!(over_m > 0.0)) {
                    kind_[k] = lifted;
                    seeds.push_back(c);
                } else if (over_m <= near_m) {
                    kind_[k] = perhaps;
                }
            }
        });
        Pools pools;
        for (const auto& seeds : of_block) {
            for (const std::uint32_t seed : seeds) {
                if (pool_[seed] != no_pool) {
                    continue;
                }
                const auto p = static_cast<std::uint32_t>(pools.size());
                const auto add = [&](std::uint32_t c) {
                    if (kind_[c] != keeps && pool_[c] == no_pool) {
                        pool_[c] = p;
                        pools.cells.push_back(c);
                    }
                };
                add(seed);
                for (std::size_t i = pools.start.back(); i < pools.cells.size(); ++i) {
                    for_neighbours(pools.cells[i], nx_, ny_, add);
                }
                pools.start.push_back(pools.cells.size());
            }
        }
        return pools;
    }

    // Reads s only of the pool's cells and of those around it, which are in no pool.
    void solve_pool(std::uint32_t p, std::span<const std::uint32_t> cells, Lists& lists) {
        auto& [ground, raised] = lists;
        ground.clear();
        raised.clear();
        for (const std::uint32_t c : cells) {
            s_[c] = inf;  // not reached
            if (kind_[c] == perhaps) {
                ground.emplace_back(z_[c], c);
            }
            for_neighbours(c, nx_, ny_, [&](std::uint32_t n) {
                if (pool_[n] == no_pool) {
                    ground.emplace_back(s_[n], n);
                }
            });
        }
        std::ranges::sort(ground);
        ground.erase(std::unique(ground.begin(), ground.end()), ground.end());
        std::size_t g = 0;
        std::size_t r = 0;
        while (g < ground.size() || r < raised.size()) {
            At now;
            if (r < raised.size() && (g == ground.size() || raised[r].first <= ground[g].first)) {
                // (If it kept z after all, this changes nothing: every neighbour was reached
                // as low from z, or has its own z still to come.)
                now = raised[r++];
            } else {
                now = ground[g++];
                if (pool_[now.second] == p) {
                    // It keeps z if a neighbour below it is done, also where one as high as
                    // itself has just lifted it. Else the first neighbour done lifts it.
                    if (!(now.first > lowest_around(now.second, s_))) {
                        continue;
                    }
                    s_[now.second] = now.first;
                }
            }
            const double up = now.first + routing_epsilon_m;
            for_neighbours(now.second, nx_, ny_, [&](std::uint32_t n) {
                // Not a cell of another pool that touches the same ground.
                if (pool_[n] != p || !(s_[n] > up) ||
                    (kind_[n] == perhaps && z_[n] > now.first)) {
                    return;
                }
                if (!(up > now.first)) {  // the cells would not drain
                    throw std::invalid_argument(
                        "route_flow: the heights are too large for routing_epsilon_m");
                }
                // Later ones come no lower, so each cell is listed once.
                s_[n] = up;
                raised.emplace_back(up, n);
            });
        }
    }

    int nx_, ny_;
    std::span<const double> z_;
    std::span<const std::uint8_t> base_;
    std::span<const double> filled_;
    std::span<double> s_;
    std::vector<std::uint8_t> kind_;   // a Kind
    std::vector<std::uint32_t> pool_;  // the number of a cell's pool, or no_pool
};

}  // namespace

void fill_in_tiles(int nx, int ny, std::span<const double> z, std::span<const std::uint8_t> sea,
                   std::span<const std::uint8_t> base, double sea_level_m,
                   std::span<double> filled, int side) {
    const TileGrid grid{nx, ny, side};
    std::vector<Tile> tiles(grid.size());
    parallel_for(grid.size(), 1, [&](std::size_t begin, std::size_t end) {
        TileFlood flood(side);
        for (std::size_t t = begin; t < end; ++t) {
            tiles[t] = flood.run(grid, t, z, sea, base, sea_level_m, filled);
        }
    });
    const LabelLevels levels(grid, tiles, filled);
    parallel_for(grid.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t t = begin; t < end; ++t) {
            std::size_t at = 0;
            for (int y = 0; y < grid.height(t); ++y) {
                for (int x = 0; x < grid.width(t); ++x) {
                    double& f = filled[grid.cell(grid.x0(t) + x, grid.y0(t) + y)];
                    f = std::max(f, levels.level(t, tiles[t].label[at++]));
                }
            }
        }
    });
}

void route_in_pools(int nx, int ny, std::span<const double> z, std::span<const std::uint8_t> base,
                    std::span<const double> filled, std::span<double> s, double near_m) {
    if (largest_of(base.size(), [&](std::size_t k) { return base[k] != 0 ? 1.0 : 0.0; }) == 0.0) {
        throw std::invalid_argument("route_flow: the fill has no base-level cell");
    }
    PoolSolver solver(nx, ny, z, base, filled, s);
    while (!solver.solve(near_m)) {
        near_m = std::max(10.0 * near_m, routing_epsilon_m);  // from 0 too
    }
}

}  // namespace lm::detail
