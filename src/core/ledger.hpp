#pragma once

// Conservation bookkeeping: what a conserved quantity started with, what came
// in, what left and what is there at the end. The same unit goes in all four
// (m^3, kg, or a rate such as m^3/s for a steady state).
//
// The sums are compensated, since plain summation over millions of cells loses
// more than the residuals checked against them. This relies on IEEE double
// arithmetic as written: no -ffast-math, which may remove the compensation.

#include <algorithm>
#include <cmath>

namespace lm {

// Neumaier's (1974) variant of Kahan summation. It keeps the rounding error of
// each addition, whichever of the sum and the new term is the larger.
class CompensatedSum {
public:
    void add(double x) {
        const double next = sum_ + x;
        if (std::abs(sum_) >= std::abs(x)) {
            correction_ += (sum_ - next) + x;
        } else {
            correction_ += (x - next) + sum_;
        }
        sum_ = next;
    }

    double value() const { return sum_ + correction_; }

private:
    double sum_ = 0.0;
    double correction_ = 0.0;
};

struct Ledger {
    CompensatedSum storage_start;
    CompensatedSum inputs;
    CompensatedSum outputs;
    CompensatedSum storage_end;

    // What is unaccounted for: storage_start + inputs - outputs - storage_end.
    // 0 for a quantity that is exactly conserved; positive if some was lost.
    double residual() const {
        CompensatedSum sum;
        sum.add(storage_start.value());
        sum.add(inputs.value());
        sum.add(-outputs.value());
        sum.add(-storage_end.value());
        return sum.value();
    }

    // |residual()| divided by the largest of the four totals in size, or 0 if
    // all four are 0.
    double relative_residual() const {
        const double scale =
            std::max({std::abs(storage_start.value()), std::abs(inputs.value()),
                      std::abs(outputs.value()), std::abs(storage_end.value())});
        return scale == 0.0 ? 0.0 : std::abs(residual()) / scale;
    }
};

}  // namespace lm
