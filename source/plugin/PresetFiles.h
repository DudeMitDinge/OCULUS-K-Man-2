// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace kman2::vst {
// WebView requests run on the editor thread, never on the audio thread.
std::wstring presetRequest(const std::filesystem::path& directory, std::string_view request);
}
