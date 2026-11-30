#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>

#include "core/field2d.hpp"

using lm::Field2D;

TEST_CASE("Field2D default-constructed is empty", "[field2d]") {
    Field2D<double> f;
    CHECK(f.empty());
    CHECK(f.size() == 0);
    CHECK(f.nx() == 0);
    CHECK(f.ny() == 0);
}

TEST_CASE("Field2D shape, fill and geometry", "[field2d]") {
    Field2D<float> f(4, 3, 25.0, 1000.0, -500.0, 7.5f);
    CHECK(f.nx() == 4);
    CHECK(f.ny() == 3);
    CHECK(f.size() == 12);
    CHECK(f.dx() == 25.0);
    CHECK(f.width_m() == 100.0);
    CHECK(f.height_m() == 75.0);
    for (float v : f.values()) {
        CHECK(v == 7.5f);
    }

    // Cell centres: origin + (index + 0.5) * dx. All exact in binary.
    CHECK(f.cell_x(0) == 1012.5);
    CHECK(f.cell_x(3) == 1087.5);
    CHECK(f.cell_y(0) == -487.5);
    CHECK(f.cell_y(2) == -437.5);
}

TEST_CASE("Field2D is row-major with i fastest", "[field2d]") {
    Field2D<int> f(5, 4, 1.0);
    CHECK(f.index(0, 0) == 0);
    CHECK(f.index(1, 0) == 1);
    CHECK(f.index(0, 1) == 5);
    CHECK(f.index(4, 3) == f.size() - 1);

    // Write through (i, j); read back in memory order.
    for (int j = 0; j < f.ny(); ++j) {
        for (int i = 0; i < f.nx(); ++i) {
            f(i, j) = 10 * j + i;
        }
    }
    const auto v = f.values();
    CHECK(v[0] == 0);
    CHECK(v[1] == 1);
    CHECK(v[5] == 10);
    CHECK(v[19] == 34);
    CHECK(f.at(4, 3) == 34);
}

TEST_CASE("Field2D::at checks bounds", "[field2d]") {
    Field2D<double> f(3, 2, 10.0);
    CHECK(f.in_bounds(0, 0));
    CHECK(f.in_bounds(2, 1));
    CHECK_FALSE(f.in_bounds(3, 0));
    CHECK_FALSE(f.in_bounds(0, 2));
    CHECK_FALSE(f.in_bounds(-1, 0));
    CHECK_FALSE(f.in_bounds(0, -1));

    CHECK_THROWS_AS(f.at(3, 0), std::out_of_range);
    CHECK_THROWS_AS(f.at(0, 2), std::out_of_range);
    CHECK_THROWS_AS(f.at(-1, 0), std::out_of_range);
    CHECK_THROWS_AS(f.at(0, -1), std::out_of_range);

    const Field2D<double>& cf = f;
    CHECK_THROWS_AS(cf.at(3, 0), std::out_of_range);
    CHECK_NOTHROW(cf.at(2, 1));
}

TEST_CASE("Field2D rejects invalid construction", "[field2d]") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(Field2D<double>(0, 4, 1.0), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, -1, 1.0), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, -1.0), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, nan), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, inf), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, 1.0, nan, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(Field2D<double>(4, 4, 1.0, 0.0, inf), std::invalid_argument);
}

TEST_CASE("Field2D::fill overwrites every value", "[field2d]") {
    Field2D<std::uint8_t> f(3, 3, 1.0);
    f(1, 1) = 9;
    f.fill(4);
    for (std::uint8_t v : f.values()) {
        CHECK(v == 4);
    }
}
