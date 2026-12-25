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
//   say     how much its flow link counts when a square is cut (THE FLOW FACETS). 0 on a wet
//           cell and on one that is its own receiver; else, with f(x) = x x (3 - 2 x) and x held
//           to 0..1 here and below, f((area / dx^2 - 1) / (flow_full_cells - 1)): 0 where a cell
//           drains only itself, 1 from flow_full_cells cells' area on
//   stream  how much that link is a stream (THE ROUNDING). 0 on a wet cell; else say or
//           f(ln(area / stream_least_area_m2) / ln(stream_full_area_m2 / stream_least_area_m2)),
//           the smaller: ground that is not cut along a link is not creased on it. On cells up
//           to 100 m say is 1 wherever the other is above 0
// where area is its drainage area. Its LINK is the straight line from its centre to its
// receiver's, if it is dry and not its own receiver. A source without receivers has no links.
//
// THE CELLS' MESH is what level 0 draws: in the square of the four centres around the
// point, cut along its north-west to south-east diagonal, the straight interpolation
// of the corners' values over the point's triangle. It is used for z, the drawn level,
// the water depth (vertex_water_depth at stride 1), sand, the cells' gravel (THE GRAVEL) and the
// slopes.
//
// THE FLOW FACETS of a height field Z (z or z'). In the square of the four centres around a
// point, with corners sw, se, nw, ne and the point at (fx, fy) in it:
//   T      = Z_sw + Z_ne - Z_se - Z_nw
//   slash  = the largest say of the links that run along its south-west to north-east diagonal,
//            0 without one
//   back   = the same for the other diagonal
//   alpha  = 1 - back where T >= 0, slash where T < 0
//   F      = Z_sw + fx (Z_se - Z_sw) + fy (Z_nw - Z_sw)
//            + T (alpha min(fx, fy) + (1 - alpha) max(fx + fy - 1, 0))
// Two flat triangles, cut along the south-west to north-east diagonal where alpha is 1 and along
// the other where it is 0. Without a link the cut is along the higher diagonal, so a spur stays
// whole. A link along the lower one moves the cut onto it by its say, so its valley runs straight
// from centre to centre, with no hump between. On a square's edge F is the straight line between
// the two corners whatever alpha is, so F has no step.
//
// THE ROUNDING. Over the links with a stream above 0 at either end, with d the distance in cells
// from the point to the link and t, 0 to 1, where its nearest point is along it:
//   s(t) = stream + t (stream' - stream), with stream its cell's and stream' its receiver's, or
//          its cell's again where the receiver is wet
//   c    = min(1, the least of d / stream_reach + 1 - s(t))
//   h    = max(round_most f(c), round_least)
//   base = the mean of F over the square from (u - h, v - h) to (u + h, v + h)
// So on a whole stream (stream 1) the valley's line is a crease, and from stream_reach on,
// and wherever only smaller water runs, the ground is smooth. The mean is worked out exactly: h is
// below 1, so it reaches into at most 3 x 3 squares, and over each of them, with M(x, y) the
// integral of min(s, t) over 0..x, 0..y, that of F comes from M at the corners of the part
// reached. A corner outside the grid has the height of the nearest cell inside.
//
// What the base keeps, in the place of the cells' means, which it does not keep (THE MEAN):
//   on a plane it is the plane;
//   it is within the heights of the 4 x 4 cells around the point, floor(u) - 1 to floor(u) + 2
//     and the same for v, since F is within those of its square;
//   on the link of a whole stream, one from stream_full_area_m2 and flow_full_cells cells' area
//     on, it is the straight line between the two cells' heights, and so a cell's height at such
//     a cell's centre, within T round_least;
//   it has no step: F has none, and c is the least of functions without one. It has creases
//     along streams, on purpose, and faint ones where the nearest link changes.
//
// DEEP WATER. Land beside water far deeper than it is high would begin to fall towards the bed
// well before the shore. So land is made as if the water were at most shore_drop dx deep, and
// the fall to the true bed lies inside the first wet cell:
//   c   at a corner of four cells: 1 if any of them is dry, else 0
//   w   in cell (i, j), with t = u - i + 0.5 and s = v - j + 0.5:
//       mix(mix(c_sw, c_se, f(t)), mix(c_nw, c_ne, f(t)), f(s))
//   G = the base of z where w = 0, of z' where w = 1, else mix(base of z, base of z', w)
// w is 1 all over a dry cell and 0 all over a wet one with no dry cell in its 3 x 3. It and
// its slope are the same on both sides of every border, since f is level at 0 and 1, so G
// has no step, and no crease that the bases do not have. T and alpha are those of the field in
// use; the says and the rounding are the same for both. Where no cell of the 4 x 4 around a
// point has z' != z, G is the base of z bit for bit.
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
// those parts 0. Without it the noise would raise some cells and lower others.
//
// An octave is 0 at its lattice points, which are the vertices of level L + 1, and at
// most (sqrt(2) / 2) (dx / M) rough_hard (detail_octave_bound).
//
// THE FREE GROUND of level K < 0 is
//   S = G + the octaves -2, -3, .. K, added in that order,
// everywhere, under water too.
//
// CHANNELS. Along the rivers the free ground is moved so that the valley's bottom lies on the
// simulated bed, and the channel is cut into it (channels.hpp). The base has its valley's bottom
// on the links, from centre to centre, and a river's line is smoothed and leaves them, so without
// this the river would run up and down the foot of the valley's sides. Where the world stores how
// wide the river has worn its valley's floor (sim/world.hpp), the ground is level with the bed as
// far as that floor goes, and the valley's sides rise from its edge: a floor is the same move of
// the ground with the edge further out, not a second surface. A source without receivers has no
// channels, and its ground is as without this section, bit for bit.
//
// Per cell, more:
//   link   river_link_byte (core/view3d.hpp) of its receiver and the drawn water values
//   bed    the level its river runs at: its drawn level if it is wet, else z + its lake depth
//          (a lake too shallow to be drawn)
//   Q      its drainage area times the source's discharge per area
//   F      min(floor width / (2 dx), floor_most_half_width), half its valley's floor in cells
//   g      min(sediment / gravel_full_m, 1)
// F and g are 0 in a world without floors.
// A cell c has a CHANNEL PIECE if its link has the source bit, its area is at least
// channel_least_area_m2 and its receiver r is dry. The piece runs on THE RIVER LINE's of c
// (core/view3d.hpp), in its river_line_parts parts. Along it, with rr the receiver of r:
//   h(t) = (1 - t)^2 h_from + 2 t (1 - t) h_bend + t^2 h_to
//          h_from = (bed c + bed r) / 2,   h_bend = bed r
//          h_to   = bed r where the piece ends at r's centre; bed rr where rr is wet (the bed
//                   reaches the water half a cell before its centre); else (bed r + bed rr) / 2
//   a    = min(river_true_half_width_cells(Q), river_max_half_width_cells), in cells
//   D    = channel_depth_m(Q), the DEPTH LAW of core/river_shape.hpp
// h never rises along a piece where bed c >= bed r >= bed rr, and pieces meet at one height.
// F(t) and g(t) run like h(t), with from = the mean of c and r, bend = r, and to = r's where the
// piece ends at r's centre or rr is wet, else the mean of r and rr.
//
// THE FLOOR lies to the left of the line by one half-width and to its right by another. Their
// sum is the floor's width, and their difference how far it lies to one side: a river that ran
// down the middle of its floor would look like a road. At each end of a part:
//   half  = max(F(t), a)
//   n     = 1.4 n1 + 0.42 n2, the noise of sim/noise.hpp with its gradients as they are, at
//           p = (u + 0.31) m, q = (v + 0.17) m with m = floor_wander_per_cell and twice that
//   wander_seed = splitmix64_mix(seed ^ 0x77616e6465725f5f)                ("wander__")
//   octave seed = splitmix64_mix(wander_seed + k SplitMix64::increment),   k = 1, 2
//   shift = clamp(floor_wander n, -1, 1) (half - a) clamp(floor_wander_ends - half, 0, 1),
//           0 where a = 0: without rain a side of width 0 would end in a step past the line's
//           end. With a little water it is a steep edge there, a few a wide
//   left  = half + shift,   right = half - shift
// Both are at least a, so the channel is always inside. The last factor ends the wandering where
// the cells themselves show the floor, from a half-width of floor_wander_ends cells on. n is of the
// place alone, so pieces meet with the same floor where their F and a are the same. It must change
// slowly: where one side widens quickly downstream, the wide stretch's round reach covers the
// narrow one, and the floor comes out wider than it is stored (docs/plans/s58-plan.md has the
// figures).
//
// THE WALL is the ground that rises beyond an edge. Beside a floor of half-width s it is
//   wall(s) = channel_reach + min(s - a, floor_wall_most)
// wide: channel_reach where the floor is no wider than the channel, more beside a wide floor, or
// every floor would lie between cliffs. Where it meets a steep side it still cuts a bluff.
//
// Along a part, h, left, right, g and the rise of the valley beside it go evenly from the one end
// to the other:
//   wall_m = the lower of G at the two points at right angles to the part, left + wall(left) to
//            its left and right + wall(right) to its right, at each end of the part
//   rise   = max(wall_m - h, 0)
// For a point, each part i has its nearest point, t_i along it, the distance d_i to that in
// cells, and
//   e_i  = max(d_i - a_i, 0)                      the distance beyond the channel's edge
//   sine = that of the angle from the part's direction to the direction from its nearest point to
//          the point, held to -1..1; 0 if the two are the same
//   own  = left where sine > 0, else right; left and right are those at t_i
//   s_i  = min(mix(right, left, (1 + sine) / 2), own / max(|sine|, 1e-9))
//   o_i  = max(d_i - s_i, 0)                      the distance beyond the floor's edge
// Beside a part sine is -1 or 1 and s_i is that side's half-width. Around a part's end it turns
// from the one side to the other, so there is no step. The second term keeps it within the
// straight continuation of the side's edge: with the first alone the ends of the parts up and
// down the river bulge out on the narrow side by an eighth of the floor's width. A sine that
// rounding left above 1 would make s_i less than a_i, hence held.
//
// THE MOVE, over the parts with o_i < wall(s_i), those that COUNT:
//   w_i    = ((s_i - a_i + wall(s_i)) / max(e_i, channel_least_distance) - 1)^2
//   H      = sum of w_i h_i(t_i) / sum of w_i           the bed beside the point
//   R      = sum of w_i rise_i(t_i) / sum of w_i
//   x      = the least o_i / wall(s_i),   f = (x^2 (3 - 2 x))^2
//   o      = the least o_i,   e = the least e_i
//   even   = H + R x (1 - f) + (G - H) f
//   N      = S - G                                      the octaves
//   kept   = mix(max(N, min(H - even, 0)), N, f)          N itself where N >= 0
//   moved  = even + kept max(smoothstep(min(o / channel_noise_reach, 1)),
//                            floor_noise smoothstep(min(e / channel_noise_reach, 1)))
// and moved = S where no part counts. w_i is taken from the channel's edge, so that a river's own
// bed decides its line on a floor that another river shares, and it is 0 where the part stops
// counting. On the floor (o = 0) the ground is the bed, with a little of the octaves. From its
// edge it rises evenly towards the valley's lower side, and it is the free ground from the wall's
// end on, with no step or crease there. G counts for little near the edge (f is 0.01
// at x = 0.2 and 0.25 at 0.5), since its valley's bottom lies beside the line wherever the line
// leaves the links. On a plain R is 0 and the ground is level with the bed, with no banks but
// the octaves' own. Without a floor s_i is a_i, o_i is e_i and the wall channel_reach, in every
// bit: keep the order of the operations.
// The octaves are whole again long before G is, or a smooth strip would follow every river.
// Near the channel they dig no hollow below the bed: what they take off ends at H there, and
// this limit goes with f, so that none is left where the ground is free.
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
// THE GRAVEL is the share of the gravel's colour (GRAVEL TINT, core/view3d.hpp) at a point, 0
// where no part counts:
//   share  = sum of w_i g_i(t_i) / sum of w_i
//   edge   = 1 - smoothstep(min(o / gravel_edge, 1))
//   across = min(the least e_i / max(s_i - a_i, 1e-9), 1)     0 at the channel, 1 at the
//                                                             floor's edge and beyond
//   n      = clamp(the first gravel_octaves octaves at the point / (gravel_full_noise dx), -1, 1)
//   fray   = 1 - smoothstep(clamp((across - gravel_patches n - (1 - gravel_fade))
//                                 / gravel_fade, 0, 1))
//   gravel = gravel_most share edge fray
// So it lies in patches, densest at the river and frayed towards the floor's edge: a floor in one
// tint looks paved. The octaves are the ground's own, as far as the level has them, so patches
// follow its bumps, and a flat plain of sediment has soft edges and no patches.
// Of a cell, for level 0 and up and what level -1 slides to, it is
//   gravel_most (1 - gravel_fade / 2) g min(floor width / dx, 1),   0 in a wet cell
// where 1 - gravel_fade / 2 is the mean of fray over a floor without noise, so that the two
// roughly agree over a map (on the default one the tiles have a fifth more, S58). Cell by cell they
// can differ where a floor reaches past its river's cell: the simulation gives its width to cells on
// both sides of the river alike (FLOOR CELLS, sim/floors.hpp), and the tiles draw it shifted to one
// side.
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
// THE SURFACE of level K < 0 is the ground above, with THE GRAVEL and the cells' mesh's sand and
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
// (a channel's wall is taken from G, which is of no level), the gravel on the place and the
// octaves. So a vertex has the same ground, depth, drawn level and gravel on every level below 0
// that has it, bit for bit, and a finer level moves the ground and the drawn level by at most
// detail_octave_bound.
// Level 0 shows the cells as points with flat triangles between, all cut along one diagonal.
//
// THE MEAN. A cell's height is not the mean of its ground, on any cell: a valley's bottom passes
// near its cells' heights and not below them, so a river cell's mean, with part of both valley
// sides in it, comes out higher, and a ridge's lower. Only the octaves have a mean of 0 over
// every cell. Curved pieces that kept the mean made a pit at every river cell of a valley along
// the diagonal and a saddle between two (docs/plans/s47c-plan.md has the figures).
//
// REPRODUCIBLE: the same build gives the same bits, on any number of threads and
// whatever box a point is asked in. Only +, -, *, /, std::sqrt and std::floor make the values,
// but for the slopes, which come from mesh_normal and so from std::hypot, a channel's width and
// depth, which come from std::pow, and a cell's stream, which comes from std::log: r, and with it
// the noise, the channels and the rounding near streams may differ in the last bits between maths
// libraries. Vertex positions are exact, so an octave is exactly 0 at its lattice points.
//
// NOT FROZEN while M4d is paused (S51 decides): no saved file depends on it, and no hash is pinned.

