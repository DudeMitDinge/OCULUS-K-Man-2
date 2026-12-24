// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace kman2 {

constexpr double clockHz = 44100.0;
constexpr double silenceDb = -std::numeric_limits<double>::infinity();
double fromDb(double db) noexcept;
double toDb(double gain) noexcept;
double sweepBend(double curve) noexcept;

// A point stores a fraction of Sweep or an absolute time in ms. Bend belongs
// to the segment starting here. Values are Hz for pitch and linear gain for amp.
struct Point {
    double time = 0.0, value = 0.0, bend = 0.0;
    bool locked = false;
    // Keep the drawing axes with each free segment. View changes must be silent.
    enum class Space : unsigned char { original, pitch, gain };
    Space space = Space::original;
    double logTime = 0.0;
    double fraction(double sweepMs) const noexcept { return locked ? time / sweepMs : time; }
    double ms(double sweepMs) const noexcept { return locked ? time : time * sweepMs; }
    double portion(double u, double end, double sweepMs) const noexcept {
        const double a = fraction(sweepMs);
        if (space != Space::original && logTime > 0.0)
            return std::log1p((u - a) / (a + logTime)) / std::log1p((end - a) / (a + logTime));
        return (u - a) / (end - a);
    }
};

struct Curve {
    static constexpr std::size_t capacity = 32;
    std::array<Point, capacity> nodes{};
    std::size_t count = 2;

    Curve(double first, double last, double bend = 0.0) noexcept;
    bool valid(double sweepMs, double minValue, double maxValue) const noexcept;
    double at(double ms, double sweepMs) const noexcept;
    double evaluate(double fraction, double sweepMs, std::size_t& segment) const noexcept;
    // Splitting the rational segment reparametrizes both halves, preserving its shape.
    bool insert(double ms, double sweepMs) noexcept;
    bool lock(std::size_t index, bool enabled, double sweepMs) noexcept;
    bool erase(std::size_t index, double sweepMs = 1.0) noexcept;
};

enum class Filter { off, lowpass, highpass, bandpass };
enum class NoiseType { classic, white, pink, brown, blue };
struct Noise {
    double timeMs = 25.0, frequencyHz = 2000.0, resonance = 0.0;
    Filter filter = Filter::off;
    bool mainEnvelope = false, follow = false;
    NoiseType type = NoiseType::classic;
};

struct Mix {
    double synthDb = -8.0, noiseDb = silenceDb, clickDb = 0.0;
    double drive = 0.0;
    int oversampling = 4;
    bool valid() const noexcept;
};

struct Patch {
    double sweepMs = 125.0, tailMs = 15.0;
    double decay = 0.2, shape = 0.0;
    Curve pitch{7400.0, 29.0, sweepBend(0.157)};
    Curve amp{1.0, 1.0};
    Noise noise;
    Mix mix;
    bool keytracking = false, polyphony = false, midiStop = false;
    int rootNote = 60;
    // Immutable mono data already prepared at the host rate. Its owner must
    // retain it while the patch or any previously triggered voice uses it.
    std::span<const float> click{};

    static Patch kick3() noexcept;
    bool valid() const noexcept;
    bool setSweep(double ms) noexcept;
    double endHz(int note) const noexcept;
};
} // namespace kman2
