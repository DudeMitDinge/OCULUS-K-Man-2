// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "EditorState.h"

namespace kman2::vst {
std::shared_ptr<AudioData> decodeClick(const std::string& b64);
std::string encodePCM(std::span<const float> data);
}
