// SPDX-License-Identifier: AGPL-3.0-only
#include "Patch.h"
#include <algorithm>
#include <cmath>

namespace kman2 {
namespace {
bool between(double x, double lo, double hi) noexcept { return x >= lo && x <= hi; }
bool level(double db) noexcept { return db == silenceDb || between(db, -300.0, 24.0); }
}

double fromDb(double db) noexcept { return db == silenceDb ? 0.0 : std::pow(10.0, db / 20.0); }
double toDb(double gain) noexcept { return gain > 0.0 ? 20.0 * std::log10(gain) : silenceDb; }
double sweepBend(double curve) noexcept { return (36.0 + 1080.0 * curve) * clockHz / 48000.0; }

Curve::Curve(double first, double last, double bend) noexcept {
    nodes[0] = {0.0, first, bend};
    nodes[1] = {1.0, last};
}

bool Curve::valid(double sweep, double lo, double hi) const noexcept {
    if (!(sweep > 0.0) || !std::isfinite(sweep) || count < 2 || count > capacity ||
        nodes[0].locked || nodes[count - 1].locked ||
        nodes[0].time != 0.0 || nodes[count - 1].time != 1.0) return false;
    double last = -1.0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& p = nodes[i];
        const double t = p.fraction(sweep);
        if (!(t > last) || !between(p.value, lo, hi) || !between(p.bend, -0.99999, 100000.0) ||
            !between(p.logTime, 0.0, 10.0) ||
            (p.space == Point::Space::pitch && (p.value <= 0 || (i+1<count && nodes[i+1].value<=0))))
            return false;
        last = t;
    }
    return true;
}

double Curve::evaluate(double u, double sweep, std::size_t& i) const noexcept {
    if (u <= 0.0) return nodes[0].value;
    if (u >= 1.0) return nodes[count - 1].value;
    while (i + 2 < count && nodes[i + 1].fraction(sweep) <= u) ++i;
    const auto& a = nodes[i];
    const auto& b = nodes[i + 1];
    const double x = a.portion(u, b.fraction(sweep), sweep);
    if (a.space != Point::Space::original) {
        if (x == 0) return a.value;
        const bool pitch = a.space == Point::Space::pitch;
        const double l = pitch ? std::log2(a.value) : a.value;
        const double r = pitch ? std::log2(b.value) : b.value;
        const double depth = std::log1p(a.bend) * (pitch ? 1.0 : 0.25);
        const double y = l + (r-l)*x + 4.0*x*(1.0-x)*depth;
        return pitch ? std::clamp(std::exp2(y), 1.0, 20000.0)
                     : std::clamp(y, 0.0, 1.9952623149688795);
    }
    if (a.bend == 0.0) return a.value + (b.value - a.value) * x;
    return b.value + (a.value - b.value) * (1.0 - x) / (1.0 + a.bend * x);
}

double Curve::at(double ms, double sweep) const noexcept {
    std::size_t i = 0;
    return evaluate(ms / sweep, sweep, i);
}

bool Curve::insert(double ms, double sweep) noexcept {
    if (count >= capacity || !(ms > 0.0 && ms < sweep) || !valid(sweep, 0.0, 1.0e6)) return false;
    const double u = ms / sweep;
    std::size_t i = 0;
    const double value = evaluate(u, sweep, i);
    const double start = nodes[i].fraction(sweep), end = nodes[i + 1].fraction(sweep);
    if (!(u > start && u < end)) return false;
    const double q = nodes[i].portion(u, end, sweep);
    const double k = nodes[i].bend;
    for (std::size_t j = count; j > i + 1; --j) nodes[j] = nodes[j - 1];
    if (nodes[i].space == Point::Space::original) {
        nodes[i].bend = k * q;
        nodes[i + 1] = {u, value, k * (1.0 - q) / (1.0 + k * q)};
    } else {
        nodes[i].bend = std::expm1(std::log1p(k) * q * q);
        nodes[i + 1] = {u, value, std::expm1(std::log1p(k) * (1-q) * (1-q)),
                        false, nodes[i].space, nodes[i].logTime};
    }
    ++count;
    return true;
}

