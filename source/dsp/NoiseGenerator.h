// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Patch.h"
#include "reference/NoiseSource.h"
#include <cstdint>

namespace kman2 {

// Before the user filter and the common envelope. All states are per hit.
// The original two generators remain an independent, bit-exact path.
class NoiseGenerator {
    struct Stage { double pole, zero, initial; };
    struct Color { int count; double gain; Stage stages[8]; };
    struct Bank { std::uint32_t seed; Color colors[4]; };
    static constexpr Bank bank =
#include "NoiseDesign.inc"
    ;
    reference::model::NoiseSource classic_;
    std::uint32_t state_ = bank.seed;
    const Color* color_ = nullptr;
    double history_[8]{};
public:
    void reset(NoiseType type) noexcept {
        classic_ = {};
        state_ = bank.seed;
        color_ = nullptr;
        if (type < NoiseType::white || type > NoiseType::blue) return;
        color_ = &bank.colors[static_cast<int>(type)-1];
        // Steady-state initial conditions avoid a startup fade on short hits.
        for (int i=0; i<color_->count; ++i) history_[i] = color_->stages[i].initial;
    }

    double next() noexcept {
        if (!color_) return classic_.next();
        // xorshift32. All four colors use the same underlying sequence.
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        double x = static_cast<std::int32_t>(state_) / 2147483648.0;
        for (int i=0; i<color_->count; ++i) {
            const auto& stage = color_->stages[i];
            const double y = x + history_[i];
            history_[i] = stage.pole*y - stage.zero*x;
            x = y;
        }
        return x * color_->gain;
    }
};
} // namespace kman2
