// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "pluginterfaces/base/funknown.h"

namespace kman2::vst {
inline const Steinberg::FUID processorId(0xC3C71522,0x88D341E2,0xB49F2432,0x98A4E488);
inline const Steinberg::FUID controllerId(0x23187B20,0x27044EAE,0xAE3B048A,0x9CBDE184);
Steinberg::FUnknown* createProcessor(void*);
Steinberg::FUnknown* createController(void*);
} // namespace kman2::vst