bool Curve::erase(std::size_t i, double sweep) noexcept {
    if (count < 3 || count > capacity || i == 0 || i >= count - 1) return false;
    // Inverse of insert when neither half was changed.
    const double left = nodes[i - 1].bend;
    if (nodes[i-1].space == Point::Space::original && nodes[i].space == Point::Space::original) {
        nodes[i - 1].bend = std::clamp(left + (1.0 + left) * nodes[i].bend, -0.99999, 100000.0);
    } else if (nodes[i-1].space == nodes[i].space && nodes[i-1].logTime == nodes[i].logTime) {
        const double q = nodes[i-1].portion(nodes[i].fraction(sweep), nodes[i+1].fraction(sweep), sweep);
        if (q > 0 && q < 1)
            nodes[i-1].bend = std::clamp(std::expm1(std::log1p(left) / (q*q)), -0.99999, 100000.0);
    }
    for (std::size_t j = i; j + 1 < count; ++j) nodes[j] = nodes[j + 1];
    --count;
    return true;
}

bool Curve::lock(std::size_t i, bool enabled, double sweep) noexcept {
    if (!valid(sweep, 0.0, 1.0e6) || i == 0 || i >= count - 1) return false;
    auto& p = nodes[i];
    p.time = enabled ? p.ms(sweep) : p.fraction(sweep);
    p.locked = enabled;
    return true;
}

bool Mix::valid() const noexcept {
    return level(synthDb) && level(noiseDb) && level(clickDb) && between(drive, 0.0, 1.0) &&
        (oversampling == 1 || oversampling == 2 || oversampling == 4 || oversampling == 8);
}

bool Patch::valid() const noexcept {
    return between(sweepMs, 1.0, 5000.0) && between(tailMs, 0.0, 5000.0) &&
        between(decay, 0.0, 1.0) && between(shape, 0.0, 1.0) &&
        pitch.valid(sweepMs, 1.0, 20000.0) && amp.valid(sweepMs, 0.0, 4.0) &&
        between(noise.timeMs, 0.1, 5000.0) && between(noise.frequencyHz, 1.0, 20000.0) &&
        between(noise.resonance, 0.0, 1.0) && noise.filter >= Filter::off &&
        noise.filter <= Filter::bandpass && noise.type >= NoiseType::classic &&
        noise.type <= NoiseType::blue && rootNote >= 0 && rootNote <= 127 && mix.valid();
}

bool Patch::setSweep(double ms) noexcept {
    const double old = sweepMs;
    sweepMs = ms;
    if (valid()) return true;
    sweepMs = old;
    return false;
}

double Patch::endHz(int note) const noexcept {
    const double hz = pitch.nodes[pitch.count - 1].value;
    return keytracking ? std::clamp(hz * std::exp2((note - rootNote) / 12.0), 1.0, 20000.0) : hz;
}

Patch Patch::kick3() noexcept {
    // Measured control conversions for 09_KICK3.okick.
    // Quantize only the imported values, never subsequently edited points.
    Patch p;
    p.sweepMs = 124.8f;
    p.decay = 0.1859799713876967f;
    const float k = 36.0f + 1080.0f * 0.15699999034404755f;
    p.pitch = Curve(7400.0, 29.13523509488062f, k * clockHz / 48000.0);
    p.amp.count = 5;
    p.amp.nodes[0] = {0.0, 0.7136363636363636f};
    p.amp.nodes[1] = {0.003948086137332907, 0.5954545454545455f};
    p.amp.nodes[2] = {0.04000469678166574, 1.0};
    p.amp.nodes[3] = {0.3920274450035327, 1.0};
    p.amp.nodes[4] = {1.0, 0.0};
    const float n = 0.08605372160673141f;
    p.mix.synthDb = toDb(0.3981071705534972f);
    p.mix.noiseDb = toDb(4.0 * n * n);
    p.noise.timeMs = 10.0f + 740.0f * static_cast<float>((24.98347006738186 - 10.0) / 740.0);
    p.noise.frequencyHz = 10.0 + 9990.0 * std::pow(48.0 / 127.0, 3.0);
    return p;
}
} // namespace kman2
