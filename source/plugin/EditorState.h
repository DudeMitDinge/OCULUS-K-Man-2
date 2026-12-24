// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Controls.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace kman2::vst {
using AudioData = std::vector<float>;
inline constexpr uint32 maxDocument = 2 * 1024 * 1024;
inline constexpr auto editMessage = "KMan2.Patch";
inline constexpr auto previewMessage = "KMan2.Hit";
inline constexpr auto statusMessage = "KMan2.Status";
inline constexpr auto queryMessage = "KMan2.Query";

// Only the fixed-size Program enters process(). Source clicks and A/B belong
// to the document, prepared buffers to the off-thread publication queue.
struct Program {
    Patch patch = initialPatch;
    Values linked() const noexcept;
    Patch resolve(const Values& v) const noexcept;
};
struct Sound {
    Program program;
    int preset = 3; // Persistent ID of 01 INIT.
    bool modified = false;
    double offset = 0;
    std::string filename, name = "INIT";
    std::shared_ptr<const AudioData> click;
    std::shared_ptr<const AudioData> prepare(double rate) const;
};
struct Bank {
    std::array<Sound, 2> sounds{};
    int slot = 0;
    Sound& active() { return sounds[slot]; }
    const Sound& active() const { return sounds[slot]; }
    std::string dump() const;
    static Bank parse(std::string_view text);
};
bool restore(IBStream*, Values&, Bank&) noexcept;
bool save(IBStream*, const Values&, const Bank&) noexcept;
std::string encodeSamples(std::span<const float> data);
AudioData renderHit(const Sound&, const Values&, double rate, int note, bool noiseOnly=false);
} // namespace kman2::vst
