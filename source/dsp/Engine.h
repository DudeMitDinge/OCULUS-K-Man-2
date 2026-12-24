// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Resample.h"
#include "reference/DriveRate.h"
#include <cstdint>

namespace kman2 {

struct Event {
    std::size_t offset;
    int note;
    int velocity; // zero is note-off, nonzero plays the configured dB levels
};

// Single audio thread. Construction, prepare and sample decoding are offline.
// All processing is bounded, with no locks or allocations in the render path.
class Engine {
public:
    static constexpr int maxVoices = 32;
    explicit Engine(double rate = clockHz);
    void prepare(double rate);
    void reset() noexcept;
    bool setPatch(const Patch& p) noexcept;
    bool setMix(const Mix& m) noexcept;
    const Patch& patch() const noexcept { return patch_; }
    double rate() const noexcept { return rate_; }
    bool idle() const noexcept { return active_ == 0 && residual_ == 0; }
    // Per-hit scale is for offline calibration to existing recordings.
    // Regular note events always use unity.
    void trigger(int note, float scale = 1.0f) noexcept;
    void noteOff(int note) noexcept;
    // Events must be ordered within this block. An invalid list produces
    // silence and leaves all state untouched. Mono output, width is one sample.
    bool process(std::span<float> output, std::span<const Event> events = {}) noexcept;
private:
    struct Voice {
        Body body;
        ClockReader reader;
        std::span<const float> click;
        std::size_t age = 0;
        int note = -1;
        double scale = 1, release = 1;
        bool releasing = false, dryDone = false;
    };
    struct Levels { double sine, noise, click, drive, wet; };
    Patch patch_ = Patch::kick3();
    std::array<Voice, maxVoices> voices_{};
    Sinc interpolator_;
    reference::DriveRate drive_;
    double rate_ = clockHz, release_ = 0, smooth_ = 0, fadeStep_ = 0;
    Levels current_{}, target_{};
    int active_ = 0, mode_ = 2, residual_ = 0;
    float sample() noexcept;
    void updateMix() noexcept;
};
} // namespace kman2
