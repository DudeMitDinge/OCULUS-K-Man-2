// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>

namespace kman2 {
inline void wave(const std::filesystem::path& path, std::span<const float> mono, int rate) {
    static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    const auto word = [&](std::uint32_t x, int length = 4) {
        out.write(reinterpret_cast<const char*>(&x), length);
    };
    const auto bytes = static_cast<std::uint32_t>(mono.size_bytes());
    out.write("RIFF",4); word(bytes + 50); out.write("WAVEfmt ",8); word(18);
    word(3,2); word(1,2); word(rate); word(4 * rate); word(4,2); word(32,2); word(0,2);
    out.write("fact",4); word(4); word(bytes / 4);
    out.write("data",4); word(bytes);
    out.write(reinterpret_cast<const char*>(mono.data()), bytes);
    out.close();
}
}
