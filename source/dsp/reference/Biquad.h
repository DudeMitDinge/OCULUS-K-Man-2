// SPDX-License-Identifier: AGPL-3.0-only
// Copyright 2026 OCULUS Kick contributors.
#pragma once

namespace kman2::reference::model {

struct BiquadCoefs {
    double b0, b1, b2, a1, a2; // a0 = 1
};

// Direct form I, double precision.
struct Biquad {
    void set(const BiquadCoefs& c) { c_ = c; }
    void reset() { x1_ = x2_ = y1_ = y2_ = 0.0; }
    double process(double x) {
        const double v = c_.b0 * x + c_.b1 * x1_ + c_.b2 * x2_ - c_.a1 * y1_ - c_.a2 * y2_;
        x2_ = x1_;
        x1_ = x;
        y2_ = y1_;
        y1_ = v;
        return v;
    }

private:
    BiquadCoefs c_{1.0, 0.0, 0.0, 0.0, 0.0};
    double x1_ = 0.0, x2_ = 0.0, y1_ = 0.0, y2_ = 0.0;
};

} // namespace kman2::reference::model
