#include "report.hpp"

#include <iomanip>
#include <iostream>

namespace lmcli {

bool water_balances(const lm::Drainage& drainage) {
    return drainage.water.relative_residual() <= water_tolerance;
}

void add_water_fields(lm::Snapshot& snapshot, const lm::DepressionFill& fill,
                      const lm::FlowRouting& flow, const lm::Drainage& drainage, bool routing) {
    lm::add_drainage_fields(snapshot, drainage);
    lm::add_lake_depth_field(snapshot, fill);
    if (routing) {
        lm::add_routing_fields(snapshot, fill, flow);
    }
}

void print_timings(const std::vector<lm::Timing>& timings) {
    std::cout << std::fixed << std::setprecision(3);
    for (const lm::Timing& timing : timings) {
        std::cout << "  " << std::left << std::setw(10) << timing.name << std::right
                  << timing.seconds << '\n';
    }
}

}  // namespace lmcli
