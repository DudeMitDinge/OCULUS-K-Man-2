// SPDX-License-Identifier: AGPL-3.0-only
// Copyright 2026 OCULUS Kick contributors.
#pragma once
#include "Oversampler.h"
#include <algorithm>
#include <array>

namespace kman2::reference {
// Only the nonlinear drive runs faster. 4x uses the original DSP unchanged.
// During a rate change, warm a second filter bank and fade across in 3 ms.
class DriveRate {
    struct Path {
        Oversampler4x classic;
        detail::Halfband up, down;
        void clear() { classic.reset(); up.reset(); down.reset(); }
        template<class Shape>
        float tick(float x, int mode, Shape shape) {
            if (mode == 0) return shape(x);
            if (mode == 2) { classic.process(&x, 1, shape); return x; }
            double a, b;
            up.up(x, a, b);
            float pair[] = {static_cast<float>(a),static_cast<float>(b)};
            if (mode == 1) {
                pair[0] = shape(pair[0]);
                pair[1] = shape(pair[1]);
            } else {
                classic.process(pair, 2, shape);
            }
            return static_cast<float>(down.down(pair[0],pair[1]));
        }
    };
    std::array<Path,2> paths;
    int live=0, mode=-1, next=-1, elapsed=0, steps=144;
public:
    void prepare(double rate) { steps=std::max(32,static_cast<int>(rate*.003)); reset(); }
    void reset() { for(auto& path:paths) path.clear(); live=0; mode=next=-1; elapsed=0; }
    template<class Shape>
    float process(float x, int requested, Shape shape) {
        if (mode<0) mode=requested;
        if (requested!=mode && next<0) {
            paths[1-live].clear();
            next=requested;
            elapsed=0;
        }
        const float a=paths[live].tick(x,mode,shape);
        if(next<0) return a;
        const float b=paths[1-live].tick(x,next,shape);
        const float mix=static_cast<float>(elapsed++)/static_cast<float>(steps);
        if(elapsed>steps) { live=1-live; mode=next; next=-1; return b; }
        return a + (b-a)*mix;
    }
};
}
