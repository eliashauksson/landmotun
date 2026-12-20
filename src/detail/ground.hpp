#pragma once

// The ground between the cell centres (M4d, zoom into detail): a surface made up from
// the simulated cells, finer the closer one looks. A pure function of the world, its
// seed and the place: it is made on demand, never saved, and nothing reads it back
// into the simulation.
//
// COORDINATES are in cells: the centre of cell (i, j) is (u, v) = (i, j), as RIVERS in
// core/view3d.hpp. The surface is defined on the cells, -0.5 <= u < nx - 0.5 and the
// same for v; what is drawn ends at the last centres, as the cells' mesh does. Where a
// rule below asks for a cell outside the grid, it gets the nearest one inside. Level K < 0
// has 2^-K vertices per cell; its vertices and patches are named in
// core/terrain_lod.hpp (PATCHES). Below, mix(a, b, t) = a + t (b - a), and BILINEAR is
// mix along x, then along y, between the four cell centres around a point.
//
// PER CELL
//   z       the ground, metres
//   z'      its second height (DEEP WATER): z on a dry cell, and on a wet one
//           max(z, L - shore_drop dx)
//   wet     its drawn water value (drawn_water, core/view3d.hpp) is not 0, so a lake
//           too shallow to be drawn is dry
//   side    1 if it is wet; 0 if it is dry with a wet cell in its 3 x 3 (a SHORE CELL);
//           else -1
//   L       the water level it is held to (SHORES). Wet: its drawn level. A shore cell:
//           the highest drawn level of the wet cells in its 3 x 3. Other dry cells have
//           none
//   sand    clamp(sediment / sand_full_m, 0, 1)
//   slope   the length of (dz/dx, dz/dy), the true slopes of mesh_normal at stride 1
//   hard    is_hard_rock of the rock at its surface; false on uniform rock
//
// THE CELLS' MESH is what level 0 draws: in the square of the four centres around the
// point, cut along its north-west to south-east diagonal, the straight interpolation
// of the corners' values over the point's triangle. It is used for z, the drawn level,
// the water depth (vertex_water_depth at stride 1), sand and the slopes.
//
// THE CURVED PIECES. B(u, v) is quartic along each axis within a cell, has the same
// height and the same slope on both sides of every border, and has the cell's z as its
// mean over the cell. With i = floor(u + 0.5), j = floor(v + 0.5):
//   B = the sum over p, q = -2 .. 2 of W_p(u - i + 0.5) W_q(v - j + 0.5) z(i + p, j + q).
// W_p(t) are the weights of five cells in a row, z-2 to z2, at t = 0 to 1 across the
// middle one. They are those of the one quartic with
//   height (7 (a + b) - (a' + b')) / 12 and slope (15 (b - a) - (b' - a')) / 12
//   at the border between cells a and b, where a' is the one before a and b' after b
//   (so at t = 0 from z-2 to z1, and at t = 1 from z-1 to z2), and with mean z0.
// The two sides of a border work out the same height and slope, hence no steps and no
// creases. B does not pass through z at the centre. It stays within the range of the
// 5 x 5 cells around, widened by curved_widening of that range at each end: the W_p add
// up to 1 and their sizes to at most 41 / 24, at the centre.
//
// DEEP WATER. A dry cell beside water far deeper than the cell is high would be drawn as a
// mound: its side by the water falls towards the bed, and the rest of it rises to keep the
// mean. So land is made as if the water were at most shore_drop dx deep, and the fall to the
// true bed lies inside the first wet cell:
//   c   at a corner of four cells: 1 if any of them is dry, else 0
//   w   in cell (i, j), with t = u - i + 0.5, s = v - j + 0.5 and f(x) = x x (3 - 2 x):
//       mix(mix(c_sw, c_se, f(t)), mix(c_nw, c_ne, f(t)), f(s))
//   G = B of z where w = 0, B of z' where w = 1, else mix(B of z, B of z', w)
// w is 1 all over a dry cell and 0 all over a wet one with no dry cell in its 3 x 3. It and
// its slope are the same on both sides of every border, since f is level at 0 and 1, so G
// has no step and no crease. Over a dry cell G is B of z', whose mean is z' = z. Where no
// cell of the 5 x 5 has z' != z, G is B bit for bit.
//
// ROUGHNESS r, per cell and bilinear between the centres, without unit: 0 on a wet cell,
// and on a dry one
//   mix(hard ? rough_hard : rough_soft, rough_sediment, sand)
//   * (rough_flat_share + (1 - rough_flat_share) min(slope / rough_steep_slope, 1))
//
// NOISE. Octave L <= -2 is gradient noise on M = 2^(-L-1) lattice cells along a cell
// (2, 4, 8, ...), so of wavelength dx / M, at lattice coordinates p = (u + 0.5) M,
// q = (v + 0.5) M: cell borders are lattice lines, and centres lattice points.
//   detail_seed  = splitmix64_mix(seed ^ 0x64657461696c5f5f)              ("detail__")
//   octave seed  = splitmix64_mix(detail_seed + n SplitMix64::increment),  n = -L - 1
//   gradient     = noise_gradients[noise_lattice_hash(ix, iy, octave seed) >> 60]
//                  TIED: its x part is 0 if ix is a multiple of M, its y part if iy is;
//                  then times (dx / M) r, with r at the lattice point
// The value, in metres, has the corner values of sim/noise.hpp and its noise_blend.
//
// Its mean over a cell is 0, however r varies. Over one lattice cell, a corner with
// gradient G adds (+-Gx +- Gy) / 14 of the lattice cell's area, + where the lattice
// cell lies on the positive side of the corner. Inside a cell, the four lattice cells
// around a point cancel. A point on a cell's border has only two of them in the cell,
// which leaves the part across the border, and a cell's corner only one: TIED makes
// those parts 0. Without it the surface would not keep the cells' heights.
//
// An octave is 0 at its lattice points, which are the vertices of level L + 1, and at
// most (sqrt(2) / 2) (dx / M) rough_hard (detail_octave_bound).
//
// THE FREE GROUND of level K < 0 is
//   S = G + the octaves -2, -3, .. K, added in that order,
// everywhere, under water too. Its mean is z over every dry cell, and over every wet one
// where G is B.
//
// CHANNELS. Along the rivers the free ground is moved so that the valley's bottom lies on the
// simulated bed, and the channel is cut into it (channels.hpp). B keeps a cell's mean, and a
// river cell in a valley holds part of both valley sides, so without this the bottom lies
// metres below the bed and rises and falls along the river. A source without receivers has no
// channels, and its ground is as without this section, bit for bit.
//
// Per cell, more:
//   link   river_link_byte (core/view3d.hpp) of its receiver and the drawn water values
//   bed    the level its river runs at: its drawn level if it is wet, else z + its lake depth
//          (a lake too shallow to be drawn)
//   Q      its drainage area times the source's discharge per area
// A cell c has a CHANNEL PIECE if its link has the source bit, its area is at least
// channel_least_area_m2 and its receiver r is dry. The piece runs on THE RIVER LINE's of c
// (core/view3d.hpp), in its river_line_parts parts. Along it, with rr the receiver of r:
//   h(t) = (1 - t)^2 h_from + 2 t (1 - t) h_bend + t^2 h_to
//          h_from = (bed c + bed r) / 2,   h_bend = bed r
//          h_to   = bed r where the piece ends at r's centre; bed rr where rr is wet (the bed
//                   reaches the water half a cell before its centre); else (bed r + bed rr) / 2
//   a    = min(river_true_half_width_cells(Q), river_max_half_width_cells), in cells
//   D    = min(channel_depth_coefficient_m Q^channel_depth_exponent, channel_most_depth_m)
// h never rises along a piece where bed c >= bed r >= bed rr, and pieces meet at one height.
// Along a part, h and the rise of the valley beside it go evenly from the one end to the other:
//   wall = the lower of G at the two points channel_reach beyond the channel's edge, at right
//          angles to the part on either side, at each end of the part
//   rise = max(wall - h, 0)
// For a point, each part i has its nearest point, t_i along it, the distance d_i to that in
// cells, and e_i = max(d_i - a_i, 0), the distance beyond the channel's edge.
//
// THE MOVE, over the parts with e_i < channel_reach:
//   w_i    = (channel_reach / max(e_i, channel_least_distance) - 1)^2
//   H      = sum of w_i h_i(t_i) / sum of w_i           the bed beside the point
//   R      = sum of w_i rise_i(t_i) / sum of w_i
//   x      = least e_i / channel_reach,   f = (x^2 (3 - 2 x))^2
//   moved  = H + R x (1 - f) + (S - H) f
// and moved = S where no part is that near. At the channel's edge the ground is the bed. From
// there it rises evenly towards the valley's lower side, and it is the free ground from
// channel_reach on, with no step or crease there. S counts for little near the line (f is 0.01
// at x = 0.2 and 0.25 at 0.5), since in a valley along the diagonal it swings by tens of metres
// a cell: B has a pit at every river cell, whose four neighbours are all valley side, and a
// saddle at the corner between two. On a plain R is 0 and the ground is level with the bed,
// with no banks.
//
// Over water moved ground may not stand up out of it. The valley's sides are land, and a river
// beside a lake or the sea may lie above it. So where s' of THE MOVED LINE is above 0 and
// moved > S, moved goes back to S, by smoothstep(s' / channel_water_fade), all the way from
// s' = channel_water_fade on. The cut comes after this, so a river's line stays at its bed.
//
// THE CUT, over the parts with e_i < channel_bank_reach:
//   bed_i  = h_i(t_i) - channel_middle_depth D_i (1 - (d_i / a_i)^2) where d_i < a_i,
//            else h_i(t_i)
//   bank_i = channel_bank_slope dx e_i / (1 - e_i / channel_bank_reach)
//   C      = min(max(moved, the highest bed_i - bank_i), the lowest bed_i + bank_i)
// and C = moved where no part is that near. Inside a channel the ground is its bed, a parabola
// of mean depth D. A lower channel beside it cuts into it, never the other way.
//
// SHORES. The free ground crosses the water level where it will. C is held to the water
// only where water would stand further than half a cell from a wet cell, or dry ground
// further than that from a dry one. With s = side, bilinear, and L bilinear over those of
// the four centres that have one, divided by their share of the weight (1 where s >= 0,
// 1 - |s| below), and with s' of THE MOVED LINE, where s > -1:
//   floor  = L - k dx |s'| / (1 - |s'|)      k = shore_bank_slope where s' < 0, shore_slope
//                                            where s' > 0; none where |s'| = 1
//   cap    = L - shore_least_depth_m + shore_slope dx (1 - s') / s'      none where s' <= 0
//   ground = min(max(C, floor), cap)
// and where s = -1 ground = C. A higher lake further off is not in L, so it raises no
// ground beside a lower water. On the moved line (s' = 0) the ground is at least L, and
// between wet centres (s = 1) it is at least shore_least_depth_m under water. In between it
// is held only where it is far on the wrong side. The ground has no step where a rule ends:
// the floor has gone down out of reach at s' = -1 and s' = 1, and the cap up at s' = 0. A
// cell is HELD if its ground differs from C anywhere on it.
//
// THE MOVED LINE. A shore that is held would follow the lines between the shore cells'
// centres (s = 0), straight and along the grid. So the line it is held on is moved towards
// the water by noise:
//   n1, n2, n4   the noise of sim/noise.hpp on 1, 2 and 4 lattice cells along a cell, at
//                p = (u + 0.5) M, q = (v + 0.5) M as in NOISE, but with the gradients as
//                they are: not TIED and not scaled. Each is within sqrt(2) / 2
//   shore_seed   = splitmix64_mix(seed ^ 0x73686f72655f5f5f)               ("shore___")
//   octave seed  = splitmix64_mix(shore_seed + n SplitMix64::increment),  n = 1, 2, 3
//   m    = 0.5 + 0.4 n1 + 0.2 n2 + 0.1 n4            between 0.005 and 0.995
//   s'   = s - shore_shift m (1 - |s|)
// s' rises with s, is 1 where s is 1 and -1 where s is -1, and is 0 where s = c, with
// c = shore_shift m / (1 + shore_shift m): up to a third of the way from the shore cells'
// centres to the wet ones, a sixth on average. m is of the place alone, the same on every
// level, so the line is too.
//
// Only towards the water: the other way water would pass a lake's spill cell and stand on
// the slope below it. As s' <= s, water ends at or before the lines between the shore cells'
// centres. At a lake's corner one centre of the square is wet, the line is a curve, and the
// shore's right angle goes. Behind the line the ground may lie below the water, at a centre
// line by up to shore_bank_slope dx shore_shift / (1 - shore_shift).
//
// Water stands only in a square with a wet corner, level: at W, the lowest drawn level of
// the wet corners of every square that touches the point (two on an edge between squares,
// four at a centre). Cells of one lake have the same level to rounding, and wet cells
// that touch are of one water. A shore cell between two waters has the higher L, so the
// moved lines on both its sides are held to that; W there is the lower level, or the
// lower water would be drawn up the bank to its centre lines. A shallow lake cell beside
// drawn water is a shore cell, held up to that water's level.
//
// THE SURFACE of level K < 0 is the ground above, with the sand of the cells' mesh and
//   water depth = min(W - ground, shore_edge_slope dx s') where s' < 1, W - ground where
//                 s' = 1; 0 where no touching square has a wet corner
//   drawn level = W where the water depth is above 0, else the ground.
//
// THE DRAWN SHORE. A tile carries the depth at its vertices, and water is drawn where the
// depth, interpolated straight between them, is above 0 (shaders/terrain.frag). The depth is
// above 0 exactly where s' > 0 and the ground is below W. Its size is made for that
// interpolation: within a cell of a shore cell it is not the water's depth. Across the moved
// line it is shore_edge_slope dx s', which changes evenly from behind the line to ahead of
// it, so the 0 between a dry vertex and a wet one falls on the line, on every level, as near
// as its vertices allow. Behind the line the ground may lie below W: were the depth 0 there,
// the drawn water would run on to the dry vertex, and the shore go in steps along the
// vertices. With the limit on one side only, the two sides differ in size and the 0 falls
// beside a vertex again. Where the ground itself comes up through W ahead of the line, the
// depth is W - ground on both sides, as on a free shore. Slopes of 0.01 to 0.05 were compared
// (docs/plans/s46f-plan.md): a smaller one moves free shores towards the water, a larger one
// leaves W - ground in force beside held lines. On a free shore far steeper than the slope the
// wet vertex is limited and the dry one is not, so the 0 falls up to a vertex spacing too far
// towards the water.
//
// A dry vertex is drawn at its ground. So behind a held line the water's edge may be drawn
// below W, as on a free shore it is drawn above it.
//
// LEVELS. The free ground of level K is that of level K + 1 plus one octave that is 0 at
// level K + 1's vertices, and the channels and holding depend on the place and on S alone
// (a channel's wall is taken from G, which is of no level). So a vertex has the same ground,
// depth and drawn level on every level below 0 that has it, bit for bit, and a finer level
// moves the ground and the drawn level by at most detail_octave_bound.
// Level 0 shows the cells, which are the means of this surface, not points on it.
//
// THE MEAN. Over a dry cell that is not HELD and has no channel part with e < channel_reach
// anywhere on it, the mean of the ground is z, at every level, to rounding, and so it is over
// such a wet one where G is B. Cells near a channel do not keep it: they mostly come out
// higher, since the bottom of a valley is raised to the bed. Over the other wet cells, those
// beside land in deep water, it is not: they are mostly drawn shallower. A held dry cell is
// usually too high and a held wet one too low. A tile's vertices only sample the surface, so
// their mean comes near z but is not exactly it.
//
// REPRODUCIBLE: the same build gives the same bits, on any number of threads and
// whatever box a point is asked in. Only +, -, *, /, std::sqrt and std::floor make the values,
// but for the slopes, which come from mesh_normal and so from std::hypot, and a channel's width
// and depth, which come from std::pow: r, and with it the noise, and the channels may differ in
// the last bits between maths libraries. Vertex positions are exact, so an octave is exactly 0
// at its lattice points.
//
// NOT FROZEN during M4d: no saved file depends on it, and no hash is pinned.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/view2d.hpp"
#include "detail/channels.hpp"
#include "sim/depressions.hpp"
#include "sim/drainage.hpp"
#include "sim/geology.hpp"
#include "sim/world.hpp"

