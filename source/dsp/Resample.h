// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Body.h"
#include <vector>

namespace kman2 {

// A symmetric, normalized interpolation kernel. For synthesized material we
// can generate future ticks on demand instead of delaying the MIDI onset.
class Sinc {
public:
    static constexpr int radius = 32, phases = 1024;
    using Row = std::array<double, radius * 2>;
    void prepare(double outputPerInput);
    const Row& row(double fraction) const noexcept {
        return rows_[static_cast<std::size_t>(fraction * phases + 0.5)];
    }
private:
    std::vector<Row> rows_;
};

class ClockReader {
public:
    void start() noexcept { cursor_ = 0; history_.fill({}); }
    Frame next(Body& body, const Sinc& sinc, double position) noexcept;
    bool drained(const Body& body) const noexcept { return cursor_ >= body.position() + Sinc::radius * 2; }
private:
    std::array<Frame, Sinc::radius * 2> history_{};
    int cursor_ = 0;
};

struct ClickOptions {
    double startMs = 0, offsetMs = 0, lengthMs = 0, semitones = 0;
    bool invert = false;
};

// Non-realtime. Converts one immutable, already decoded mono sample.
// lengthMs = 0 keeps the rest of the source. Offset is on the output timeline.
std::vector<float> prepareClick(std::span<const float> input, double inputRate,
                                double rate, ClickOptions options = {});
} // namespace kman2
