// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp/Patch.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "base/source/fstreamer.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace kman2::vst {
using namespace Steinberg;
using namespace Steinberg::Vst;

// Stable IDs. Extend by appending, and migrate serialized states when changing versions.
enum Id : ParamID {
    startHz, endHz, sweepMs, curve, tailMs, decay, shape, synthDb, noiseDb, noiseMs,
    noiseFilter, cutoffHz, resonance, mainEnv, drive, oversampling, tracking, root,
    stop, poly, noiseFollow, noiseType, count
};

struct Control {
    const TChar* title;
    const TChar* unit;
    double lo, hi, initial;
    int32 steps = 0;
    int32 decimals = 4;
    double norm() const noexcept { return (initial - lo) / (hi - lo); }
    double physical(double n) const noexcept {
        const double value = lo + (hi - lo) * n;
        return steps == 0 ? value : std::round(value);
    }
};
using Values = std::array<double, count>;
inline const Patch kick3Patch = Patch::kick3();
inline const std::array<Control, count> kick3Controls = {{
    {STR16("Start"), STR16("Hz"), 20, 10020, 7400},
    {STR16("End"), STR16("Hz"), 10, 250, kick3Patch.endHz(60), 0, 6},
    {STR16("Sweep"), STR16("ms"), 1, 1000, 124.8},
    {STR16("vSweep"), nullptr, 0, 1, 0.15699999034404755, 0, 3},
    {STR16("Tail"), STR16("ms"), 0, 1000, 15},
    {STR16("Decay"), STR16("%"), 0, 100, kick3Patch.decay * 100},
    {STR16("Shape"), nullptr, 0, 1, 0},
    {STR16("Synth"), STR16("dB"), -96, 6, -8},
    {STR16("Noise"), STR16("dB"), -96, 6, kick3Patch.mix.noiseDb},
    {STR16("Noise time"), STR16("ms"), 1, 1000, kick3Patch.noise.timeMs},
    {STR16("Noise filter"), nullptr, 0, 3, 0, 3},
    {STR16("Noise frequency"), STR16("Hz"), 10, 20000, kick3Patch.noise.frequencyHz},
    {STR16("Noise resonance"), nullptr, 0, 1, 0},
    {STR16("Noise main envelope"), nullptr, 0, 1, 0, 1, 0},
    {STR16("Drive"), nullptr, 0, 1, 0},
    {STR16("Oversampling"), nullptr, 0, 3, 2, 3},
    {STR16("Keytracking"), nullptr, 0, 1, 0, 1, 0},
    {STR16("Reference note"), nullptr, 0, 127, 60, 127},
    {STR16("MIDI stop"), nullptr, 0, 1, 0, 1, 0},
    {STR16("Polyphony"), nullptr, 0, 1, 0, 1, 0},
    {STR16("Noise follow MIDI"), nullptr, 0, 1, 0, 1, 0},
    {STR16("Noise type"), nullptr, 0, 4, 0, 4}
}};

// The bank, processor and controller must agree before the first editor opens.
// Factory INIT has 7 dB of headroom. Legacy file imports keep their saved level.
inline const Patch initialPatch = [] {
    Patch p;
    p.pitch = Curve(1000, 55, sweepBend(0.5));
    p.sweepMs = 100;
    p.tailMs = 300;
    p.decay = 0;
    p.mix.synthDb = -7;
    p.mix.clickDb = -12;
    p.noise.timeMs = 84;
    constexpr double freq = 64.0 / 127.0;
    p.noise.frequencyHz = 10.0 + 9990.0 * freq * freq * freq;
    return p;
}();

inline const auto controls = [] {
    auto c = kick3Controls;
    c[startHz].initial = initialPatch.pitch.nodes[0].value;
    c[endHz].initial = initialPatch.endHz(60);
    c[sweepMs].initial = initialPatch.sweepMs;
    c[curve].initial = 0.5;
    c[tailMs].initial = initialPatch.tailMs;
    c[decay].initial = initialPatch.decay * 100;
    c[synthDb].initial = initialPatch.mix.synthDb;
    c[noiseDb].initial = c[noiseDb].lo;
    c[noiseMs].initial = initialPatch.noise.timeMs;
    c[cutoffHz].initial = initialPatch.noise.frequencyHz;
    return c;
}();

// Old parameter-only documents implicitly used KICK3 and its five amp points.
// Newer documents supply their own curves through Program::resolve.
inline Patch decode(const Values& v) noexcept {
    auto p = kick3Patch;
    const auto get = [&](Id id) { return controls[id].physical(v[id]); };
    // Hosts can round normalized defaults to float. Keep the exact calibrated
    // values when these defaults come back from a host.
    const auto changed = [&](Id id) {
        const auto n = kick3Controls[id].norm();
        return v[id] != n && v[id] != static_cast<double>(static_cast<float>(n));
    };
    if (changed(startHz)) p.pitch.nodes[0].value = get(startHz);
    if (changed(endHz)) p.pitch.nodes[1].value = get(endHz);
    if (changed(sweepMs)) p.sweepMs = get(sweepMs);
    if (changed(curve)) p.pitch.nodes[0].bend = sweepBend(get(curve));
    if (changed(tailMs)) p.tailMs = get(tailMs);
    if (changed(decay)) p.decay = get(decay) * 0.01;
    p.shape = get(shape);
    if (changed(synthDb)) p.mix.synthDb = v[synthDb] == 0 ? silenceDb : get(synthDb);
    if (changed(noiseDb)) p.mix.noiseDb = v[noiseDb] == 0 ? silenceDb : get(noiseDb);
    if (changed(noiseMs)) p.noise.timeMs = get(noiseMs);
    p.noise.type = static_cast<NoiseType>(static_cast<int>(get(noiseType)));
    p.noise.filter = static_cast<Filter>(static_cast<int>(get(noiseFilter)));
    p.noise.frequencyHz = get(cutoffHz);
    p.noise.resonance = get(resonance);
    p.noise.mainEnvelope = get(mainEnv) > 0;
    p.noise.follow = get(noiseFollow) > 0;
    p.mix.drive = get(drive);
    p.mix.oversampling = 1 << static_cast<int>(get(oversampling));
    p.keytracking = get(tracking) > 0;
    p.rootNote = static_cast<int>(get(root));
    p.midiStop = get(stop) > 0;
    p.polyphony = get(poly) > 0;
    return p;
}

constexpr int32 stateTag = 0x324D4B01;
} // namespace kman2::vst
