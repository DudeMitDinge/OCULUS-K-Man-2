// SPDX-License-Identifier: AGPL-3.0-only
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "Editor.h"
#include "Session.h"
#include <atomic>
#include <mutex>
#include <map>

void* moduleHandle=nullptr;
@interface OculusKM2ViewFactory : NSObject<AUCocoaUIBase>
@end

namespace {
namespace kv=kman2::vst;
using Steinberg::MemoryStream;
using Steinberg::kResultOk;
using Steinberg::owned;
using Steinberg::Vst::ParamID;
constexpr auto global=kAudioUnitScope_Global;
constexpr auto invalid=kAudioUnitErr_InvalidPropertyValue;
constexpr auto stateKey="OCULUS-K-Man-2";

// Cocoa views may outlive their AU. Only the AU owns its session. The factory
// resolves an in-process instance without sending pointers through AU state.
struct Link {
    kv::EditorHost* editor{};
    std::array<std::atomic<double>,kv::count> values{};
    std::atomic<uint32_t> changed{};
    void sync() {
        auto mask=changed.exchange(0);
        for(ParamID p=0;mask;++p,mask>>=1)
            if(mask&1) editor->setParamNormalized(p,values[p].load());
    }
};
std::map<AudioUnit,std::weak_ptr<Link>> views;
std::mutex viewLock;
}

@implementation OculusKM2ViewFactory
- (unsigned)interfaceVersion { return 0; }
- (NSString*)description { return @"OCULUS K-Man 2"; }
- (NSView*)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size {
    std::lock_guard lock(viewLock);
    auto it=views.find(unit);
    if(it==views.end()) return nil;
    auto link=it->second.lock();
    if(!link) return nil;
    link->sync();
    return kv::openSurface(link->editor,{},[weak=it->second] {
        if(auto l=weak.lock()) l->sync();
    });
}
@end

class OculusKMan2 final : public ausdk::MusicDeviceBase {
    using Base=ausdk::MusicDeviceBase;
    // Internal wiring is identical to VST3, with no external bundle dependency.
    kv::Session session{owned(kv::createProcessor(nullptr)),owned(kv::createController(nullptr))};
    std::shared_ptr<Link> link=std::make_shared<Link>();
    std::array<std::atomic<int>,kv::count> offsets{};
    static float plain(ParamID p,double n) { return static_cast<float>(kv::controls[p].physical(n)); }

