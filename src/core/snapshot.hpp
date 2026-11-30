#pragma once

// The contents of a snapshot as plain data, so that lm_sim can fill one and
// lm_io can save it without either depending on the other.
//   lm::to_snapshot, lm::world_from_snapshot    sim/world.hpp
//   lm::write_snapshot, lm::read_snapshot       io/snapshot.hpp (file format)

#include <string>
#include <string_view>
#include <vector>

#include "core/field2d.hpp"
#include "core/rng.hpp"

namespace lm {

struct NamedField {
    std::string name;
    Field2D<double> data;
};

struct Snapshot {
    // The grid, shared by every field (see core/field2d.hpp).
    int nx = 0;
    int ny = 0;
    double dx_m = 0.0;
    double origin_x_m = 0.0;
    double origin_y_m = 0.0;

    double time_s = 0.0;  // simulation time, seconds
    Xoshiro256ss::State rng_state{};

    // Records only: loading restores state from the values above and the
    // fields, and never re-parses config_text.
    std::string program_version;
    std::string config_text;

    std::vector<NamedField> fields;  // names are unique; order is kept

    // The field with this name, or nullptr.
    const Field2D<double>* find(std::string_view name) const {
        for (const NamedField& field : fields) {
            if (field.name == name) {
                return &field.data;
            }
        }
        return nullptr;
    }
};

}  // namespace lm
