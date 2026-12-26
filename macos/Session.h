// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Ids.h"
#include "Controls.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <stdexcept>
#include <functional>

namespace kman2::vst {
// The Audio Unit links its own copy of the processor and controller. The
// standalone test host uses the same wiring with the installed VST3 factory.
struct Edits final : IComponentHandler {
    enum Phase { begin, value, end };
    std::function<void(Phase,ParamID,ParamValue)> send;
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API queryInterface(const TUID uid,void** dest) override {
        if(!dest) return kInvalidArgument;
        *dest=nullptr;
        if(!FUnknownPrivate::iidEqual(uid,IComponentHandler::iid) &&
           !FUnknownPrivate::iidEqual(uid,FUnknown::iid)) return kNoInterface;
        *dest=static_cast<IComponentHandler*>(this);
        return kResultOk;
    }
    tresult PLUGIN_API beginEdit(ParamID p) override { if(send) send(begin,p,0); return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID p,ParamValue v) override { if(send) send(value,p,v); return kResultOk; }
    tresult PLUGIN_API endEdit(ParamID p) override { if(send) send(end,p,0); return kResultOk; }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
};

class Session {
    IPtr<HostApplication> host=owned(new HostApplication);
    FUnknownPtr<IConnectionPoint> engineLink, editorLink;
    bool running=false;
public:
    Edits edits;
    FUnknownPtr<IComponent> component;
    FUnknownPtr<IAudioProcessor> processor;
    FUnknownPtr<IEditController> controller;
    EventList events{1024};
    ParameterChanges changes{count};

    Session(FUnknown* engine,FUnknown* editor)
        :engineLink(engine),editorLink(editor),component(engine),processor(engine),controller(editor) {
        if(!component || !processor || !controller || !engineLink || !editorLink ||
           component->initialize(host)!=kResultOk || controller->initialize(host)!=kResultOk ||
           controller->setComponentHandler(&edits)!=kResultOk ||
           engineLink->connect(editorLink)!=kResultOk || editorLink->connect(engineLink)!=kResultOk)
            throw std::runtime_error("K-Man 2 initialization");
    }
    ~Session() {
        stopAudio();
        controller->setComponentHandler(nullptr);
        editorLink->disconnect(engineLink);
        engineLink->disconnect(editorLink);
        controller->terminate();
        component->terminate();
    }
    void stopAudio() {
        if(running) { processor->setProcessing(false); component->setActive(false); running=false; }
        events.clear();
        changes.clearQueue();
    }
    bool prepare(double sr,int32 maxBlock) {
        stopAudio();
        ProcessSetup setup{kRealtime,kSample32,maxBlock,sr};
        if(processor->setupProcessing(setup)!=kResultOk || component->setActive(true)!=kResultOk) return false;
        running=true;
        return processor->setProcessing(true)==kResultOk;
    }
    void reset() {
        events.clear();
        changes.clearQueue();
        if(running) { processor->setProcessing(false); processor->setProcessing(true); }
    }
    bool note(bool on,int pitch,float velocity,int32 offset) {
        Event e{};
        e.sampleOffset=offset;
        e.type=on?Event::kNoteOnEvent:Event::kNoteOffEvent;
        if(on) { e.noteOn.pitch=pitch; e.noteOn.velocity=velocity; e.noteOn.noteId=-1; }
        else { e.noteOff.pitch=pitch; e.noteOff.noteId=-1; }
        if(events.addEvent(e)!=kResultOk) return false;
        // Hosts can deliver channels out of order. Stable order at equal offsets.
        for(int i=events.getEventCount()-1;i>0;--i) {
            Event& a=*events.getEventByIndex(i-1);
            Event& b=*events.getEventByIndex(i);
            if(a.sampleOffset<=b.sampleOffset) break;
            std::swap(a,b);
        }
        return true;
    }
    void parameter(ParamID p,double n,int32 offset) {
        int32 index=0;
        auto* lane=changes.addParameterData(p,index);
        if(lane) lane->addPoint(offset,n,index);
    }
    bool render(float* l,float* r,int32 frames) {
        float* audio[]={l,r};
        AudioBusBuffers out{};
        out.numChannels=2;
        out.channelBuffers32=audio;
        ProcessData block{};
        block.numOutputs=1; block.outputs=&out;
        block.processMode=kRealtime; block.symbolicSampleSize=kSample32;
        block.numSamples=frames; block.inputEvents=&events; block.inputParameterChanges=&changes;
        const bool ok=running && processor->process(block)==kResultOk;
        events.clear();
        changes.clearQueue();
        return ok;
    }
    bool recall(MemoryStream& state) {
        state.seek(0,IBStream::kIBSeekSet,nullptr);
        if(component->setState(&state)!=kResultOk) return false;
        state.seek(0,IBStream::kIBSeekSet,nullptr);
        return controller->setComponentState(&state)==kResultOk;
    }
};
}