namespace lm {

inline double mix(double a, double b, double t) { return a + t * (b - a); }

inline constexpr double detail_finest_spacing_m = 1.0;
inline constexpr int detail_deepest_level = -14;

// The size of an octave as a share of its wavelength. None of these has a source.
inline constexpr double rough_hard = 0.15;
inline constexpr double rough_soft = 0.08;
inline constexpr double rough_sediment = 0.02;
inline constexpr double rough_flat_share = 0.3;   // of it on level ground
inline constexpr double rough_steep_slope = 0.5;  // all of it from here on

// DEEP WATER: metres of depth per metre of cell. No source.
inline constexpr double shore_drop = 0.02;

// SHORES. None has a source.
inline constexpr double shore_slope = 1.0;       // of the floor under water and of the cap
inline constexpr double shore_bank_slope = 0.2;  // of the floor on the dry side of the line
inline constexpr double shore_shift = 0.5;       // THE MOVED LINE, as a share of the way
inline constexpr double shore_least_depth_m = 0.01;
inline constexpr double shore_edge_slope = 0.03;  // THE DRAWN SHORE: the depth's limit

inline constexpr double curved_widening = (41.0 * 41.0 / (24.0 * 24.0) - 1.0) / 2.0;

// What the detail of one map is made from. Views: nothing is copied, and what they
// point to must outlive it. World state that detail comes to depend on belongs here.
struct DetailSource {
    const Field2D<double>* ground = nullptr;      // bedrock + sediment, metres
    const Field2D<double>* lake_depth = nullptr;  // DepressionFill's
    const Field2D<std::uint8_t>* sea = nullptr;   // and its sea
    const Field2D<double>* sediment = nullptr;
    const Field2D<double>* bedrock = nullptr;
    const Geology* geology = nullptr;
    std::uint64_t seed = 0;
    // CHANNELS. None of them: no rivers.
    const Field2D<std::uint32_t>* receiver = nullptr;  // FlowRouting's
    const Field2D<double>* area_m2 = nullptr;          // Drainage's
    double discharge_per_m2 = 0.0;                     // m^3/s per m^2 of drainage area
};

// ground must be world.elevation() and fill its fill. Throws std::invalid_argument if
// the grids differ. The rest of the world was checked when it was made, stepped or
// loaded: this is asked for in every frame, so it looks at no cell.
DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const DepressionFill& fill);
// The same with rivers. water must be ground_water of this ground and the world's rain.
DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const GroundWater& water);

