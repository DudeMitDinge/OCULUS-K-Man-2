// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace kman2 {
namespace {
// Match the reference host's floating point mode without leaking it to the caller.
struct FloatMode {
#if defined(__SSE2__) || defined(_M_X64)
    unsigned int previous = _mm_getcsr();
    FloatMode() noexcept { _mm_setcsr(previous | 0x8040u); }
    ~FloatMode() { _mm_setcsr(previous); }
#elif defined(__APPLE__) && defined(__aarch64__)
    // Match SSE's denormal handling for the decaying filter tails. Only
    // enable FPCR.FZ inside this block, preserving all other host settings.
    std::uint64_t previous;
    static constexpr std::uint64_t flush=std::uint64_t{1}<<24;
    FloatMode() noexcept {
        __asm__ volatile ("mrs %0, fpcr" : "=r"(previous));
        if(!(previous & flush))
            __asm__ volatile ("msr fpcr, %0" :: "r"(previous | flush) : "memory");
    }
    ~FloatMode() {
        if(!(previous & flush))
            __asm__ volatile ("msr fpcr, %0" :: "r"(previous) : "memory");
    }
#endif
};

float saturate(float sample, float amount) noexcept {
    const double x = sample;
    if (std::abs(x) <= 1.0)
        return static_cast<float>(x + 0.5 * amount * (x - x * x * x));
    return static_cast<float>(std::copysign(1.0 + (1.0 - amount) * (std::abs(x) - 1.0), x));
}
}

Engine::Engine(double rate) { prepare(rate); }

void Engine::prepare(double rate) {
    if (!(rate >= 32000 && rate <= 384000)) throw std::invalid_argument("Unsupported sample rate");
    if (rate != clockHz) interpolator_.prepare(rate / clockHz);
    rate_ = rate;
    release_ = std::pow(0.9988, clockHz / rate);
    fadeStep_ = 1.0 / (0.003 * rate);
    smooth_ = 1.0 - std::exp(-fadeStep_);
    drive_.prepare(rate);
    setMix(patch_.mix);
    reset();
}

void Engine::reset() noexcept {
    for (auto& v : voices_) {
        v.note = -1;
        v.click = {};
    }
    active_ = residual_ = 0;
    current_ = target_;
    drive_.reset();
}

bool Engine::setPatch(const Patch& p) noexcept {
    if (!p.valid()) return false;
    patch_ = p;
    return setMix(p.mix);
}

bool Engine::setMix(const Mix& m) noexcept {
    if (!m.valid()) return false;
    patch_.mix = m;
    mode_ = m.oversampling == 8 ? 3 : m.oversampling == 4 ? 2 : m.oversampling == 2 ? 1 : 0;
    target_ = {fromDb(m.synthDb), fromDb(m.noiseDb), fromDb(m.clickDb), m.drive, m.drive > 0 ? 1.0 : 0.0};
    if (idle()) current_ = target_;
    return true;
}

void Engine::trigger(int note, float scale) noexcept {
    if (note < 0 || note > 127 || !(scale > 0 && scale <= 1)) return;
    if (idle()) current_ = target_;
    Voice* slot = nullptr;
    for (auto& v : voices_) {
        if (v.note >= 0 && !patch_.polyphony) v.releasing = true;
        if (v.note < 0 && !slot) slot = &v;
    }
    if (slot) ++active_;
    else {
        slot = &*std::min_element(voices_.begin(), voices_.end(), [](const auto& a, const auto& b) {
            if (a.releasing != b.releasing) return a.releasing;
            if (a.release != b.release) return a.release < b.release;
            return a.age > b.age;
        });
    }
    slot->note = note;
    slot->age = 0;
    slot->scale = scale;
    slot->release = 1.0;
    slot->releasing = slot->dryDone = false;
    slot->click = patch_.click;
    slot->body.start(patch_, note);
    if (rate_ != clockHz) slot->reader.start();
}

void Engine::noteOff(int note) noexcept {
    if (patch_.midiStop)
        for (auto& v : voices_) if (v.note == note) v.releasing = true;
}

void Engine::updateMix() noexcept {
    const auto smooth = [this](double& value, double next) {
        if (value == next) return;
        value += smooth_ * (next - value);
        if (std::abs(value - next) < 1e-10) value = next;
    };
    smooth(current_.sine, target_.sine);
    smooth(current_.noise, target_.noise);
    smooth(current_.click, target_.click);
    smooth(current_.drive, target_.drive);
    current_.wet += std::clamp(target_.wet - current_.wet, -fadeStep_, fadeStep_);
}

float Engine::sample() noexcept {
    if (idle()) return 0.0f;
    updateMix();
    double sine = 0, noise = 0, click = 0;
    for (auto& v : voices_) {
        if (v.note < 0) continue;
        const double gain = v.release * v.scale;
        if (!v.dryDone) {
            Frame frame;
            if (rate_ == clockHz) {
                frame = v.body.next();
                v.dryDone = v.body.finished();
            } else {
                frame = v.reader.next(v.body, interpolator_, static_cast<double>(v.age) * clockHz / rate_);
                v.dryDone = v.body.finished() && v.reader.drained(v.body);
            }
            sine += frame.sine * gain;
            noise += frame.noise * gain;
        }
        if (v.age < v.click.size()) click += v.click[v.age] * gain;
        ++v.age;
        if (v.releasing) v.release *= release_;
        if ((v.dryDone && v.age >= v.click.size()) || v.release < 1e-4) {
            v.note = -1;
            --active_;
        }
    }

    const float dry = static_cast<float>(sine * current_.sine + noise * current_.noise + click * current_.click);
    if (current_.wet <= 0.0) {
        if (residual_ > 0) drive_.reset();
        residual_ = 0;
        return dry;
    }
    const float d = static_cast<float>(current_.drive);
    const float wet = drive_.process(dry, mode_, [d](float x) { return saturate(x, d); });
    // Drain the minimum-phase oversampling filters through silence.
    if (active_ > 0 || dry != 0.0f) residual_ = 3072;
    else if (residual_ > 0 && --residual_ == 0) drive_.reset();
    return current_.wet >= 1.0 ? wet : dry + static_cast<float>(current_.wet) * (wet - dry);
}

bool Engine::process(std::span<float> output, std::span<const Event> events) noexcept {
    [[maybe_unused]] FloatMode floatMode;
    std::size_t previous = 0;
    for (const auto& e : events) {
        if (e.offset < previous || e.offset >= output.size() || e.note < 0 || e.note > 127 ||
            e.velocity < 0 || e.velocity > 127) {
            std::fill(output.begin(), output.end(), 0.0f);
            return false;
        }
        previous = e.offset;
    }
    std::size_t cursor = 0;
    for (const auto& e : events) {
        while (cursor < e.offset) output[cursor++] = sample();
        if (e.velocity == 0) noteOff(e.note);
        else trigger(e.note);
    }
    while (cursor < output.size()) output[cursor++] = sample();
    return true;
}
} // namespace kman2
