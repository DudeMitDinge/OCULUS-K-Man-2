// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#import <Cocoa/Cocoa.h>
#include "EditorHost.h"
#include <functional>

namespace kman2::vst {
NSView* openSurface(EditorHost*, std::function<void()> zoom, std::function<void()> sync);
void closeSurface(NSView*);
}