// The first level K with dx 2^K <= detail_finest_spacing_m, but none below
// detail_deepest_level; 0 if the cells are that fine already.
int detail_finest_level(double dx_m);

// What the surface reads of cell k of the map: z, its drawn water value (core/view3d.hpp),
// 0 on a dry cell, and z'.
struct SourceCell {
    double ground_m;
    double water;
    double second_m;
};
SourceCell source_cell(const DetailSource& source, std::size_t k);

// The part of the map that a box of cells needs, as fields for the functions of
// core/view3d.hpp, and the curved surfaces on it. Those functions hold a neighbour at the
// field's edge, so the box reaches two cells further than what is asked of it, except at the
// map's own edges.
struct SourceWindow {
    CellIndex grid_last;  // of the whole map
    CellIndex first;      // of the fields
    Field2D<double> ground;
    Field2D<double> water;    // the drawn water values, 0 on a dry cell
    Field2D<double> second;   // z'
    bool deep_shore = false;  // whether they hold both a dry cell and one with z' != z

    SourceWindow() = default;
    // The cells from `from` to `to`, both included, that are on the map.
    SourceWindow(const DetailSource& source, CellIndex from, CellIndex to);

    // The highest drawn level of the wet cells in the 3 x 3 around cell (i, j) of the
    // fields, or -infinity.
    double highest_water_around(int i, int j) const;
    double curved_sum(const Field2D<double>& heights, double u, double v) const;  // B of a field
    double land_weight(double u, double v) const;                                 // w
    double smooth_ground(double u, double v) const;                               // G
};