    void edited(kv::Edits::Phase phase,ParamID p,double n) {
        if(p>=kv::count) return;
        AudioUnitEvent e{};
        e.mArgument.mParameter={GetComponentInstance(),p,global,0};
        if(phase==kv::Edits::value) {
            link->values[p].store(n);
            offsets[p].store(-1);
            SetParameterRT(p,plain(p,n));
            e.mEventType=kAudioUnitEvent_ParameterValueChange;
        } else e.mEventType=phase==kv::Edits::begin?kAudioUnitEvent_BeginParameterChangeGesture:
                                                       kAudioUnitEvent_EndParameterChangeGesture;
        AUEventListenerNotify(nullptr,nullptr,&e);
    }
public:
    explicit OculusKMan2(AudioComponentInstance unit): Base(unit,0,1) {
        CreateElements();
        for(ParamID p=0;p<kv::count;++p) {
            link->values[p]=kv::controls[p].norm();
            offsets[p]=-1;
            Globals()->SetParameter(p,plain(p,link->values[p]));
        }
        link->editor=static_cast<kv::EditorHost*>(session.controller.get());
        session.edits.send=[this](auto phase,auto p,auto n){edited(phase,p,n);};
        std::lock_guard lock(viewLock);
        views[unit]=link;
    }
    ~OculusKMan2() override {
        std::lock_guard lock(viewLock);
        views.erase(GetComponentInstance());
        session.edits.send={};
    }
    bool CanScheduleParameters() const noexcept AUSDK_RTSAFE override { return false; }
    bool StreamFormatWritable(AudioUnitScope scope,AudioUnitElement bus) override {
        return scope==kAudioUnitScope_Output && bus==0 && !IsInitialized();
    }
    UInt32 SupportedNumChannels(const AUChannelInfo** out) override {
        static constexpr AUChannelInfo stereo{0,2};
        if(out) *out=&stereo;
        return 1;
    }
    bool ValidFormat(AudioUnitScope s,AudioUnitElement b,const AudioStreamBasicDescription& fmt) override {
        return s==kAudioUnitScope_Output && b==0 && fmt.mChannelsPerFrame==2 &&
               fmt.mSampleRate>=32000 && fmt.mSampleRate<=384000 && Base::ValidFormat(s,b,fmt);
    }
    OSStatus Initialize() override {
        auto status=Base::Initialize();
        if(status) return status;
        const auto fmt=GetStreamFormat(kAudioUnitScope_Output,0);
        if(!ValidFormat(kAudioUnitScope_Output,0,fmt)) return kAudioUnitErr_FormatNotSupported;
        if(!session.prepare(fmt.mSampleRate,GetMaxFramesPerSlice())) return kAudioUnitErr_FailedInitialization;
        return noErr;
    }
    void Cleanup() override { session.stopAudio(); Base::Cleanup(); }
    OSStatus Reset(AudioUnitScope s,AudioUnitElement b) override {
        session.reset();
        return Base::Reset(s,b);
    }
    bool SupportsTail() AUSDK_RTSAFE override { return true; }
    Float64 GetTailTime() AUSDK_RTSAFE override { return 2.43; }
    OSStatus StartNote(MusicDeviceInstrumentID,MusicDeviceGroupID,NoteInstanceID* id,UInt32 offset,
                       const MusicDeviceNoteParams& note) AUSDK_RTSAFE override {
        if(!(note.mPitch>=0 && note.mPitch<=127) || !std::isfinite(note.mVelocity)) return paramErr;
        const int pitch=static_cast<int>(std::lround(note.mPitch));
        if(id) *id=pitch;
        return session.note(note.mVelocity>0,pitch,std::clamp(note.mVelocity/127.f,0.f,1.f),offset)
            ?OSStatus(noErr):OSStatus(kAudioUnitErr_TooManyFramesToProcess);
    }
    OSStatus StopNote(MusicDeviceGroupID,NoteInstanceID note,UInt32 offset) AUSDK_RTSAFE override {
        if(note>127) return paramErr;
        return session.note(false,note,0,offset)?OSStatus(noErr):OSStatus(kAudioUnitErr_TooManyFramesToProcess);
    }
    OSStatus Render(AudioUnitRenderActionFlags& flags,const AudioTimeStamp&,UInt32 frames) AUSDK_RTSAFE override {
        auto& buffers=Output(0).GetBufferList();
        if(buffers.mNumberBuffers!=2) return kAudioUnitErr_FormatNotSupported;
        auto* left=static_cast<float*>(buffers.mBuffers[0].mData);
        auto* right=static_cast<float*>(buffers.mBuffers[1].mData);
        if(!left || !right) return paramErr;
        for(ParamID p=0;p<kv::count;++p) {
            int at=offsets[p].exchange(-1);
            if(at>=0) session.parameter(p,link->values[p].load(),std::min(at,std::max(0,int(frames)-1)));
        }
        flags&=~kAudioUnitRenderAction_OutputIsSilence;
        return session.render(left,right,frames)?OSStatus(noErr):OSStatus(kAudioUnitErr_Uninitialized);
    }
    OSStatus GetParameterInfo(AudioUnitScope scope,ParamID p,AudioUnitParameterInfo& info) override {
        if(scope!=global || p>=kv::count) return kAudioUnitErr_InvalidParameter;
        const auto& c=kv::controls[p];
        info={};
        info.flags=kAudioUnitParameterFlag_IsReadable|kAudioUnitParameterFlag_IsWritable;
        info.minValue=c.lo; info.maxValue=c.hi; info.defaultValue=c.initial;
        info.unit=c.steps==1?kAudioUnitParameterUnit_Boolean:
            c.steps?kAudioUnitParameterUnit_Indexed:kAudioUnitParameterUnit_Generic;
        if(p==kv::startHz || p==kv::endHz || p==kv::cutoffHz) info.unit=kAudioUnitParameterUnit_Hertz;
        if(p==kv::sweepMs || p==kv::tailMs || p==kv::noiseMs) info.unit=kAudioUnitParameterUnit_Milliseconds;
        if(p==kv::synthDb || p==kv::noiseDb) info.unit=kAudioUnitParameterUnit_Decibels;
        if(p==kv::decay) info.unit=kAudioUnitParameterUnit_Percent;
        auto* name=reinterpret_cast<const UniChar*>(c.title);
        CFIndex len=0; while(name[len]) ++len;
        FillInParameterName(info,CFStringCreateWithCharacters(nullptr,name,len),true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope s,AudioUnitParameterID p,CFArrayRef* out) override {
        NSArray* strings=nil;
        if(s==global && p==kv::noiseType) strings=@[@"Classic",@"White",@"Pink",@"Brown",@"Blue"];
        if(s==global && p==kv::noiseFilter) strings=@[@"Off",@"Low-pass",@"High-pass",@"Band-pass"];
        if(s==global && p==kv::oversampling) strings=@[@"1x",@"2x",@"4x",@"8x"];
        if(!strings) return Base::GetParameterValueStrings(s,p,out);
        if(out) *out=(__bridge_retained CFArrayRef)strings;
        return noErr;
    }
    OSStatus SetParameter(ParamID p,AudioUnitScope scope,AudioUnitElement e,float val,UInt32 offset) AUSDK_RTSAFE override {
        if(scope!=global || e || p>=kv::count || !std::isfinite(val)) return kAudioUnitErr_InvalidParameter;
        const auto& c=kv::controls[p];
        double v=std::clamp<double>(val,c.lo,c.hi);
        if(c.steps) v=std::round(v);
        // Ignore float echoes of precise graph edits.
        if(static_cast<float>(v)==plain(p,link->values[p].load())) return noErr;
        SetParameterRT(p,static_cast<float>(v));
        link->values[p].store((v-c.lo)/(c.hi-c.lo));
        offsets[p].store(static_cast<int>(offset));
        link->changed.fetch_or(1u<<p);
        return noErr;
    }
    OSStatus SaveState(CFPropertyListRef* out) override {
        Steinberg::MemoryStream state;
        if(session.component->getState(&state)!=kResultOk) return invalid;
        state.seek(0,Steinberg::IBStream::kIBSeekSet,nullptr);
        kv::Values values{};
        kv::Bank bank;
        if(!kv::restore(&state,values,bank)) return invalid;
        // Pending AU parameter writes can precede the next render block.
        for(ParamID p=0;p<kv::count;++p) values[p]=link->values[p].load();
        MemoryStream exact;
        if(!kv::save(&exact,values,bank)) return invalid;
        CFPropertyListRef base=nullptr;
        auto status=Base::SaveState(&base);
        if(status) return status;
        NSMutableDictionary* dict=[(__bridge_transfer NSDictionary*)base mutableCopy];
        dict[@(stateKey)]=[NSData dataWithBytes:exact.getData() length:exact.getSize()];
        *out=(__bridge_retained CFPropertyListRef)dict;
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef in) override {
        if(!in || CFGetTypeID(in)!=CFDictionaryGetTypeID()) return invalid;
        NSData* data=[(__bridge NSDictionary*)in objectForKey:@(stateKey)];
        if(![data isKindOfClass:NSData.class] || !data.length || data.length>kv::maxDocument+4096) return invalid;
        MemoryStream stream(const_cast<void*>(data.bytes),data.length);
        kv::Values values{}; kv::Bank bank;
        if(!kv::restore(&stream,values,bank)) return invalid;
        auto result=Base::RestoreState(in);
        if(result) return result;
        if(!session.recall(stream)) return invalid;
        for(ParamID p=0;p<kv::count;++p) {
            offsets[p]=-1;
            link->values[p].store(values[p]);
            SetParameterRT(p,plain(p,values[p]));
        }
        link->changed.store(0);
        return noErr;
    }
    OSStatus GetPropertyInfo(AudioUnitPropertyID prop,AudioUnitScope s,AudioUnitElement e,
                             UInt32& size,bool& writable) override {
        if(prop==kAudioUnitProperty_CocoaUI && s==global && !e) {
            size=sizeof(AudioUnitCocoaViewInfo); writable=false; return noErr;
        }
        return Base::GetPropertyInfo(prop,s,e,size,writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID prop,AudioUnitScope s,AudioUnitElement e,void* out) override {
        if(prop==kAudioUnitProperty_CocoaUI && s==global && !e) {
            auto* view=static_cast<AudioUnitCocoaViewInfo*>(out);
            NSBundle* b=[NSBundle bundleForClass:OculusKM2ViewFactory.class];
            view->mCocoaAUViewBundleLocation=(__bridge_retained CFURLRef)b.bundleURL;
            view->mCocoaAUViewClass[0]=(__bridge_retained CFStringRef)NSStringFromClass(OculusKM2ViewFactory.class);
            return noErr;
        }
        return Base::GetProperty(prop,s,e,out);
    }
};
AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory,OculusKMan2)
