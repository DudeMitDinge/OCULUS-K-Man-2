// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Patch.h"
#include "reference/Biquad.h"
#include "NoiseGenerator.h"

namespace kman2 {
struct Frame {
    double sine = 0.0, noise = 0.0;
};

struct Probe {
    double hz = 0.0, phaseDegrees = 0.0, ampGain = 0.0;
};

// Reference clock for the pitched voice and the deterministic noise. The
// audio device clock is separate. All state belongs to this single hit.
class Body {
public:
    void start(const Patch& patch, int note) noexcept;
    Frame next() noexcept;
    bool finished() const noexcept { return index_ >= end_ && !noiseAlive_; }
    int position() const noexcept { return index_; }
    static Probe inspect(const Patch& patch, int note, double ms) noexcept; // offline
private:
    Curve pitch_{0,0}, amp_{0,0};
    std::size_t pitchSegment_ = 0, ampSegment_ = 0;
    double sweepMs_ = 0, sweepTicks_ = 0, ampTicks_ = 0, shape_ = 0;
    int index_ = 0, end_ = 0, fadeStart_ = 0, fadeEnd_ = 0;
    float phase_ = 0, linear_ = 1, exponential_ = 1, linearStep_ = 0, expFactor_ = 0;
    double fadeFloor_ = 0;
    bool main_ = false, noiseAlive_ = false, filtered_ = false;
    float noiseGain_ = 1, noiseFactor_ = 0;
    NoiseGenerator random_;
    reference::model::Biquad filter_;
};
} // namespace kman2
