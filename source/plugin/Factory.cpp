// SPDX-License-Identifier: AGPL-3.0-only
#include "Ids.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF("OCULUS", "", "")
    DEF_CLASS2(INLINE_UID_FROM_FUID(kman2::vst::processorId), PClassInfo::kManyInstances,
               kVstAudioEffectClass, "OCULUS K-Man 2", Vst::kDistributable,
               PlugType::kInstrumentDrum, KMAN2_VERSION, kVstVersionString, kman2::vst::createProcessor)
    DEF_CLASS2(INLINE_UID_FROM_FUID(kman2::vst::controllerId), PClassInfo::kManyInstances,
               kVstComponentControllerClass, "OCULUS K-Man 2 Controller", 0, "",
               KMAN2_VERSION, kVstVersionString, kman2::vst::createController)
END_FACTORY
