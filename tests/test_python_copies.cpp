// Constants the Python scripts repeat from the C++, read from the scripts'
// text. check_step.py compares what its runs reach, but no run reaches the
// iteration and sweep limits, and nothing else compares the studies' values.

#include <fstream>
#include <regex>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "core/river_shape.hpp"
#include "core/units.hpp"
#include "core/view3d.hpp"
#include "io/snapshot.hpp"
#include "sim/deltas.hpp"
#include "sim/erosion.hpp"
#include "sim/floors.hpp"
#include "sim/flow.hpp"
#include "sim/gravel.hpp"
#include "sim/lakes.hpp"
#include "sim/landslides.hpp"
#include "sim/marshes.hpp"

namespace {

// The number of the line "NAME = number" at the left margin of tools/python/<file>.
double python_constant(const std::string& file, const std::string& name) {
    const std::string path = LM_SOURCE_DIR "/tools/python/" + file;
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("cannot read " + path);
    }
    const std::regex assignment(name + R"( = ([0-9][0-9_.eE+-]*)\s*(#.*)?)");
    for (std::string line; std::getline(in, line);) {
        std::smatch found;
        if (std::regex_match(line, found, assignment)) {
            std::string number = found[1].str();
            std::erase(number, '_');
            return std::stod(number);
        }
    }
    throw std::runtime_error("no constant " + name + " in " + path);
}

}  // namespace

TEST_CASE("the Python checks' constants are the C++ ones") {
    const std::string routing = "check_routing.py";
    CHECK(python_constant(routing, "EPSILON_M") == lm::routing_epsilon_m);

    CHECK(python_constant("step_case.py", "LEAST_SEA_RISE_M") == lm::least_sea_rise_m);

    const std::string erosion = "step_erosion.py";
    CHECK(python_constant(erosion, "NEWTON_TOLERANCE") == lm::newton_tolerance);
    CHECK(python_constant(erosion, "NEWTON_MAX_ITERATIONS") == lm::newton_max_iterations);
    CHECK(python_constant(erosion, "DEPOSITION_TOLERANCE") == lm::deposition_tolerance);
    CHECK(python_constant(erosion, "DEPOSITION_FLOOR_SPACINGS") == lm::deposition_floor_spacings);
    CHECK(python_constant(erosion, "MAX_DEPOSITION_PASSES") == lm::max_deposition_passes);
    CHECK(python_constant(erosion, "SWING_LIMIT") == lm::swing_limit);
    CHECK(python_constant(erosion, "FULL_COVER_M") == lm::full_cover_m);
    CHECK(python_constant(erosion, "MAX_LAYER_BINS") == lm::max_layer_bins);
    CHECK(python_constant(erosion, "MIN_GRAVEL_SCALE_M") == lm::min_gravel_scale_m);
    CHECK(python_constant(erosion, "GRAVEL_TOLERANCE") == lm::gravel_tolerance);
    CHECK(python_constant(erosion, "GRAVEL_NEWTON_ITERATIONS") == lm::gravel_newton_iterations);
    CHECK(python_constant(erosion, "FULL_EXPONENT") == lm::full_exponent);

    CHECK(python_constant("step_fills.py", "EXIT_NUDGE_ULPS") == lm::exit_nudge_ulps);
    CHECK(python_constant("step_fills.py", "MIN_DELTA_SLOPE") == lm::min_delta_slope);
    CHECK(python_constant("step_fills.py", "MARSH_HEIGHT_M") == lm::marsh_height_m);
    CHECK(python_constant("step_fills.py", "MARSH_LEAST_SEDIMENT_M") ==
          lm::marsh_least_sediment_m);

    const std::string floors = "step_floors.py";
    CHECK(python_constant(floors, "RIVER_WIDTH_COEFFICIENT_M") == lm::river_width_coefficient_m);
    CHECK(python_constant(floors, "RIVER_WIDTH_EXPONENT") == lm::river_width_exponent);
    CHECK(python_constant(floors, "CHANNEL_DEPTH_COEFFICIENT_M") ==
          lm::channel_depth_coefficient_m);
    CHECK(python_constant(floors, "CHANNEL_DEPTH_EXPONENT") == lm::channel_depth_exponent);
    CHECK(python_constant(floors, "CHANNEL_MOST_DEPTH_M") == lm::channel_most_depth_m);
    CHECK(python_constant(floors, "FLOOR_LEAST_AREA_M2") == lm::floor_least_area_m2);
    CHECK(python_constant(floors, "FLOOR_BANKFULL_FACTOR") == lm::floor_bankfull_factor);
    CHECK(python_constant(floors, "FLOOR_WALL_DISTANCE_M") == lm::floor_wall_distance_m);
    CHECK(python_constant(floors, "FLOOR_MEAN_YR") == lm::floor_mean_yr);
    CHECK(python_constant(floors, "FLOOR_LEAST_CUT_M_PER_YR") == lm::floor_least_cut_m_per_yr);

    const std::string landslides = "step_landslides.py";
    CHECK(python_constant(landslides, "MAX_LANDSLIDE_SWEEPS") == lm::max_landslide_sweeps);
    CHECK(python_constant(landslides, "LANDSLIDE_TOLERANCE_M") == lm::landslide_tolerance_m);
    CHECK(python_constant(landslides, "LANDSLIDE_TRACE_M") == lm::landslide_trace_m);
}

TEST_CASE("the Python reader's and studies' constants are the C++ ones") {
    CHECK(python_constant("lmio.py", "_SNAPSHOT_VERSION") == lm::snapshot_format_version);
    CHECK(python_constant("lmio.py", "SECONDS_PER_YEAR") == lm::seconds_per_year);
    CHECK(python_constant("landform.py", "DRAWN_DEPTH_M") == lm::min_drawn_depth_m);
    const std::string valleys = "landform_valleys.py";
    CHECK(python_constant(valleys, "RIVER_WIDTH_COEFFICIENT_M") == lm::river_width_coefficient_m);
    CHECK(python_constant(valleys, "RIVER_WIDTH_EXPONENT") == lm::river_width_exponent);
}
