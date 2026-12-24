// SPDX-License-Identifier: AGPL-3.0-only
// Adapted reference arithmetic. Copyright 2026 OCULUS Kick contributors.
#include "Body.h"
#include "reference/NoiseGainTable.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace kman2 {
namespace {
constexpr double twoPi = 2.0 * 3.14159;  // reference oscillator convention
constexpr double decayExponent = 5.7857;

double compensation(double hz, double q, bool low) noexcept {
    const auto& table = reference::model::kNoiseGainTable;
    const auto gain = [=](const auto& e) { return low ? e.gLP : e.a + e.b * q; };
    const auto freq = [](int i) {
        const double x = i / 127.0;
        return 10.0 + 9990.0 * x * x * x;
    };
    if (hz <= 10.0) return gain(table.front());
    if (hz >= 10000.0) return gain(table.back());
    const int left = std::clamp(static_cast<int>(127 * std::cbrt((hz - 10.0) / 9990.0)), 0, 126);
    const auto& a = table[left];
    const auto& b = table[left + 1];
    const double t = std::log(hz / freq(left)) / std::log(freq(left + 1) / freq(left));
    const auto interp = [t](double x, double y) {
        return std::exp(std::log(x) + t * (std::log(y) - std::log(x)));
    };
    return low ? interp(a.gLP, b.gLP) : interp(a.a, b.a) + q * interp(a.b, b.b);
}

reference::model::BiquadCoefs coefficients(const Noise& p) noexcept {
    const double w = (2 * std::numbers::pi / clockHz) * p.frequencyHz;
    const double c = std::cos(w);
    const double q = p.filter == Filter::bandpass ? 0.2 + 16 * p.resonance * p.resonance
        : std::min((1 + 16 * p.resonance) / std::sqrt(2.0), 1.0 + 8.0 * p.resonance);
    const double alpha = std::sin(w) / (2 * q);
    const double a = 1.0 + alpha;
    const bool low = p.filter == Filter::lowpass;
    double b0, b1, b2;
    if (p.filter == Filter::bandpass) {
        b0 = alpha * compensation(p.frequencyHz, q, false);
        b1 = 0;
        b2 = -b0;
    } else {
        const double g = low ? compensation(p.frequencyHz, q, true) / (1.0 + 1.6 * p.resonance) : 1.0;
        b0 = b2 = (low ? 1 - c : 1 + c) * 0.5 * g;
        b1 = low ? 2 * b0 : -2 * b0;
    }
    return {b0 / a, b1 / a, b2 / a, -2 * c / a, (1.0 - alpha) / a};
}
}

void Body::start(const Patch& p, int note) noexcept {
    pitch_ = p.pitch;
    pitch_.nodes[pitch_.count - 1].value = p.endHz(note);
    amp_ = p.amp;
    pitchSegment_ = ampSegment_ = 0;
    sweepMs_ = p.sweepMs;
    sweepTicks_ = sweepMs_ * clockHz / 1000.0;
    ampTicks_ = std::floor(sweepTicks_) + 1.0;
    const double total = (p.sweepMs + p.tailMs) * clockHz / 1000.0;
    index_ = 0;
    end_ = static_cast<int>(std::ceil(total));
    fadeEnd_ = static_cast<int>(std::floor(total));
    const int length = std::clamp(static_cast<int>(total * p.decay), std::min(300, fadeEnd_), fadeEnd_);
    fadeStart_ = fadeEnd_ - length;
    phase_ = 0;
    shape_ = p.shape;
    linear_ = exponential_ = 1.0f;
    linearStep_ = static_cast<float>(1.0 / length);
    expFactor_ = static_cast<float>(std::exp(-decayExponent / length));
    fadeFloor_ = std::exp(-decayExponent);

    main_ = p.noise.mainEnvelope;
    noiseAlive_ = true;
    random_.reset(p.noise.type);
    noiseGain_ = 1.0f;
    // The old time control was calibrated in ticks per ms at 48 kHz, even
    // when the session ran at 44.1. Preserve that sound on the reference clock.
    noiseFactor_ = static_cast<float>(std::exp(-6.2975 / (p.noise.timeMs * 48.0)));
    filtered_ = p.noise.filter != Filter::off;
    if (filtered_) {
        auto noise = p.noise;
        if (noise.follow)
            noise.frequencyHz = std::clamp(noise.frequencyHz * std::exp2((note-p.rootNote)/12.0), 10.0, 20000.0);
        filter_.set(coefficients(noise));
    }
    filter_.reset();
}

Frame Body::next() noexcept {
    Frame out;
    if (finished()) return out;
    double window = 0;
    if (index_ < end_) {
        window = 1.0;
        if (index_ >= fadeStart_) {
            window = (1.0 - shape_) * linear_ +
                shape_ * (exponential_ - (1.0 - linear_) * fadeFloor_);
            linear_ -= linearStep_;
            exponential_ *= expFactor_;
        }
        const double amp = amp_.evaluate(index_ < sweepTicks_ ? index_ / ampTicks_ : 1.0,
                                         sweepMs_, ampSegment_);
        out.sine = std::sin(twoPi * phase_) * (window * amp);
        const double hz = pitch_.evaluate(index_ / sweepTicks_, sweepMs_, pitchSegment_);
        phase_ += static_cast<float>(hz / clockHz);
    }
    if (noiseAlive_) {
        if (main_ ? index_ >= end_ : (index_ >= fadeEnd_ && noiseGain_ < fadeFloor_)) {
            noiseAlive_ = false;
        } else {
            const double n = random_.next();
            out.noise = (filtered_ ? filter_.process(n) : n) * (main_ ? window : noiseGain_);
            noiseGain_ *= noiseFactor_;
        }
    }
    ++index_;
    return out;
}

Probe Body::inspect(const Patch& p, int note, double ms) noexcept {
    if (!p.valid() || note < 0 || note > 127 || !(ms >= 0 && ms < p.sweepMs + p.tailMs)) return {};
    Body body;
    body.start(p, note);
    const double tick = ms * clockHz / 1000.0;
    while (body.index_ < static_cast<int>(tick)) body.next();
    const double before = body.phase_;
    body.next();
    const double cycles = std::lerp(before, static_cast<double>(body.phase_), tick - std::floor(tick));
    return {body.pitch_.at(ms, p.sweepMs),
            std::fmod(twoPi * cycles * 180.0 / std::numbers::pi, 360.0),
            body.amp_.at(ms, p.sweepMs)};
}
} // namespace kman2
