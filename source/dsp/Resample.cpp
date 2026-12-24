// SPDX-License-Identifier: AGPL-3.0-only
#include "Resample.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace kman2 {

void Sinc::prepare(double ratio) {
    rows_.resize(phases + 1);
    const double cutoff = ratio < 1.0 ? ratio * 0.94 : 1.0;
    for (int p = 0; p <= phases; ++p) {
        auto& weights = rows_[p];
        double sum = 0;
        for (int j = 0; j < 2 * radius; ++j) {
            const double r = (j - radius + 1) - static_cast<double>(p) / phases;
            const double a = std::numbers::pi * r;
            const double window = 0.42 + 0.5 * std::cos(a / radius) + 0.08 * std::cos(2 * a / radius);
            const double sinc = r == 0 ? cutoff : std::sin(a * cutoff) / a;
            weights[j] = window * sinc;
            sum += weights[j];
        }
        for (auto& w : weights) w /= sum;
        if (cutoff == 1 && (p == 0 || p == phases)) {
            weights.fill(0);
            weights[radius - 1 + (p == phases)] = 1.0;
        }
    }
}

Frame ClockReader::next(Body& body, const Sinc& sinc, double position) noexcept {
    const int base = static_cast<int>(position);
    constexpr int size = 2 * Sinc::radius;
    while (cursor_ <= base + Sinc::radius) {
        history_[cursor_ % size] = body.next();
        ++cursor_;
    }
    const auto& weights = sinc.row(position - base);
    Frame result;
    for (int i = 0; i < size; ++i) {
        const auto& frame = history_[(cursor_ + i) % size];
        result.sine += weights[i] * frame.sine;
        result.noise += weights[i] * frame.noise;
    }
    return result;
}

std::vector<float> prepareClick(std::span<const float> input, double inputRate,
                                double rate, ClickOptions opt) {
    if (!(inputRate >= 8000 && inputRate <= 384000 && rate >= 32000 && rate <= 384000 &&
          opt.startMs >= 0 && opt.startMs <= 60000 && opt.lengthMs >= 0 && opt.lengthMs <= 60000 &&
          std::abs(opt.offsetMs) <= 10000 && std::abs(opt.semitones) <= 36))
        throw std::invalid_argument("Invalid click parameters");
    const double begin = opt.startMs * inputRate / 1000.0;
    const double end = opt.lengthMs == 0 ? static_cast<double>(input.size()) :
        std::min(static_cast<double>(input.size()), begin + opt.lengthMs * inputRate / 1000.0);
    const double step = (inputRate / rate) * std::exp2(opt.semitones / 12.0);
    const double offset = opt.offsetMs * rate / 1000.0;
    const double length = std::ceil((end - begin) / step + offset);
    if (end <= begin || length <= 0) return {};
    if (length > rate * 60) throw std::length_error("Click exceeds one minute");
    Sinc kernel;
    kernel.prepare(1 / step);
    std::vector<float> out(static_cast<std::size_t>(length));
    for (std::size_t i = 0; i < out.size(); ++i) {
        // The first impulse can straddle two frames (e.g. 11.025 at 44.1 kHz).
        // Keep its leading sample and reject earlier frames.
        if (static_cast<double>(i) < std::floor(offset)) continue;
        const double x = begin + (static_cast<double>(i) - offset) * step;
        const int base = static_cast<int>(std::floor(x));
        const auto& weights = kernel.row(x - base);
        double value = 0.0;
        for (int j = 0; j < 2 * Sinc::radius; ++j) {
            const int index = base - Sinc::radius + 1 + j;
            if (index >= std::floor(begin) && index < end && std::isfinite(input[index]))
                value += weights[j] * input[index];
        }
        out[i] = static_cast<float>(opt.invert ? -value : value);
    }
    return out;
}
} // namespace kman2