#include <cstdint>
#include <vector>

#include "core/math.hpp"
#include "core/view2d.hpp"
#include "detail/channels.hpp"
#include "detail/source.hpp"

namespace lm {

inline double mix(double a, double b, double t) { return a + t * (b - a); }
// From 0 at 0 to 1 at 1, level at both. x must be in 0..1.
inline double smooth_step(double x) { return x * x * (3.0 - 2.0 * x); }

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

// THE FLOW FACETS and THE ROUNDING. None has a source. The least area is also the default of
// [erosion] channel_area_m2, which the detail does not read.
inline constexpr double flow_full_cells = 5.0;         // cells' areas
inline constexpr double stream_least_area_m2 = 5e4;
inline constexpr double stream_full_area_m2 = 5e5;
inline constexpr double stream_reach = 0.7;            // cells
inline constexpr double round_most = 0.6;              // cells, below 1
inline constexpr double round_least = 1e-4;            // less would lose digits: the mean divides
                                                       // by its square

// The first level K with dx 2^K <= detail_finest_spacing_m, but none below
// detail_deepest_level; 0 if the cells are that fine already.
int detail_finest_level(double dx_m);

// The most that octave L <= -2 moves the ground, metres.
double detail_octave_bound(double dx_m, int octave_level);

// The ground at a point.
struct GroundPoint {
    double ground_m = 0.0;
    double level_m = 0.0;        // the drawn level, before exaggeration
    double water_depth_m = 0.0;  // the drawn water is where it is > 0; its size is made for
                                 // the shader (THE DRAWN SHORE), not the water's depth
    double sand = 0.0;           // share of the sediment tint, 0 to 1
    double gravel = 0.0;         // THE GRAVEL's share, 0 to 1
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
    double flow_facets(double u, double v) const {      // F of z
        return window_.flow_facets(window_.ground, u, v);
    }
    double rounding(double u, double v) const {         // h
        return window_.links.rounding(u, v);
    }
    double base(double u, double v) const {             // of z
        return window_.base(window_.ground, u, v);
    }
    double land_weight(double u, double v) const {      // w
        return window_.land_weight(u, v);
    }
    double smooth_ground(double u, double v) const {    // G
        return window_.smooth_ground(u, v);
    }
    double free_ground(double u, double v) const;       // S
    double channel_ground(double u, double v) const;    // C
    double gravel(double u, double v) const;            // THE GRAVEL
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
        double gravel;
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
    // C and THE GRAVEL from what the channels make of the point.
    double channel_ground(const ChannelPull& pull, double u, double v) const;
    double gravel(const ChannelPull& pull, double u, double v) const;
    double water_level(double u, double v) const;  // W, or infinity without a wet corner
    template <typename Gradient>
    static Octave make_octave(int per_cell, std::uint64_t seed, vec2 first, vec2 last,
                              Gradient gradient);
    static double octave_at(const Octave& octave, double u, double v);
    double with_octaves(double ground_m, double u, double v) const;
    void add_octave(int octave_level, std::uint64_t detail_seed, vec2 first, vec2 last);
    void add_shore_octaves(std::uint64_t seed, vec2 first, vec2 last);
    double moved(double s, double u, double v) const;  // s' where s is this

    double dx_m_;
    CellIndex first_cell_;  // of cells_
    int width_ = 0;
    std::vector<Cell> cells_;
    SourceWindow window_;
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