// The most that octave L <= -2 moves the ground, metres.
double detail_octave_bound(double dx_m, int octave_level);

// The ground at a point.
struct GroundPoint {
    double ground_m = 0.0;
    double level_m = 0.0;        // the drawn level, before exaggeration
    double water_depth_m = 0.0;  // the drawn water is where it is > 0; its size is made for
                                 // the shader (THE DRAWN SHORE), not the water's depth
    double sand = 0.0;           // share of the sediment tint, 0 to 1
};

// The surface of one level on a box of points, with the cells and the noise gradients
// there worked out once. Reads the source only while it is made.
class DetailGround {
public:
    // For the points from `first` to `last`, both included, in cell coordinates.
    // level must be detail_deepest_level to -1, else std::invalid_argument.
    DetailGround(const DetailSource& source, int level, vec2 first, vec2 last);

    // What each is at a point of the box.
    GroundPoint at(double u, double v) const;           // THE SURFACE
    GroundPoint cells_mesh(double u, double v) const;   // THE CELLS' MESH
    double curved_piece(double u, double v) const {     // B of z
        return window_.curved_sum(window_.ground, u, v);
    }
    double land_weight(double u, double v) const {      // w
        return window_.land_weight(u, v);
    }
    double smooth_ground(double u, double v) const {    // G
        return window_.smooth_ground(u, v);
    }
    double free_ground(double u, double v) const;       // S
    double channel_ground(double u, double v) const;    // C
    double side(double u, double v) const;              // s
    double moved_side(double u, double v) const;        // s'
    double roughness(double u, double v) const;         // r
    double octave(int octave_level, double u, double v) const;  // level to -2
    vec2 cells_slopes(double u, double v) const;        // the cells' mesh of the slopes

private:
    struct Cell {
        double ground_m;
        double level_m;
        double water_depth_m;
        double sand;
        double slope_x;
        double slope_y;
        double side;
        double held_to_m;  // L, or 0 in a cell without
        double rough;
    };
    // The square of centres around a point, and where the point is in it.
    struct Square {
        const Cell& sw;
        const Cell& se;
        const Cell& nw;
        const Cell& ne;
        double fx;
        double fy;

