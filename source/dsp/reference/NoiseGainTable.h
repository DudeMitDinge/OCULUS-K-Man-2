// SPDX-License-Identifier: AGPL-3.0-only
// Copyright 2026 OCULUS Kick contributors.
#pragma once

#include <array>

namespace kman2::reference::model {

struct NoiseGainEntry {
    int k;      // frequency index 0...127
    double gLP; // low pass gain
    double a;   // band pass gain = a + b * Q
    double b;
};

extern const std::array<NoiseGainEntry, 128> kNoiseGainTable;

} // namespace kman2::reference::model
