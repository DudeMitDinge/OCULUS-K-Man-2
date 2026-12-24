// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "EditorState.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

namespace kman2::vst {
class EditorHost : public EditController {
public:
    virtual uint64_t revision() const = 0;
    virtual void query() = 0;
    virtual void edit(std::string_view document, bool live) = 0;
    virtual void finishGesture() = 0;
    virtual void preview() = 0;
    virtual std::string snapshot(bool includeBank, bool noiseView) = 0;
    virtual AudioData render() = 0;
    virtual double rate() const = 0;
};
IPlugView* newView(EditorHost*);
} // namespace kman2::vst