        double mesh(double Cell::*value) const;
        double bilinear(double Cell::*value) const;
    };
    struct Octave {
        double per_cell;  // M
        std::int64_t first_x;
        std::int64_t first_y;
        std::int64_t width;
        std::vector<vec2> gradients;  // scaled, and tied in the ground's, row by row
    };

    const Cell& cell(int i, int j) const;
    Square square_at(double u, double v) const;
    double water_level(double u, double v) const;  // W, or infinity without a wet corner
    template <typename Gradient>
    static Octave make_octave(int per_cell, std::uint64_t seed, vec2 first, vec2 last,
                              Gradient gradient);
    static double octave_at(const Octave& octave, double u, double v);
    void add_octave(int octave_level, std::uint64_t detail_seed, vec2 first, vec2 last);
    void add_shore_octaves(std::uint64_t seed, vec2 first, vec2 last);
    double moved(double s, double u, double v) const;  // s' where s is this

    double dx_m_;
    CellIndex first_cell_;  // of cells_
    int width_ = 0;
    std::vector<Cell> cells_;
    SourceWindow window_;  // the cells and two more on each side
    Channels channels_;
    std::vector<Octave> octaves_;        // from level -2 on
    std::vector<Octave> shore_octaves_;  // n1, n2 and n4; none without a shore cell in cells_
};

// The same for a single point. To ask for many, make one DetailGround.
GroundPoint cells_point(const DetailSource& source, double u, double v);
GroundPoint detail_point(const DetailSource& source, int level, double u, double v);

// The drawn level of the ground on a level below 0, or of the cells from 0 up, at a place,
// or at the mesh's nearest point for a place outside it.
double drawn_level_at(const DetailSource& source, int level, WorldPoint place);

}  // namespace lm
