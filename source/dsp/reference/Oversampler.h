// SPDX-License-Identifier: AGPL-3.0-only
// Copyright 2026 OCULUS Kick contributors.
#pragma once

#include <array>
#include <cstddef>

namespace kman2::reference {

namespace detail {

// Polyphase IIR halfband (two allpass paths), 10 coefficients, transition width 0.02 * fs,
// stopband -102 dB. Designed and verified with tools/design_halfband.py.
inline constexpr std::array<double, 10> kHalfbandCoefs = {
    0.038198144521241255, 0.14184841446681049, 0.28432674923434886, 0.43650058144942716,
    0.577049051804713,    0.6955241005123943,  0.790200596391607,   0.8644657999046814,
    0.9239959278773665,   0.9752865613764005,
};
inline constexpr size_t kPathLen = kHalfbandCoefs.size() / 2;

// Cascade of first order allpass sections y[n] = a * (x[n] - y[n-1]) + x[n-1].
struct AllpassPath {
    std::array<double, kPathLen> a{}, x1{}, y1{};

    void init(size_t firstCoef) {
        for (size_t i = 0; i < kPathLen; ++i) a[i] = kHalfbandCoefs[firstCoef + 2 * i];
        reset();
    }
    void reset() {
        x1.fill(0.0);
        y1.fill(0.0);
    }
    double tick(double x) {
        for (size_t i = 0; i < kPathLen; ++i) {
            const double y = a[i] * (x - y1[i]) + x1[i];
            x1[i] = x;
            y1[i] = y;
            x = y;
        }
        return x;
    }
};

struct Halfband {
    AllpassPath p0, p1;

    Halfband() {
        p0.init(0);
        p1.init(1);
    }
    void reset() {
        p0.reset();
        p1.reset();
    }
    void up(double x, double& out0, double& out1) {
        out0 = p0.tick(x);
        out1 = p1.tick(x);
    }
    double down(double in0, double in1) { return 0.5 * (p0.tick(in1) + p1.tick(in0)); }
};

} // namespace detail

// 4x oversampling for a memoryless shaper: 2x up, 2x up, shaper, 2x down, 2x down.
// Minimum phase (IIR), so no latency is reported to the host.
class Oversampler4x {
public:
    void reset() {
        up1_.reset();
        up2_.reset();
        down1_.reset();
        down2_.reset();
    }

    template <class Fn>
    void process(float* io, int n, Fn&& shaper) {
        for (int i = 0; i < n; ++i) {
            double a0, a1;
            up1_.up(static_cast<double>(io[i]), a0, a1);
            double b0, b1, b2, b3;
            up2_.up(a0, b0, b1);
            up2_.up(a1, b2, b3);
            b0 = static_cast<double>(shaper(static_cast<float>(b0)));
            b1 = static_cast<double>(shaper(static_cast<float>(b1)));
            b2 = static_cast<double>(shaper(static_cast<float>(b2)));
            b3 = static_cast<double>(shaper(static_cast<float>(b3)));
            const double c0 = down1_.down(b0, b1);
            const double c1 = down1_.down(b2, b3);
            io[i] = static_cast<float>(down2_.down(c0, c1));
        }
    }

private:
    detail::Halfband up1_, up2_, down1_, down2_;
};

} // namespace kman2::reference
