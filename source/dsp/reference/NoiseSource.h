// SPDX-License-Identifier: AGPL-3.0-only
// Copyright 2026 OCULUS Kick contributors.
#pragma once

#include <cstdint>

namespace kman2::reference::model {

// The noise source: two int32 generators s <- 3 s (wrapping), mixed 0.8 / 0.2.
// Every note starts from the same two states, so every hit carries the same noise.
struct NoiseSource {
    int32_t a = -75946208;
    int32_t b = -75946196;

    double next() {
        const double out = 0.8 * (static_cast<double>(a) / 2147483648.0) + 0.2 * (static_cast<double>(b) / 2147483648.0);
        a = static_cast<int32_t>(static_cast<uint32_t>(a) * 3u);
        b = static_cast<int32_t>(static_cast<uint32_t>(b) * 3u);
        return out;
    }
};

} // namespace kman2::reference::model
